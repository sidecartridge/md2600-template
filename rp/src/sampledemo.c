/**
 * File: sampledemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The samples' demo (see sampledemo.h).
 */

#include "include/sampledemo.h"

#include <string.h>

#include "include/cymbal.h"
#include "include/fb.h"
#include "include/input.h"
#include "include/kick.h"
#include "include/music.h"
#include "include/sample.h"
#include "include/snare.h"
#include "include/tom.h"

#define FIRE_P0 0x80U    // InputSet's bits (input.h): 0 is pressed
#define STALE_FRAMES 2U  // an older set is not the player's any more

// The pads, where the arrow keys are: a drum each.
#define PADS 4U
#define PAD_ROWS 10U
#define PAD_COLUMNS 8U
#define PAD_GAP 2U         // rows between the two lines of pads
#define PAD_LIT_FRAMES 6U  // after a hit
static const struct {
  const Clip* clip;
  uint8_t bit;  // in InputSet's swcha
  uint8_t line;
  uint8_t column;
} pads[PADS] = {{&cymbal, 0x10, 0, 16},
                {&snare, 0x40, 1, 6},
                {&kick, 0x20, 1, 16},
                {&tom, 0x80, 1, 26}};

// The wave: a level is so many rows.
#define LEVELS 16U
#define ROWS_PER_LEVEL 3U
#define WAVE_ROWS (LEVELS * ROWS_PER_LEVEL)
#define WAVE_GAP 5U
#define PICTURE_ROWS (WAVE_ROWS + WAVE_GAP + (2U * PAD_ROWS) + PAD_GAP)

typedef struct {
  uint8_t wave;
  uint8_t late;
  uint8_t pads;
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.wave = 0x7A, .late = 0x66, .pads = 0x2A},
    [TV_NTSC] = {.wave = 0xAA, .late = 0x46, .pads = 0x1A}};

static struct {
  uint8_t released;  // directions, as swcha has them
  bool skipped;      // the last frame, by an app that is late
  uint8_t lit[PADS];
} demo;

static void light(uint32_t row, uint32_t column, uint32_t rows,
                  uint32_t columns, uint8_t cell) {
  for (uint32_t i = 0; i < rows; i++) {
    memset(&fbPicture.cells[row + i][column], cell, columns);
  }
}

// Each column has the levels of some lines: from the lowest to the highest.
static void drawWave(uint32_t top, const uint8_t* levels, uint32_t lines) {
  for (uint32_t column = 0; column < FB_COLUMNS; column++) {
    const uint32_t end = (column + 1U) * lines / FB_COLUMNS;
    uint32_t lowest = LEVELS;
    uint32_t highest = 0;
    for (uint32_t i = column * lines / FB_COLUMNS; i < end; i++) {
      if (levels[i] < lowest) lowest = levels[i];
      if (levels[i] > highest) highest = levels[i];
    }
    light(top + ((LEVELS - 1U - highest) * ROWS_PER_LEVEL), column,
          (highest - lowest + 1U) * ROWS_PER_LEVEL, 1, 1);
  }
}

static void draw(tv_standard_t standard, const uint8_t* levels, bool late) {
  const Look* const look = &looks[standard];
  const uint32_t top = (fb_rows() - PICTURE_ROWS) / 2U;
  const uint32_t padTop = top + WAVE_ROWS + WAVE_GAP;
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  memset(fbPicture.colours, look->pads, sizeof(fbPicture.colours));
  memset(&fbPicture.colours[top], late ? look->late : look->wave, WAVE_ROWS);
  drawWave(top, levels, tvFigures[standard].lines);
  for (uint32_t i = 0; i < PADS; i++) {
    const uint32_t row = padTop + (pads[i].line * (PAD_ROWS + PAD_GAP));
    light(row, pads[i].column, PAD_ROWS, PAD_COLUMNS, 1);
    if (demo.lit[i] != 0U) {
      demo.lit[i]--;
    } else {
      light(row + 2U, pads[i].column + 1U, PAD_ROWS - 4U, PAD_COLUMNS - 2U, 0);
    }
  }
}

bool sampledemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard) {
  (void)image;
  fb_start(rom, standard);
  sample_start(rom, standard);
  sample_loop(&music);
  memset(&demo, 0, sizeof(demo));
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void sampledemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  InputSet set;
  const bool known = input_get(&set) && input_staleFrames() <= STALE_FRAMES;
  const bool late = known && (set.fire & FIRE_P0) == 0U;
  // The mistake: the work of a frame takes two. The 2600 does not wait.
  demo.skipped = late && !demo.skipped;
  if (demo.skipped) return;

  fb_copy();
  const uint8_t* const levels = sample_frame();
  for (uint32_t i = 0; i < PADS; i++) {
    const bool pressed = known && (set.swcha & pads[i].bit) == 0U;
    if (pressed && (demo.released & pads[i].bit) != 0U) {
      sample_play(pads[i].clip);
      demo.lit[i] = PAD_LIT_FRAMES;
    }
  }
  demo.released = known ? set.swcha : 0U;
  draw(standard, levels, late);
  fb_show();
}
