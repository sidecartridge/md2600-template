// units: rp/src/menu.c rp/src/joystick.c
// defines: -DRELEASE_VERSION=\"v9.9.9\"
// The menu's list, longer than a page: what it shows, where each direction
// takes the cursor, and what fire asks. The text and the inputs are given here.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "include/demos.h"
#include "include/input.h"
#include "include/menu.h"
#include "include/select.h"
#include "include/text.h"
#include "test.h"

#define NONE 0xFFU
#define UP 0xEFU
#define DOWN 0xDFU
#define LEFT 0xBFU
#define RIGHT 0x7FU
#define FIRE 0x40U
#define NO_FIRE 0xC0U

// The menu and 19 demos: with Booster, 20 lines, three pages of 8, 8 and 4.
#define COUNT 20U
#define D(n) {.name = "Demo " #n}
const Demo demos[] = {{.name = "The menu"},
                      D(1),  D(2),  D(3),  D(4),  D(5),  D(6),  D(7),
                      D(8),  D(9),  D(10), D(11), D(12), D(13), D(14),
                      D(15), D(16), D(17), D(18),
                      {.name = "123456789012345678901234567890"}};
const uint32_t demosCount = COUNT;
const TvFigures tvFigures[TV_STANDARDS] = {[TV_PAL] = {.name = "PAL"},
                                           [TV_NTSC] = {.name = "NTSC"}};
volatile uint32_t vcsromCameFrom;
volatile uint32_t vcsromSelectAsk;

static uint32_t wentTo;
void demos_goTo(uint32_t number) { wentTo = number; }

static bool textStarts = true;
static uint32_t screens;
static char lines[TEXT_LINES][33];
bool text_start(RomemulEntry* rom, const uint8_t* image) {
  (void)rom;
  (void)image;
  return textStarts;
}
bool text_show(const TextScreen* screen) {
  CHECK_EQ(screen->columns, 32);
  for (int i = 0; i < TEXT_LINES; i++) {
    const char* line = screen->lines[i] != NULL ? screen->lines[i] : "";
    CHECK(strlen(line) <= 32);
    (void)snprintf(lines[i], sizeof(lines[i]), "%s", line);
  }
  screens++;
  return true;
}

static InputSet set = {.swcha = NONE, .fire = NO_FIRE, .swchb = NONE};
static bool sent;
static uint32_t stale;
bool input_get(InputSet* out) {
  *out = set;
  return sent;
}
uint32_t input_staleFrames(void) { return stale; }

static void frames(uint8_t swcha, uint8_t fire, int count) {
  sent = true;
  for (int i = 0; i < count; i++) {
    set.swcha = swcha;
    set.fire = fire;
    set.frame++;
    for (int turn = 0; turn < 3; turn++) menu_poll();
  }
}
static void press(uint8_t swcha, uint8_t fire) {
  frames(swcha, fire, 2);
  frames(NONE, NO_FIRE, 2);
}
static void begin(uint32_t from) {
  vcsromCameFrom = from;
  CHECK(menu_start(NULL, NULL, TV_PAL));
  frames(NONE, NO_FIRE, 1);
}

// The line under the cursor, which must be the only one.
static const char* chosen(void) {
  const char* found = "none";
  int cursors = 0;
  for (int i = 2; i < 10; i++) {
    if (lines[i][0] == '>') {
      cursors++;
      found = lines[i] + 2;
    }
  }
  CHECK_EQ(cursors, 1);
  return found;
}
#define CHOSEN(name) CHECK(strcmp(chosen(), name) == 0)
#define LINE(n, text) CHECK(strcmp(lines[n], text) == 0)

int main(void) {
  begin(DEMOS_MENU);
  CHOSEN("Demo 1");
  LINE(3, "  Demo 2");
  LINE(9, "  Demo 8");
  LINE(11, "v9.9.9 PAL  < page 1 of 3 >");
  const uint32_t once = screens;
  frames(NONE, NO_FIRE, 50);
  CHECK_EQ(screens, once);  // nothing moved: nothing written again

  // Down over the page's end; right to the last page, which is shorter; down
  // over the list's end; and up over its start.
  for (int i = 0; i < 7; i++) press(DOWN, NO_FIRE);
  CHOSEN("Demo 8");
  press(DOWN, NO_FIRE);
  CHOSEN("Demo 9");
  LINE(2, "> Demo 9");
  LINE(11, "v9.9.9 PAL  < page 2 of 3 >");
  press(LEFT, NO_FIRE);
  CHOSEN("Demo 1");
  press(LEFT, NO_FIRE);
  CHOSEN("Demo 1");
  for (int i = 0; i < 6; i++) press(DOWN, NO_FIRE);
  press(RIGHT, NO_FIRE);
  CHOSEN("Demo 15");
  press(RIGHT, NO_FIRE);
  CHOSEN("Back to Booster");
  LINE(4, "  123456789012345678901234567890");
  LINE(6, "");  // no line of the page before stays
  press(RIGHT, NO_FIRE);
  CHOSEN("Back to Booster");
  press(DOWN, NO_FIRE);
  CHOSEN("Demo 1");
  press(UP, NO_FIRE);
  CHOSEN("Back to Booster");

  // Fire: Booster as SELECT asks it, or the demo's number.
  CHECK_EQ(vcsromSelectAsk, SELECT_ASK_NONE);
  press(NONE, FIRE);
  CHECK_EQ(vcsromSelectAsk, SELECT_ASK_UP);
  CHECK_EQ(wentTo, 0);
  vcsromSelectAsk = SELECT_ASK_NONE;
  press(UP, NO_FIRE);
  press(NONE, FIRE);
  CHECK_EQ(wentTo, 19);
  CHECK_EQ(vcsromSelectAsk, SELECT_ASK_NONE);

  // Back from a demo: the cursor on it, and the fire still held is no press.
  wentTo = 0;
  vcsromCameFrom = 12;
  CHECK(menu_start(NULL, NULL, TV_NTSC));
  CHOSEN("Demo 12");
  LINE(11, "v9.9.9 NTSC  < page 2 of 3 >");
  frames(NONE, FIRE, 30);
  CHECK_EQ(wentTo, 0);
  // Nor does a direction still held move it, until the stick is centred.
  CHECK(menu_start(NULL, NULL, TV_NTSC));
  frames(UP, FIRE, 100);
  frames(RIGHT, NO_FIRE, 100);
  CHOSEN("Demo 12");
  // The inputs stop with a direction held: it does not go on.
  frames(NONE, NO_FIRE, 1);
  frames(DOWN, NO_FIRE, 1);
  CHOSEN("Demo 13");
  stale = 3;
  frames(DOWN, NO_FIRE, 60);
  CHOSEN("Demo 13");
  stale = 0;

  // A number there is not: the first. And a text that does not start.
  begin(COUNT);
  CHOSEN("Demo 1");
  textStarts = false;
  CHECK(!menu_start(NULL, NULL, TV_PAL));
  TEST_END();
}
