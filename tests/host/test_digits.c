// units: rp/src/digits.c rp/src/fb.c rp/src/fbconv.c rp/src/tvsetting.c
// The digits: each one's shape in both heights, zeros at the left, a number
// that does not fit, the edges of the picture, and nothing else touched.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "include/digits.h"
#include "include/fb.h"
#include "test.h"

static RomemulEntry rom[ROMEMUL_ROM_SIZE];
uint32_t time_us_32(void) { return 0; }

// clang-format off
static const char* const glyphs[10] = {
    "###"
    "#.#"
    "#.#"
    "#.#"
    "###",
    ".#."
    "##."
    ".#."
    ".#."
    "###",
    "###"
    "..#"
    "###"
    "#.."
    "###",
    "###"
    "..#"
    "###"
    "..#"
    "###",
    "#.#"
    "#.#"
    "###"
    "..#"
    "..#",
    "###"
    "#.."
    "###"
    "..#"
    "###",
    "###"
    "#.."
    "###"
    "#.#"
    "###",
    "###"
    "..#"
    "..#"
    "..#"
    "..#",
    "###"
    "#.#"
    "###"
    "#.#"
    "###",
    "###"
    "#.#"
    "###"
    "..#"
    "###"};
// clang-format on

#define BEFORE 7U  // what every cell and colour had
#define COLOUR 0x2EU

// The number drawn over a picture with something in every cell, against `text`.
static void drawn(const Digits* place, uint32_t number, const char* text) {
  memset(&fbPicture, BEFORE, sizeof(fbPicture));
  digits_draw(place, number, COLOUR);
  uint32_t wrong = 0;
  for (uint32_t row = 0; row < FB_MAX_ROWS; row++) {
    const uint32_t down = row - place->row;
    const bool on = row >= place->row && down < 5U * place->dotRows &&
                    row < fb_rows() && place->column < FB_COLUMNS;
    wrong += fbPicture.colours[row] != (on ? COLOUR : BEFORE);
    for (uint32_t column = 0; column < FB_COLUMNS; column++) {
      const uint32_t across = column - place->column;
      uint8_t want = BEFORE;
      if (on && column >= place->column && across / 4U < strlen(text) &&
          across % 4U != 3U) {
        const uint32_t digit = (uint32_t)(text[across / 4U] - '0');
        want =
            glyphs[digit][(down / place->dotRows * 3U) + (across % 4U)] == '#';
      }
      wrong += fbPicture.cells[row][column] != want;
    }
  }
  CHECK_EQ(wrong, 0);
  if (wrong != 0U) printf("%lu as %s\n", (unsigned long)number, text);
}

int main(void) {
  for (tv_standard_t standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    fb_start(rom, standard);
    for (uint32_t dotRows = DIGITS_LOW; dotRows <= DIGITS_TALL; dotRows++) {
      Digits place = {.row = 5, .column = 1, .count = 5, .dotRows = dotRows};
      CHECK_EQ(DIGITS_ROWS(dotRows), dotRows == DIGITS_LOW ? 10 : 15);
      drawn(&place, 1234, "01234");
      drawn(&place, 56789, "56789");
      drawn(&place, 0, "00000");
      // One that does not fit: nines, and never its last digits.
      drawn(&place, 99999, "99999");
      drawn(&place, 100000, "99999");
      drawn(&place, UINT32_MAX, "99999");
      place.count = 1;
      drawn(&place, 9, "9");
      drawn(&place, 10, "9");
      // The whole width, and the longest number there is.
      place = (Digits){.column = 0, .count = 10, .dotRows = dotRows};
      CHECK_EQ(DIGITS_COLUMNS(10U), 39);
      drawn(&place, UINT32_MAX, "4294967295");
      // Over the right edge, over the last row, and out of the picture.
      place = (Digits){.row = fb_rows() - DIGITS_ROWS(dotRows),
                       .column = 34,
                       .count = 3,
                       .dotRows = dotRows};
      drawn(&place, 428, "428");
      place.row = fb_rows() - 4U;
      drawn(&place, 428, "428");
      place.row = fb_rows();
      drawn(&place, 428, "428");
      place = (Digits){.column = 40, .count = 2, .dotRows = dotRows};
      drawn(&place, 42, "42");
    }
  }
  TEST_END();
}
