// units: rp/src/fbdemo.c rp/src/fb.c rp/src/fbconv.c rp/src/tvsetting.c
// The framebuffer's demo, for PAL and NTSC: every cell of its pictures, its
// meter, whose time is not the emulator's to give, and the late copy.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "include/fb.h"
#include "include/fbdemo.h"
#include "include/input.h"
#include "test.h"

static RomemulEntry rom[ROMEMUL_ROM_SIZE];

// The timer: a read of it takes `step`.
static uint32_t now;
static uint32_t step;
uint32_t time_us_32(void) {
  now += step;
  return now;
}

#define NO_FIRE 0xC0U
#define FIRE 0x40U
static uint8_t fire = NO_FIRE;
bool input_get(InputSet* set) {
  *set = (InputSet){.swcha = 0xFF, .fire = fire, .swchb = 0xFF};
  return true;
}
uint32_t input_staleFrames(void) { return 1; }

// The cells lit on the meter's second row, and that row's colour.
static uint32_t meter(uint8_t* colour) {
  const uint32_t row = fb_rows() - 5U;
  uint32_t lit = 0;
  for (uint32_t i = 0; i < FB_COLUMNS; i++) lit += fbPicture.cells[row][i];
  *colour = fbPicture.colours[row];
  return lit;
}

// From the mark to the next picture's end the timer is read five times more, so
// that work takes five steps. The next picture shows it, and its meter is
// `cells` wide.
static void meterAfter(tv_standard_t standard, uint32_t stepUs, uint32_t cells,
                       uint8_t inColour) {
  uint8_t colour = 0;
  step = stepUs;
  CHECK(fbdemo_start(rom, NULL, standard));
  fbdemo_frame(rom, standard);
  fbdemo_frame(rom, standard);
  CHECK_EQ(meter(&colour), cells);
  CHECK_EQ(colour, inColour);
}

static int bounce(int n, int span) {
  return span - abs((n % (2 * span)) - span);
}

// The cells of the picture `number` that are not the demo's, over its field and
// the black row under it.
static uint32_t wrongCells(int number) {
  const int field = (int)fb_rows() - 7;
  const int bar = bounce(number, 37);
  const int across = 5 + bounce(number / 3, 29);
  const int down = 18 + bounce(number, field - 37);
  uint32_t wrong = 0;
  for (int row = 0; row <= field; row++) {
    for (int column = 0; column < (int)FB_COLUMNS; column++) {
      const int dy = row - down;
      const int dx = column - across;
      const bool ball = (dy * dy) + (14 * dx * dx) <= 18 * 18;
      const bool inBar = row < field && column >= bar && column < bar + 3;
      wrong += (fbPicture.cells[row][column] != 0) != (ball != inBar);
    }
  }
  return wrong;
}

static void demo(tv_standard_t standard, uint32_t halfFrameUs, uint32_t usual,
                 uint8_t inTime, uint8_t late) {
  // 45 lines of PAL are 2892 us, 37 of NTSC 2356: 40 cells.
  meterAfter(standard, 0, 0, inTime);
  meterAfter(standard, 1, 1, inTime);
  meterAfter(standard, 54, usual, inTime);
  meterAfter(standard, 1000, FB_COLUMNS, late);

  // Fire held: nothing is put in until half the frame, and then once.
  step = 0;
  CHECK(fbdemo_start(rom, NULL, standard));
  const uint32_t copied = vcsromFb.copied;
  fire = FIRE;
  fbdemo_frame(rom, standard);
  now += halfFrameUs - 1U;
  fbdemo_poll();
  CHECK_EQ(vcsromFb.copied, copied);
  now += 1U;
  fbdemo_poll();
  fbdemo_poll();
  CHECK_EQ(vcsromFb.copied, copied + 1U);
  fire = NO_FIRE;
  fbdemo_frame(rom, standard);
  CHECK_EQ(vcsromFb.copied, copied + 2U);
  fbdemo_poll();
  CHECK_EQ(vcsromFb.copied, copied + 2U);

  // The ball and the bar, cell by cell, as they cross the screen: one past an
  // edge would be in the row below.
  CHECK(fbdemo_start(rom, NULL, standard));
  for (int number = 0; number < 1000; number++) {
    CHECK_EQ(wrongCells(number), 0);
    fbdemo_frame(rom, standard);
  }
}

int main(void) {
  demo(TV_PAL, 10000, 4, 0x56, 0x66);
  demo(TV_NTSC, 8333, 5, 0xC6, 0x46);
  TEST_END();
}
