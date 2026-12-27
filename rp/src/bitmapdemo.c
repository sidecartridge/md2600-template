/**
 * File: bitmapdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The bitmap's demo (see bitmapdemo.h).
 */

#include "include/bitmapdemo.h"

#include <string.h>

#include "include/bitmap.h"
#include "include/frame.h"
#include "include/landscape.h"
#include "pico/stdlib.h"

#define SCENE_SECONDS 6U
// The ruler: a line one pixel wide every 8 columns. No kernel draws the ones at
// 88, 104 and 120, and so they never show: the rule to know.
#define RULER_TOP 16U
#define RULER_ROWS 24U
#define RULER_STEP 8U
#define BALL 24U      // columns, and twice the rows: a pixel is twice as wide
#define BALL_TOP 48U  // it bounces from here down
#define BALL_STEP 2U  // pixels a picture
#define COLOUR_ROWS 12U  // of each colour, down the drawing
#define COLOURS 12U

static const uint8_t ballHues[TV_STANDARDS][COLOURS] = {
    [TV_PAL] = {0x0E, 0x0E, 0x2C, 0x4C, 0x6C, 0x8C, 0xAC, 0xCC, 0xBC, 0x9C,
                0x7C, 0x5C},
    [TV_NTSC] = {0x0E, 0x0E, 0x1C, 0x2C, 0x3C, 0x4C, 0x5C, 0x6C, 0x7C, 0x8C,
                 0xAC, 0xCC}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static uint8_t __uninitialized_ram(pixels)[BITMAP_ROWS_TALL * BITMAP_ROW_BYTES];
static uint8_t __uninitialized_ram(colours)[BITMAP_ROWS_TALL * BITMAP_GROUPS];
static bool drawing = true;  // on the TV, in place of the landscape

// There and back between 0 and `span`.
static uint32_t bounce(uint32_t step, uint32_t span) {
  const uint32_t place = step % (2U * span);
  return place < span ? place : (2U * span) - place;
}

static void draw(uint32_t step, uint32_t rows) {
  memset(pixels, 0, sizeof(pixels));
  for (uint32_t row = RULER_TOP; row < RULER_TOP + RULER_ROWS; row++) {
    for (uint32_t col = 0; col < BITMAP_WIDTH; col += RULER_STEP) {
      bitmap_set(pixels, col, row);
    }
  }
  const uint32_t left = bounce(step * BALL_STEP, BITMAP_WIDTH - BALL);
  const uint32_t top =
      BALL_TOP + bounce(step * BALL_STEP, rows - (2U * BALL) - BALL_TOP);
  for (uint32_t row = 0; row < 2U * BALL; row++) {
    for (uint32_t col = 0; col < BALL; col++) {
      // From the centre, in halves of a row.
      const int32_t across = (int32_t)(4U * col) - (int32_t)(2U * (BALL - 1U));
      const int32_t down = (int32_t)(2U * row) - (int32_t)((2U * BALL) - 1U);
      if ((across * across) + (down * down) < (int32_t)(4U * BALL * BALL)) {
        bitmap_set(pixels, left + col, top + row);
      }
    }
  }
}

static void show(uint32_t frame, tv_standard_t standard) {
  const uint32_t sceneFrames = SCENE_SECONDS * tvFigures[standard].framesPerSec;
  const uint32_t place = frame % (2U * sceneFrames);
  if (place < sceneFrames) {
    if (drawing) bitmap_show(&landscape[standard]);
    drawing = false;
    return;
  }
  if (place % 2U != 0U) return;  // a drawing takes two frames
  draw(frame / 2U, bitmap_rows(standard, true));
  const BitmapPicture picture = {.pixels = pixels,
                                 .colours = colours,
                                 .background = backgrounds[standard],
                                 .twoFrames = true};
  bitmap_show(&picture);
  drawing = true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
bool bitmapdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard) {
  (void)image;
  if (!bitmap_start(rom, standard)) return false;
  for (uint32_t row = 0; row < BITMAP_ROWS_TALL; row++) {
    memset(&colours[row * BITMAP_GROUPS],
           ballHues[standard][(row / COLOUR_ROWS) % COLOURS], BITMAP_GROUPS);
  }
  show(0, standard);
  return true;
}

// NOLINTNEXTLINE(readability-non-const-parameter)
void bitmapdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  show(vcsromFrameMarks, standard);
}
