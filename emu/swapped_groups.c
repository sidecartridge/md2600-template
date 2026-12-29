/**
 * File: swapped_groups.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: bitmap.c with one fault, for the build that must fail
 * tests/emu/app_test.py: each kernel's columns have the other one's colours,
 * which shows only in the rows where they are not the same.
 */

#define bitmap_show bitmap_showRight
#include "../rp/src/bitmap.c"
#undef bitmap_show

void bitmap_show(const BitmapPicture* picture) {
  static uint8_t swapped[BITMAP_ROWS_TALL * BITMAP_GROUPS];
  const uint32_t rows = picture->twoFrames ? BITMAP_ROWS_TALL : BITMAP_ROWS;
  for (uint32_t i = 0; i < rows * BITMAP_GROUPS; i++) {
    swapped[i] = picture->colours[i ^ 2U];
  }
  BitmapPicture other = *picture;
  other.colours = swapped;
  bitmap_showRight(&other);
}
