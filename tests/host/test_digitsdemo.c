// units: rp/src/digits.c rp/src/fb.c rp/src/fbconv.c rp/src/tvsetting.c
// The digits' demo: what is a press, the clock on PAL and on NTSC, its end, and
// RESET.
#include <stdbool.h>
#include <stdint.h>

#include "../../rp/src/digitsdemo.c"
#include "test.h"

static RomemulEntry rom[ROMEMUL_ROM_SIZE];
uint32_t time_us_32(void) { return 0; }

#define NONE 0xFFU
#define FIRE 0x7FU
static InputSet held;
static bool sending;
static uint32_t stale;
bool input_get(InputSet* set) {
  if (sending) *set = held;
  return sending;
}
uint32_t input_staleFrames(void) { return stale; }

static tv_standard_t standard;
static void frames(uint8_t fire, uint8_t swchb, uint32_t count) {
  held = (InputSet){.swcha = NONE, .fire = fire, .swchb = swchb};
  while (count-- > 0U) digitsdemo_frame(rom, standard);
}

// The whole picture: the score, and the clock with its two dots.
static void shows(uint32_t points, uint32_t minute, uint32_t second) {
  static const Digits at[] = {
      {.row = 30, .column = 12, .count = 4, .dotRows = DIGITS_TALL},
      {.row = 60, .column = 13, .count = 1, .dotRows = DIGITS_LOW},
      {.row = 60, .column = 19, .count = 2, .dotRows = DIGITS_LOW}};
  static FbPicture now;
  now = fbPicture;
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  digits_draw(&at[0], points, 0);
  digits_draw(&at[1], minute, 0);
  digits_draw(&at[2], second, 0);
  fbPicture.cells[62][17] = fbPicture.cells[63][17] = 1;
  fbPicture.cells[66][17] = fbPicture.cells[67][17] = 1;
  CHECK(memcmp(fbPicture.cells, now.cells, sizeof(now.cells)) == 0);
  fbPicture = now;
}

int main(void) {
  for (standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    const uint32_t rate = tvFigures[standard].framesPerSec;
    const Look* const look = &looks[standard];
    sending = false;
    stale = 0;
    CHECK(digitsdemo_start(rom, NULL, standard));
    CHECK_EQ(secondsLeft(standard), 60);
    shows(0, 1, 0);
    frames(FIRE, NONE, 1);  // no set yet
    sending = true;
    frames(FIRE, NONE, 20);  // held since the menu
    CHECK_EQ(demo.score, 0);
    frames(NONE, NONE, 1);
    frames(FIRE, NONE, 5);
    CHECK_EQ(demo.score, 10);
    frames(0xBFU, NONE, 1);  // player 1's
    CHECK_EQ(demo.score, 10);
    stale = 3;  // the 2600 stopped sending: no press, and the clock goes on
    frames(FIRE, NONE, 1);
    CHECK_EQ(demo.score, 10);
    stale = 0;
    frames(NONE, 0xFEU, 1);
    CHECK_EQ(demo.score, 0);
    CHECK_EQ(demo.frames, 0);
    shows(0, 1, 0);
    // Fire pressed during RESET is no point, nor when RESET is let go.
    frames(FIRE, 0xFEU, 1);
    CHECK_EQ(demo.score, 0);
    frames(FIRE, NONE, 1);
    CHECK_EQ(demo.score, 0);
    frames(NONE, 0xFEU, 1);
    frames(NONE, NONE, rate - 1U);
    CHECK_EQ(secondsLeft(standard), 60);
    frames(NONE, NONE, 1);
    CHECK_EQ(secondsLeft(standard), 59);
    shows(0, 0, 59);
    CHECK_EQ(fbPicture.colours[CLOCK_ROW], look->clock);
    frames(NONE, NONE, (59U * rate) - 2U);
    CHECK_EQ(secondsLeft(standard), 1);
    frames(FIRE, NONE, 1);
    CHECK_EQ(demo.score, 10);
    frames(NONE, NONE, 1);
    CHECK_EQ(secondsLeft(standard), 0);
    CHECK_EQ(fbPicture.colours[CLOCK_ROW], look->over);
    shows(10, 0, 0);
    frames(FIRE, NONE, 1);  // too late
    CHECK_EQ(demo.score, 10);
    frames(NONE, NONE, 3U * rate);
    CHECK_EQ(secondsLeft(standard), 0);
    frames(NONE, 0xFEU, 1);
    CHECK_EQ(secondsLeft(standard), 60);
  }
  TEST_END();
}
