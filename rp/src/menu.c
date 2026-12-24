/**
 * File: menu.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The menu of demos (see menu.h).
 */

#include "include/menu.h"

#include <stdio.h>

#include "include/demos.h"
#include "include/input.h"
#include "include/joystick.h"
#include "include/select.h"
#include "include/text.h"

#define COLUMNS 32
#define LINE_BYTES (COLUMNS + 1)
#define LAST_BYTES 48  // with any two numbers; text_show() cuts it at COLUMNS
#define FIRST_ROW 2U  // the list's lines, two for each colour
#define ROWS 8U
#define HELP_LINE 10U
#define LAST_LINE 11U
#define NO_DIRECTION 0xF0U  // SWCHA's bits of player 0: 0 is pressed
#define STALE_FRAMES 2U  // an older set is not the player's any more

// Each standard's colours for the title, the list and the help, in pairs of
// lines, and the background.
static const uint8_t colours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x2C, 0x0E, 0x0E, 0x0E, 0x0E, 0x9C},
    [TV_NTSC] = {0x1C, 0x0E, 0x0E, 0x0E, 0x0E, 0xAC}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static tv_standard_t console;
static joystick_t joystick;
// The stick has been seen centred. Held from the demo left, it would repeat and
// take the cursor away from that demo.
static bool centred;
// The line chosen: entry k is the demo k + 1, and the last one is Booster, so
// there are as many entries as the table has, the menu in it.
static uint32_t cursor;

static void show(void) {
  const uint32_t first = cursor - (cursor % ROWS);
  const uint32_t pages = (demosCount + ROWS - 1U) / ROWS;
  TextScreen screen = {.background = backgrounds[console], .columns = COLUMNS};
  for (int i = 0; i < TEXT_COLOURS; i++) {
    screen.colours[i] = colours[console][i];
  }
  screen.lines[0] = "SidecarTridge Multi-device 2600";
  char rows[ROWS][LINE_BYTES];
  for (uint32_t row = 0; row < ROWS && first + row < demosCount; row++) {
    const uint32_t entry = first + row;
    (void)snprintf(rows[row], LINE_BYTES, "%c %s", entry == cursor ? '>' : ' ',
                   entry + 1U < demosCount ? demos[entry + 1U].name
                                           : "Back to Booster");
    screen.lines[FIRST_ROW + row] = rows[row];
  }
  screen.lines[HELP_LINE] = "Fire: start  SELECT: Booster";
  char last[LAST_BYTES];
  if (pages > 1U) {
    (void)snprintf(last, LAST_BYTES, "%.10s %s  < page %lu of %lu >",
                   RELEASE_VERSION, tvFigures[console].name,
                   (unsigned long)((cursor / ROWS) + 1U), (unsigned long)pages);
  } else {
    (void)snprintf(last, LAST_BYTES, "%.10s %s", RELEASE_VERSION,
                   tvFigures[console].name);
  }
  screen.lines[LAST_LINE] = last;
  (void)text_show(&screen);
}

static void choose(void) {
  if (cursor + 1U < demosCount) {
    demos_goTo(cursor + 1U);
  } else {
    vcsromSelectAsk = SELECT_ASK_UP;  // from the menu: Booster
  }
}

bool menu_start(RomemulEntry* rom, const uint8_t* image,
                tv_standard_t standard) {
  console = standard;
  const uint32_t from = vcsromCameFrom;
  cursor = from == DEMOS_MENU || from >= demosCount ? 0 : from - 1U;
  joystick_init(&joystick);
  centred = false;
  if (!text_start(rom, image)) return false;
  show();
  return true;
}

void menu_poll(void) {
  InputSet set;
  if (input_get(&set) && input_staleFrames() <= STALE_FRAMES) {
    if ((set.swcha & NO_DIRECTION) == NO_DIRECTION) centred = true;
    joystick_set(&joystick, centred ? set.swcha : NO_DIRECTION, set.fire,
                 set.frame);
  } else {
    joystick_stop(&joystick);
  }
  const uint32_t before = cursor;
  const uint32_t end = demosCount - 1U;
  switch (joystick_next(&joystick)) {
    case JOYSTICK_UP:
      cursor = cursor == 0U ? end : cursor - 1U;
      break;
    case JOYSTICK_DOWN:
      cursor = cursor == end ? 0U : cursor + 1U;
      break;
    case JOYSTICK_LEFT:
      if (cursor >= ROWS) cursor -= ROWS;
      break;
    case JOYSTICK_RIGHT:
      // The last page may be shorter: its last line.
      if ((cursor / ROWS) < (end / ROWS)) {
        cursor = cursor + ROWS > end ? end : cursor + ROWS;
      }
      break;
    case JOYSTICK_FIRE:
      choose();
      break;
    default:
      break;
  }
  if (cursor != before) show();
}
