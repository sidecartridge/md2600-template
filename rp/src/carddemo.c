/**
 * File: carddemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The microSD card's demo (see carddemo.h).
 */

#include "include/carddemo.h"

#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "include/cardtext.h"
#include "include/frame.h"
#include "include/input.h"
#include "include/joystick.h"
#include "include/sdcard.h"
#include "include/text.h"

#define STALE_FRAMES 2U     // an older set is not the player's any more
#define NO_DIRECTION 0xF0U  // SWCHA's bits of player 0: 0 is pressed
#define PATH_MAX_BYTES 256U
#define PAGES_MAX 256U  // of a file: how far back it can go
#define NOTES_PATH "/MD2600.TXT"
#define NOTE_BYTES 22U  // every note's length, so a size says how many
#define TITLE_LINE 0
#define KEYS_LINE (TEXT_LINES - 1)

typedef enum { SHOW_NOTHING, SHOW_NO_CARD, SHOW_FOLDER, SHOW_FILE } Showing;

static const uint8_t colours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x2C, 0x0E, 0x0E, 0x0E, 0x0E, 0x9C},
    [TV_NTSC] = {0x1C, 0x0E, 0x0E, 0x0E, 0x0E, 0xAC}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static FATFS card;
// The screen: static, as FatFs needs the stack.
static CardLine lines[TEXT_LINES];
static struct {
  tv_standard_t standard;
  Showing showing;
  joystick_t joystick;
  bool centred;               // the stick, once: it may be held from the menu
  char path[PATH_MAX_BYTES];  // the folder, or the file being read
  uint32_t selected;          // of the folder's entries
  uint32_t entries;           // up to the page on the TV and one more
  uint32_t page;              // of the file
  uint32_t pageStart[PAGES_MAX + 1U];
  bool last;        // the page on the TV is the file's last
  uint32_t notes;   // written since the start
  uint32_t failed;  // FatFs's last error
} demo;

static bool worked(FRESULT result) {
  if (result == FR_OK) return true;
  demo.failed = result;
  // A card that was pulled fails like any other: ask it.
  (void)sdcard_checkPresence();
  return false;
}

static void put(uint8_t background) {
  TextScreen screen = {.background = background, .columns = CARDTEXT_COLUMNS};
  for (int i = 0; i < TEXT_LINES; i++) screen.lines[i] = lines[i];
  memcpy(screen.colours, colours[demo.standard], sizeof(screen.colours));
  (void)text_show(&screen);
}

static void clear(void) { memset(lines, 0, sizeof(lines)); }

static void showNoCard(void) {
  clear();
  cardtext_name(lines[0], 0, "NO CARD", false);
  cardtext_name(lines[2], 0, "Put a microSD card in", false);
  demo.showing = SHOW_NO_CARD;
  put(0);
}

// The end of the path fits; its start is what is left out.
static void title(CardLine line, const char* path) {
  const size_t length = strlen(path);
  cardtext_name(
      line, 0,
      length > CARDTEXT_COLUMNS ? path + length - CARDTEXT_COLUMNS : path,
      false);
}

// The folder is read again for every move: nothing of it is kept, and it may
// have any number of entries. With `found`, the selected one is left
// there; with none, the page goes to the screen.
static bool readFolder(FILINFO* found) {
  static DIR folder;
  static FILINFO entry;
  const uint32_t top =
      demo.selected / CARDTEXT_LINES * CARDTEXT_LINES;  // of the page
  if (!worked(f_opendir(&folder, demo.path))) return false;
  bool good = true;
  uint32_t index = 0;
  while (index <= top + CARDTEXT_LINES) {
    good = worked(f_readdir(&folder, &entry));
    if (!good || entry.fname[0] == '\0') break;
    if ((entry.fattrib & (AM_HID | AM_SYS)) != 0U) continue;
    if (found != NULL && index == demo.selected) *found = entry;
    if (found == NULL && index >= top && index < top + CARDTEXT_LINES) {
      char* const line = lines[TITLE_LINE + 1U + index - top];
      line[0] = index == demo.selected ? '>' : ' ';
      line[1] = ' ';
      cardtext_name(line, 2, entry.fname, (entry.fattrib & AM_DIR) != 0U);
    }
    index++;
  }
  (void)f_closedir(&folder);
  demo.entries = index;
  return good;
}

static void showFolder(const char* message) {
  clear();
  if (!readFolder(NULL)) {
    if (!sdcard_isMounted()) {
      showNoCard();
      return;
    }
    (void)snprintf(lines[1], sizeof(lines[1]), "The card says error %lu",
                   (unsigned long)demo.failed);
  } else if (demo.entries == 0U) {
    (void)snprintf(lines[1], sizeof(lines[1]), "  Nothing here");
  }
  title(lines[TITLE_LINE], message != NULL ? message : demo.path);
  (void)snprintf(lines[KEYS_LINE], sizeof(lines[KEYS_LINE]),
                 "FIRE:open LEFT:back RIGHT:note");
  demo.showing = SHOW_FOLDER;
  put(backgrounds[demo.standard]);
}

static void showRoot(void) {
  (void)snprintf(demo.path, sizeof(demo.path), "/");
  demo.selected = 0;
  showFolder(NULL);
}

// The last name off the path: a file's gives its folder, and that its own.
static void goUp(void) {
  char* const slash = strrchr(demo.path, '/');
  if (slash == demo.path) {
    slash[1] = '\0';
  } else {
    *slash = '\0';
  }
}

static void showFile(void) {
  static FIL file;
  static char bytes[CARDTEXT_PAGE_BYTES];
  UINT got = 0;
  if (!worked(f_open(&file, demo.path, FA_READ))) {
    goUp();
    showFolder("It does not open");
    return;
  }
  const uint32_t start = demo.pageStart[demo.page];
  const bool good = worked(f_lseek(&file, start)) &&
                    worked(f_read(&file, bytes, sizeof(bytes), &got));
  const FSIZE_t size = f_size(&file);
  (void)f_close(&file);
  if (!good) {
    goUp();
    showFolder("It does not read");
    return;
  }
  clear();
  const uint32_t next =
      start + cardtext_page(bytes, got, lines + TITLE_LINE + 1);
  const char* keys = "DOWN:more";
  if (demo.page + 1U == PAGES_MAX) keys = "Too long ";
  if (next >= size) keys = "The end  ";
  demo.last = next >= size || demo.page + 1U == PAGES_MAX;
  demo.pageStart[demo.page + 1U] = next;
  title(lines[TITLE_LINE], demo.path);
  (void)snprintf(lines[KEYS_LINE], sizeof(lines[KEYS_LINE]),
                 "%s  LEFT:back  Page %lu", keys,
                 (unsigned long)(demo.page + 1U));
  demo.showing = SHOW_FILE;
  put(backgrounds[demo.standard]);
}

static void open(void) {
  static FILINFO entry;
  entry.fname[0] = '\0';
  if (!readFolder(&entry) || entry.fname[0] == '\0') {
    showFolder(NULL);
    return;
  }
  const size_t length = strlen(demo.path);
  const char* const slash = demo.path[length - 1U] == '/' ? "" : "/";
  if (length + strlen(entry.fname) + 2U > sizeof(demo.path)) {
    showFolder("The name is too long");
    return;
  }
  (void)snprintf(demo.path + length, sizeof(demo.path) - length, "%s%s", slash,
                 entry.fname);
  if ((entry.fattrib & AM_DIR) != 0U) {
    demo.selected = 0;
    showFolder(NULL);
  } else {
    demo.page = 0;
    demo.pageStart[0] = 0;
    showFile();
  }
}

// A line at the end of the notes: on the card once f_close() says so.
static void writeNote(void) {
  static FIL file;
  char note[NOTE_BYTES + 1U];
  UINT put = 0;
  if (worked(f_open(&file, NOTES_PATH, FA_WRITE | FA_OPEN_APPEND))) {
    const uint32_t seconds =
        vcsromFrameMarks / tvFigures[demo.standard].framesPerSec;
    (void)snprintf(note, sizeof(note), "Note %5lu, %6lu s\r\n",
                   (unsigned long)((f_size(&file) / NOTE_BYTES) + 1U),
                   (unsigned long)seconds);
    const bool written = worked(f_write(&file, note, NOTE_BYTES, &put));
    if (worked(f_close(&file)) && written && put == NOTE_BYTES) {
      demo.notes++;
      showFolder("Written in " NOTES_PATH);
      return;
    }
  }
  showFolder("The note is not written");
}

static void press(uint8_t pressed) {
  if (demo.showing == SHOW_FILE) {
    if (pressed == JOYSTICK_LEFT) {
      goUp();
      showFolder(NULL);
    } else if (pressed == JOYSTICK_DOWN && !demo.last) {
      demo.page++;
      showFile();
    } else if (pressed == JOYSTICK_UP && demo.page > 0U) {
      demo.page--;
      showFile();
    }
    return;
  }
  switch (pressed) {
    case JOYSTICK_UP:
      if (demo.selected > 0U) demo.selected--;
      showFolder(NULL);
      break;
    case JOYSTICK_DOWN:
      if (demo.selected + 1U < demo.entries) demo.selected++;
      showFolder(NULL);
      break;
    case JOYSTICK_LEFT:
      goUp();
      demo.selected = 0;
      showFolder(NULL);
      break;
    case JOYSTICK_RIGHT:
      // Not again while it is held.
      if (demo.joystick.heldFor == 0U) writeNote();
      break;
    case JOYSTICK_FIRE:
      open();
      break;
    default:
      break;
  }
}

bool carddemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard) {
  if (!text_start(rom, image)) return false;
  memset(&demo, 0, sizeof(demo));
  demo.standard = standard;
  joystick_init(&demo.joystick);
  clear();
  cardtext_name(lines[0], 0, "Looking for the card", false);
  put(0);
  return true;
}

void carddemo_poll(void) {
  if (demo.showing == SHOW_NOTHING) {
    // Here and not in the start: it blocks, and the text is on the TV by now.
    (void)sdcard_recoverAtBoot(sdcard_initFilesystem(&card, "/"));
  } else {
    sdcard_pollRemount();
  }
  if (!sdcard_isMounted()) {
    if (demo.showing != SHOW_NO_CARD) showNoCard();
    joystick_stop(&demo.joystick);
    return;
  }
  if (demo.showing == SHOW_NOTHING || demo.showing == SHOW_NO_CARD) showRoot();
  InputSet set;
  if (!input_get(&set) || input_staleFrames() > STALE_FRAMES) return;
  if ((set.swcha & NO_DIRECTION) == NO_DIRECTION) demo.centred = true;
  joystick_set(&demo.joystick, demo.centred ? set.swcha : NO_DIRECTION,
               set.fire, set.frame);
  const uint8_t pressed = joystick_next(&demo.joystick);
  if (pressed != 0U) press(pressed);
}
