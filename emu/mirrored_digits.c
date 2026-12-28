/**
 * File: mirrored_digits.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: digits.c with one fault, for the build that must fail
 * tests/emu/app_test.py: each digit is drawn from its right to its left.
 */

#include "include/digits.h"
#include "include/fb.h"

static void drawRight(const Digits* place, uint32_t number, uint8_t colour);
void digits_draw(const Digits* place, uint32_t number, uint8_t colour) {
  drawRight(place, number, colour);
  for (uint32_t row = 0; row < DIGITS_ROWS(place->dotRows); row++) {
    for (uint32_t i = 0; i < place->count; i++) {
      uint8_t* const cells =
          &fbPicture.cells[place->row + row][place->column + (4U * i)];
      const uint8_t first = cells[0];
      cells[0] = cells[2];
      cells[2] = first;
    }
  }
}
#define digits_draw static drawRight
#include "../rp/src/digits.c"
