// units: rp/src/input.c rp/src/inputdemo.c
// defines: -DVCSROM_INPUT=1
// The input windows: which reads make a set, and the demo's bands, each input
// held alone, for PAL and NTSC.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "include/input.h"
#include "include/inputdemo.h"
#include "test.h"

volatile uint32_t vcsromFrameMarks;  // frame.c's

#define NONE 0xFFU
#define NO_FIRE 0xC0U
#define COLOURS 0x700U
#define BANDS 15U
#define OFF 0x02U

static uint8_t counter;

// A frame of the 2600's: the mark, then the four reads.
static void frame(uint8_t swcha, uint8_t fire, uint8_t swchb) {
  vcsromFrameMarks++;
  input_take(WINDOW_SWCHA_PAGE, swcha);
  input_take(WINDOW_FIRE_PAGE, fire);
  input_take(WINDOW_SWCHB_PAGE, swchb);
  input_take(WINDOW_FRAME_PAGE, ++counter);
}

static void sets(void) {
  InputSet in;
  CHECK(!input_get(&in));

  // Nothing is published before FRAME, and then all of it.
  input_take(WINDOW_SWCHA_PAGE, 0x7F);
  input_take(WINDOW_FIRE_PAGE, 0x40);
  input_take(WINDOW_SWCHB_PAGE, 0x0A);
  CHECK(!input_get(&in));
  input_take(WINDOW_FRAME_PAGE, 0xFE);
  CHECK(input_get(&in));
  CHECK_EQ(in.swcha, 0x7F);
  CHECK_EQ(in.fire, 0x40);
  CHECK_EQ(in.swchb, 0x0A);
  CHECK_EQ(in.frame, 0xFE);

  // A set with a value missing leaves the last one, and nothing of it stays
  // for the next.
  input_take(WINDOW_SWCHA_PAGE, 0x00);
  input_take(WINDOW_FIRE_PAGE, 0x00);
  input_take(WINDOW_FRAME_PAGE, 0xFF);
  input_take(WINDOW_SWCHB_PAGE, 0x00);
  input_take(WINDOW_FRAME_PAGE, 0x00);
  CHECK_EQ(vcsromInput.partial, 2);
  CHECK_EQ(vcsromInput.sets, 1);
  CHECK(input_get(&in));
  CHECK_EQ(in.swcha, 0x7F);

  // The two frames above are counted when the next set comes, across the
  // counter's wrap.
  counter = 0x00;
  frame(NONE, NO_FIRE, NONE);
  CHECK_EQ(vcsromInput.missedFrames, 2);
  CHECK_EQ(vcsromInput.sets, 2);

  // A page that is no window's is not taken.
  input_take(0xCU, 0x00);
  input_take(0x7U, 0x00);
  CHECK_EQ(vcsromInput.reads[0] + vcsromInput.reads[1] + vcsromInput.reads[2] +
               vcsromInput.reads[3],
           13);

  // Its age, in the console's frames.
  CHECK_EQ(input_staleFrames(), 0);
  vcsromFrameMarks += 3;
  CHECK_EQ(input_staleFrames(), 3);
}

static RomemulEntry rom[ROMEMUL_ROM_SIZE];

// The bands lit in the colours of `standard`, a bit each; nothing else of the
// ROM written.
static uint32_t drawn(tv_standard_t standard) {
  static const uint8_t hues[TV_STANDARDS][3] = {{0x66, 0xD6, 0x56},
                                                {0x46, 0x86, 0xC6}};
  memset(rom, 0xEE, sizeof(rom));
  inputdemo_frame(rom, standard);
  uint32_t found = 0;
  for (uint32_t i = 0; i < BANDS; i++) {
    if (rom[COLOURS + i] == hues[standard][i / 5U]) {
      found |= 1U << i;
    } else {
      CHECK_EQ(rom[COLOURS + i], OFF);
    }
    rom[COLOURS + i] = 0xEE;
  }
  uint32_t others = 0;
  for (uint32_t i = 0; i < ROMEMUL_ROM_SIZE; i++) others += rom[i] != 0xEE;
  CHECK_EQ(others, 0);
  return found;
}

static void bands(tv_standard_t standard) {
  // From the top: player 0's right, left, down, up and fire, player 1's, then
  // RESET, SELECT, black and white, left and right difficulty B.
  static const struct {
    uint8_t swcha, fire, swchb;
  } alone[BANDS] = {
      {0x7F, 0xC0, 0xFF}, {0xBF, 0xC0, 0xFF}, {0xDF, 0xC0, 0xFF},
      {0xEF, 0xC0, 0xFF}, {0xFF, 0x40, 0xFF}, {0xF7, 0xC0, 0xFF},
      {0xFB, 0xC0, 0xFF}, {0xFD, 0xC0, 0xFF}, {0xFE, 0xC0, 0xFF},
      {0xFF, 0x80, 0xFF}, {0xFF, 0xC0, 0xFE}, {0xFF, 0xC0, 0xFD},
      {0xFF, 0xC0, 0xF7}, {0xFF, 0xC0, 0xBF}, {0xFF, 0xC0, 0x7F},
  };
  for (uint32_t i = 0; i < BANDS; i++) {
    frame(alone[i].swcha, alone[i].fire, alone[i].swchb);
    vcsromFrameMarks++;  // drawn at the next mark
    CHECK_EQ(drawn(standard), 1U << i);
    vcsromFrameMarks--;
  }
  // The switches' unused bits light nothing.
  frame(NONE, NO_FIRE, 0xCB);
  CHECK_EQ(drawn(standard), 0);
  frame(0x00, 0x00, 0x00);
  CHECK_EQ(drawn(standard), (1U << BANDS) - 1U);
  // The 6507 stops sending: nothing is held any more.
  vcsromFrameMarks += 2;
  CHECK_EQ(drawn(standard), (1U << BANDS) - 1U);
  vcsromFrameMarks++;
  CHECK_EQ(drawn(standard), 0);
}

int main(void) {
  // Before the first set, nothing is lit.
  CHECK_EQ(drawn(TV_PAL), 0);
  sets();
  bands(TV_PAL);
  bands(TV_NTSC);
  TEST_END();
}
