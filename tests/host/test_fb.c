// units: rp/src/fb.c rp/src/fbconv.c rp/src/fbdemo.c rp/src/tvsetting.c
// The framebuffer: what fb_show() and fb_copy() write in the ROM and when, for
// PAL and NTSC; and the demo's meter, whose time is not the emulator's to give.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "include/fb.h"
#include "include/fb_layout.h"
#include "include/fbdemo.h"
#include "include/input.h"
#include "test.h"

#define EMPTY 0xEEU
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

// The bytes of the ROM that are not `EMPTY`.
static uint32_t written(void) {
  uint32_t count = 0;
  for (uint32_t i = 0; i < ROMEMUL_ROM_SIZE; i++) count += rom[i] != EMPTY;
  return count;
}

static void pictures(tv_standard_t standard, uint32_t rows) {
  memset(rom, EMPTY, sizeof(rom));
  memset(&fbPicture, 0xFF, sizeof(fbPicture));  // as a power-on leaves it
  fb_start(rom, standard);
  CHECK_EQ(fb_rows(), rows);
  CHECK_EQ(fbPicture.cells[rows - 1][FB_COLUMNS - 1], 0);
  fb_copy();
  CHECK_EQ(written(), 0);  // nothing finished yet

  // A cell of each register, on the last row; any value but 0 is lit.
  const uint32_t last = rows - 1;
  static const uint8_t columns[] = {0, 4, 12, 20, 24, 32};
  for (uint32_t i = 0; i < 6; i++) fbPicture.cells[last][columns[i]] = 0x80;
  fbPicture.colours[last] = 0x5A;
  fb_show();
  CHECK_EQ(written(), 0);
  // Drawn after fb_show(): not of this picture.
  fbPicture.cells[last][1] = 1;
  fb_copy();
  CHECK_EQ(written(), FB_ARRAYS * rows);  // and not a byte more
  CHECK_EQ(rom[FB_COLPF_OFFSET + last], 0x5A);
  CHECK_EQ(rom[FB_PF0L_OFFSET + last], 0x10);
  CHECK_EQ(rom[FB_PF1L_OFFSET + last], 0x80);
  CHECK_EQ(rom[FB_PF2L_OFFSET + last], 0x01);
  CHECK_EQ(rom[FB_PF0R_OFFSET + last], 0x10);
  CHECK_EQ(rom[FB_PF1R_OFFSET + last], 0x80);
  CHECK_EQ(rom[FB_PF2R_OFFSET + last], 0x01);
  CHECK_EQ(rom[FB_COLPF_OFFSET], 0);

  // Copied once; and of two shown, the last.
  memset(rom, EMPTY, sizeof(rom));
  fb_copy();
  CHECK_EQ(written(), 0);
  fb_show();
  fbPicture.colours[last] = 0x24;
  fb_show();
  fb_copy();
  CHECK_EQ(rom[FB_COLPF_OFFSET + last], 0x24);
  CHECK_EQ(rom[FB_PF0L_OFFSET + last], 0x30);
}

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
  pictures(TV_PAL, 113);
  pictures(TV_NTSC, 95);
  demo(TV_PAL, 10000, 4, 0x56, 0x66);
  demo(TV_NTSC, 8333, 5, 0xC6, 0x46);
  TEST_END();
}
