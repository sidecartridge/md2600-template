// units: rp/src/inputdemo.c rp/src/input.c
// defines: -DVCSROM_INPUT=1
// The input windows' demo: its bands, each input held alone, for PAL and NTSC.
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
  bands(TV_PAL);
  bands(TV_NTSC);
  TEST_END();
}
