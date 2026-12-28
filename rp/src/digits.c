/**
 * File: digits.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A number in the framebuffer's picture (see digits.h).
 */

#include "include/digits.h"

#include "include/fb.h"

#define DECIMAL 10U
#define NINE 9U
#define DOTS 5U
#define GLYPH_COLUMNS 3U
#define STRIDE 4U  // a digit and the cell after it

// Each dot row's cells, left to right in bits 2-0.
static const uint8_t font[DECIMAL][DOTS] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
    {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
    {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};

void digits_draw(const Digits* place, uint32_t number, uint8_t colour) {
  uint32_t left = number;  // what does not fit in `count` digits
  for (uint32_t i = 0; i < place->count; i++) left /= DECIMAL;
  for (uint32_t digit = place->count; digit-- > 0U; number /= DECIMAL) {
    const uint8_t* const glyph = font[left != 0U ? NINE : number % DECIMAL];
    for (uint32_t down = 0; down < DIGITS_ROWS(place->dotRows); down++) {
      const uint32_t row = place->row + down;
      const uint32_t dots = glyph[down / place->dotRows];
      for (uint32_t across = 0; across < GLYPH_COLUMNS; across++) {
        const uint32_t column = place->column + (digit * STRIDE) + across;
        if (row >= fb_rows() || column >= FB_COLUMNS) continue;
        fbPicture.colours[row] = colour;
        fbPicture.cells[row][column] =
            (dots >> (GLYPH_COLUMNS - 1U - across)) & 1U;
      }
    }
  }
}
