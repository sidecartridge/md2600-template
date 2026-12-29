/**
 * File: digits.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A number in the framebuffer's picture: a score, a clock. The
 * board draws it as cells, like the rest of the picture. The page:
 * docs/digits.md.
 *
 *   static const Digits score = {
 *       .row = 5, .column = 1, .count = 4, .dotRows = DIGITS_TALL};
 *   digits_draw(&score, game.score, colour);
 */

#ifndef DIGITS_H
#define DIGITS_H

#include <stdint.h>

// A digit is 3 cells wide and 5 dots high, with a cell to the next one. The
// rows of a dot: 2 when there is little room, 3 for a digit's own shape.
#define DIGITS_LOW 2U
#define DIGITS_TALL 3U
#define DIGITS_ROWS(dotRows) (5U * (dotRows))
#define DIGITS_COLUMNS(count) ((4U * (count)) - 1U)

// Where a number goes, and how it looks.
typedef struct {
  uint32_t row;  // of its top left cell in fbPicture
  uint32_t column;
  uint32_t count;    // how many digits, with zeros at the left
  uint32_t dotRows;  // DIGITS_LOW or DIGITS_TALL
} Digits;

// Into fbPicture, between fb_copy() and fb_show(), after the picture is
// cleared: the number's cells, lit and not, and the colour of its rows, which
// is whatever else is on them too. A number with more digits than `count` is
// shown as nines. What falls outside the picture is not drawn.
void digits_draw(const Digits* place, uint32_t number, uint8_t colour);

#endif  // DIGITS_H
