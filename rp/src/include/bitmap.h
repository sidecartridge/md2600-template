/**
 * File: bitmap.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A picture 128 pixels across on the TV, with no bus stuffing, for
 * the program textpagerom.asm with STREAMED=1 and BITMAP=1: each row is a line
 * of 6507 code (bmpcode.h), which goes through the program's two regions
 * (stream.h). The app fills the pixels and the colours, and shows them:
 *
 *   static uint8_t pixels[BITMAP_ROWS * BITMAP_ROW_BYTES];
 *   static uint8_t colours[BITMAP_ROWS * BITMAP_GROUPS];
 *   memset(colours, 0x0E, sizeof(colours));
 *   bitmap_set(pixels, 10, 20);
 *   const BitmapPicture picture = {.pixels = pixels, .colours = colours};
 *   bitmap_show(&picture);
 *
 * One line of the TV has half the columns, by one of two kernels, A or B:
 *
 *   A  0-7   16-23   32-39 48-55 64-71   89-96  105-112 121-127
 *   B  8-15  24-31   40-47 56-63 72-79   80-87  96-103  112-119
 *
 * So a picture is steady with a row on two lines, A's and B's, or it has twice
 * the rows, a line each, and takes two frames: that one flickers. No kernel
 * draws the columns 88, 104 and 120: nothing one pixel wide goes there. The
 * page: docs/bitmap.md.
 */

#ifndef BITMAP_H
#define BITMAP_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

#define BITMAP_WIDTH 128U
#define BITMAP_ROW_BYTES 16U
#define BITMAP_BYTE_COLS 8U
#define BITMAP_LEFTMOST 0x80U
#define BITMAP_ROWS 96U        // of a steady picture; NTSC shows the first 95
#define BITMAP_ROWS_TALL 192U  // over two frames; NTSC, the first 190
// A row's colours, one for each group of columns: A's outside 32-79, A's in
// 32-79, B's outside, B's inside.
#define BITMAP_GROUPS 4U

typedef struct {
  const uint8_t* pixels;   // BITMAP_ROW_BYTES a row, bit 7 the leftmost; 1 lit
  const uint8_t* colours;  // BITMAP_GROUPS a row, the TIA's
  uint8_t background;
  bool twoFrames;  // BITMAP_ROWS_TALL rows in place of BITMAP_ROWS
} BitmapPicture;

// Read over SWD.
typedef struct {
  uint32_t shown;       // the pictures taken by bitmap_show()
  uint32_t frames;      // frames core 1 put on the TV
  uint32_t buildUs;     // the last bitmap_show(), microseconds
  uint32_t buildMaxUs;  // the longest
} BitmapStats;
extern volatile BitmapStats vcsromBitmap;

// Start, once, with the program served from `rom`: black until the first
// picture. It takes core 1 and three of pio2's state machines (stream.h). False
// when it could not have them.
bool bitmap_start(RomemulEntry* rom, tv_standard_t standard);

// Put `picture` on the TV, from the next frame on. Core 0's. The picture and
// what it points to can go away after. Once a frame at most, or once every two
// with twoFrames: both of them show the same picture, and one more call waits
// for them.
void bitmap_show(const BitmapPicture* picture);

// The rows that `standard` shows.
uint32_t bitmap_rows(tv_standard_t standard, bool twoFrames);

// Light a pixel. No check: `col` below BITMAP_WIDTH, `row` below the rows.
static inline void bitmap_set(uint8_t* pixels, uint32_t col, uint32_t row) {
  pixels[(row * BITMAP_ROW_BYTES) + (col / BITMAP_BYTE_COLS)] |=
      (uint8_t)(BITMAP_LEFTMOST >> (col % BITMAP_BYTE_COLS));
}

#endif  // BITMAP_H
