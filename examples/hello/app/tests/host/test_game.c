// units: rp/src/game.c rp/src/digits.c rp/src/fb.c rp/src/fbconv.c rp/src/effect.c rp/src/sample.c rp/src/tvsetting.c
// The game's rules, with no console: where the square goes, for PAL and NTSC.
#include <stdbool.h>
#include <stdint.h>

#include "include/fb.h"
#include "include/frame.h"
#include "include/game.h"
#include "include/input.h"
#include "test.h"

static RomemulEntry rom[ROMEMUL_ROM_SIZE];
uint32_t time_us_32(void) { return 0; }
// What sample.c calls, for the day the game plays a clip.
volatile uint32_t vcsromFrameMarks;
void __dmb(void) {}

#define NONE 0xFFU
#define RIGHT 0x7FU
#define LEFT 0xBFU
#define DOWN 0xDFU
#define UP 0xEFU
static InputSet held = {.swcha = NONE, .fire = NONE, .swchb = NONE};
static uint32_t stale;
bool input_get(InputSet* set) {
  *set = held;
  return true;
}
uint32_t input_staleFrames(void) { return stale; }

static void frames(tv_standard_t standard, uint8_t swcha, uint32_t count) {
  held.swcha = swcha;
  while (count-- > 0) game_frame(rom, standard);
}

// The square is 3 by 11 cells with its corner there, and nothing else is lit
// but the two lines.
static void square(uint32_t column, uint32_t row) {
  uint32_t wrong = 0;
  for (uint32_t r = 0; r < fb_rows(); r++) {
    for (uint32_t c = 0; c < FB_COLUMNS; c++) {
      const bool lit =
          r == 0 || r == fb_rows() - 1U || (r - row < 11U && c - column < 3U);
      wrong += (fbPicture.cells[r][c] != 0) != lit;
    }
  }
  CHECK_EQ(wrong, 0);
}

// In half a second, `half` frames, the square goes down `down` rows.
static void play(tv_standard_t standard, uint32_t rows, uint32_t half,
                 uint32_t down, uint8_t colour, uint8_t fire) {
  const uint32_t middle = (rows - 11U) / 2U;
  CHECK(game_start(rom, NULL, standard));
  square(18, middle);
  CHECK_EQ(fbPicture.colours[middle], colour);
  CHECK_EQ(fbPicture.colours[0], 0x06);
  CHECK_EQ(fbPicture.colours[rows - 1U], 0x06);
  frames(standard, NONE, 10);
  square(18, middle);

  // As far across on both, and as much of the height.
  frames(standard, DOWN, half);
  square(18, middle + down);
  frames(standard, RIGHT, half);
  square(24, middle + down);
  frames(standard, RIGHT & LEFT, half);  // no stick does this
  square(24, middle + down);

  // To each corner, and no further.
  frames(standard, RIGHT & DOWN, 200);
  square(37, rows - 12U);
  frames(standard, LEFT & UP, 200);
  square(0, 1);

  held.fire = 0x7FU;
  frames(standard, NONE, 1);
  CHECK_EQ(fbPicture.colours[1], fire);
  held.fire = NONE;
  held.swchb = 0xFEU;  // RESET
  frames(standard, NONE, 1);
  square(18, middle);
  held.swchb = NONE;

  // The 2600 stops sending: the stick is not held any more.
  stale = 3;
  frames(standard, DOWN, 5);
  square(18, middle);
  stale = 0;
}

int main(void) {
  play(TV_PAL, 113, 25, 25, 0x56, 0x66);
  play(TV_NTSC, 95, 30, 21, 0xC6, 0x46);
  TEST_END();
}
