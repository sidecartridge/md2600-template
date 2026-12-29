// units: rp/src/carddemo.c rp/src/cardtext.c rp/src/joystick.c rp/src/tvsetting.c fatfs-sdk/src/ff15/source/ff.c fatfs-sdk/src/ff15/source/ffsystem.c fatfs-sdk/src/ff15/source/ffunicode.c
// defines: -Wno-format-truncation -I../../rp/src/ff -isystem ../../fatfs-sdk/src/ff15/source
// The microSD card's demo on the real FatFs: what the emulator's card, a folder
// of the computer, does not show.
#include "include/carddemo.h"

#include <stdio.h>

#include "include/frame.h"
#include "include/input.h"
#include "include/text.h"
#include "ramcard.h"

#define KEYS 11  // the last line
enum { UP = 0x10, DOWN = 0x20, LEFT = 0x40, RIGHT = 0x80, FIRE = 0x100 };

volatile uint32_t vcsromFrameMarks;

static char shown[TEXT_LINES][33];
bool text_start(RomemulEntry *rom, const uint8_t *image) {
  (void)rom;
  (void)image;
  return true;
}
bool text_show(const TextScreen *screen) {
  for (int i = 0; i < TEXT_LINES; i++) {
    (void)snprintf(shown[i], sizeof(shown[i]), "%s", screen->lines[i]);
  }
  return true;
}

static InputSet set = {.swcha = 0xFF, .fire = 0xFF, .swchb = 0xFF};
bool input_get(InputSet *out) {
  *out = set;
  return true;
}
uint32_t input_staleFrames(void) { return 1; }

static void hold(uint32_t what, int frames) {
  for (int i = 0; i < frames; i++) {
    set.swcha = (uint8_t)~(what & 0xF0U);
    set.fire = what == FIRE ? 0x7FU : 0xFFU;
    set.frame++;
    vcsromFrameMarks++;
    carddemo_poll();
  }
}

static void press(uint32_t what) {
  hold(what, 2);
  hold(0, 2);
}

static void is(int line, const char *text) {
  if (strcmp(shown[line], text) != 0) {
    printf("line %d: '%s', not '%s'\n", line, shown[line], text);
  }
  CHECK(strcmp(shown[line], text) == 0);
}

int main(void) {
  static FATFS volume;
  static char text[(2600 * 2) + 1];
  static char deep[300] = "/GAMES/";
  static FIL file;
  UINT got = 0;

  ramcard_format(&volume);
  ramcard_write("/HIDDEN.TXT", "a computer's");
  CHECK_EQ(f_chmod("/HIDDEN.TXT", AM_HID, AM_HID), FR_OK);
  CHECK_EQ(f_mkdir("/GAMES"), FR_OK);
  for (int i = 0; i < 2600; i++) memcpy(text + ((size_t)i * 2U), "x\n", 2);
  ramcard_write("/BIG.TXT", text);
  text[30] = '\0';
  ramcard_write("/SMALL.TXT", text);
  // A path that fits, and a file in it whose does not.
  memset(deep + 7, 'N', 200);
  CHECK_EQ(f_mkdir(deep), FR_OK);
  memset(deep + 207, 'M', 60);
  deep[207] = '/';
  ramcard_write(deep, "far");
  // More folders than FatFs may have open (FF_FS_LOCK).
  CHECK_EQ(f_mkdir("/MANY"), FR_OK);
  for (int i = 0; i < 10; i++) {
    char path[] = "/MANY/0";
    path[6] = (char)('0' + i);
    CHECK_EQ(f_mkdir(path), FR_OK);
  }
  CHECK_EQ(f_mount(NULL, "0:", 0), FR_OK);

  CHECK(carddemo_start(NULL, NULL, TV_PAL));
  hold(0, 2);
  is(0, "/");
  is(1, "> GAMES/");
  is(2, "  BIG.TXT");
  is(3, "  SMALL.TXT");
  is(4, "  MANY/");
  is(5, "");

  // A line for each press, however long it is held; the second one needs the
  // file closed after the first.
  hold(RIGHT, 100);
  hold(0, 2);
  is(0, "Written in /MD2600.TXT");
  press(RIGHT);
  is(0, "Written in /MD2600.TXT");
  is(5, "  MD2600.TXT");
  CHECK_EQ(f_open(&file, "/MD2600.TXT", FA_READ), FR_OK);
  CHECK_EQ(f_size(&file), 44);
  CHECK_EQ(f_read(&file, text, 44, &got), FR_OK);
  CHECK(got == 44U && memcmp(text, "Note     1,", 11) == 0);
  CHECK(memcmp(text + 20, "\r\nNote     2,", 13) == 0);
  CHECK_EQ(f_close(&file), FR_OK);

  // A file's pages, down and up, and the way back.
  press(DOWN);
  press(DOWN);
  press(FIRE);
  is(0, "/SMALL.TXT");
  is(KEYS, "DOWN:more  LEFT:back  Page 1");
  press(DOWN);
  is(5, "x");
  is(6, "");
  is(KEYS, "The end    LEFT:back  Page 2");
  press(UP);
  is(KEYS, "DOWN:more  LEFT:back  Page 1");
  press(LEFT);
  is(3, "> SMALL.TXT");

  // More pages than it can go back through: it does not say that the file ends.
  press(UP);
  press(FIRE);
  for (int i = 0; i < 300; i++) press(DOWN);
  is(0, "/BIG.TXT");
  is(KEYS, "Too long   LEFT:back  Page 256");
  press(LEFT);

  // A folder opens on its first name, wherever it was in the list, and each one
  // read is closed.
  for (int i = 0; i < 10; i++) {
    char path[] = "/MANY/0";
    path[6] = (char)('0' + i);
    for (int j = 0; j < 5; j++) press(UP);
    for (int j = 0; j < 3; j++) press(DOWN);
    press(FIRE);
    is(1, "> 0/");
    for (int j = 0; j < i; j++) press(DOWN);
    press(FIRE);
    is(0, path);
    is(1, "  Nothing here");
    press(LEFT);
    press(LEFT);
  }
  is(1, "> GAMES/");
  press(FIRE);
  is(0, "/GAMES");
  is(1, "> NNNNNNNNNNNNNNNNNNNNNNNNNNNNN/");
  press(FIRE);
  is(0, "NNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNN");
  press(FIRE);
  is(0, "The name is too long");
  press(LEFT);
  press(LEFT);
  press(DOWN);
  press(DOWN);
  press(UP);
  press(UP);
  press(FIRE);
  is(1, "> NNNNNNNNNNNNNNNNNNNNNNNNNNNNN/");

  // Pulled: the first call that fails says so, before anybody looks.
  hold(0, 100);
  ramcardPulled = true;
  press(FIRE);
  is(0, "NO CARD");
  ramcardPulled = false;
  hold(0, 100);
  is(0, "/");
  is(1, "> GAMES/");
  // And with nothing pressed, the look.
  ramcardPulled = true;
  hold(0, 100);
  is(0, "NO CARD");
  press(FIRE);
  is(0, "NO CARD");
  ramcardPulled = false;
  hold(0, 100);
  is(0, "/");
  is(1, "> GAMES/");

  // An app's own folder: made at the start, or when a card is put in later.
  uint32_t total = 0;
  uint32_t left = 0;
  CHECK_EQ(sdcard_initFilesystem(&volume, "/MINE"), SDCARD_INIT_OK);
  ramcard_write("/MINE/SAVE.DAT", "1");
  CHECK(sdcard_getMountedInfo(&total, &left));
  CHECK_EQ(total, 34);
  CHECK(left == 33U || left == 34U);
  ramcardPulled = true;
  CHECK_EQ(sdcard_initFilesystem(&volume, "/LATER"), SDCARD_MOUNT_ERROR);
  CHECK(!sdcard_getMountedInfo(&total, &left));
  ramcardPulled = false;
  for (int i = 0; i < 100; i++) sdcard_pollRemount();
  CHECK(sdcard_isMounted());
  CHECK(sdcard_dirExist("/LATER"));
  free(ramcardBytes);
  TEST_END();
}
