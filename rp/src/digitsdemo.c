/**
 * File: digitsdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The digits' demo (see digitsdemo.h).
 */

#include "include/digitsdemo.h"

#include <string.h>

#include "include/digits.h"
#include "include/fb.h"
#include "include/input.h"

// InputSet's bits (input.h): 0 is pressed.
#define P0_FIRE 0x80U
#define RESET 0x01U
#define STALE_FRAMES 2U  // an older set is not the player's any more

#define POINTS 10U
#define SECONDS 60U
#define SECONDS_PER_MINUTE 60U

// Two numbers and two dots between them make a clock.
#define CLOCK_ROW 60U
#define CLOCK_COLUMN 13U
#define DOTS_COLUMN (CLOCK_COLUMN + DIGITS_COLUMNS(1U) + 1U)
static const Digits score = {
    .row = 30, .column = 12, .count = 4, .dotRows = DIGITS_TALL};
static const Digits minutes = {.row = CLOCK_ROW,
                               .column = CLOCK_COLUMN,
                               .count = 1,
                               .dotRows = DIGITS_LOW};
static const Digits seconds = {.row = CLOCK_ROW,
                               .column = DOTS_COLUMN + 2U,
                               .count = 2,
                               .dotRows = DIGITS_LOW};

typedef struct {
  uint8_t score;
  uint8_t clock;
  uint8_t over;  // the clock's, at its end
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.score = 0x2E, .clock = 0x9A, .over = 0x66},
    [TV_NTSC] = {.score = 0x1E, .clock = 0xAA, .over = 0x46}};

static struct {
  uint32_t score;
  uint32_t frames;  // since the clock started
  bool fire;        // it was down in the last frame
} demo;

static uint32_t secondsLeft(tv_standard_t standard) {
  const uint32_t gone = demo.frames / tvFigures[standard].framesPerSec;
  return gone < SECONDS ? SECONDS - gone : 0U;
}

static void play(tv_standard_t standard) {
  demo.frames++;
  InputSet set;
  if (!input_get(&set) || input_staleFrames() > STALE_FRAMES) return;
  const bool fire = (set.fire & P0_FIRE) == 0U;
  if ((set.swchb & RESET) == 0U) {
    demo.score = demo.frames = 0;
  } else if (fire && !demo.fire && secondsLeft(standard) != 0U) {
    demo.score += POINTS;
  }
  demo.fire = fire;
}

static void draw(tv_standard_t standard) {
  const Look* const look = &looks[standard];
  const uint32_t left = secondsLeft(standard);
  const uint8_t clock = left != 0U ? look->clock : look->over;
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  digits_draw(&score, demo.score, look->score);
  digits_draw(&minutes, left / SECONDS_PER_MINUTE, clock);
  digits_draw(&seconds, left % SECONDS_PER_MINUTE, clock);
  for (uint32_t i = 0; i < DIGITS_LOW; i++) {  // the second dot, and the fourth
    fbPicture.cells[CLOCK_ROW + DIGITS_LOW + i][DOTS_COLUMN] = 1;
    fbPicture.cells[CLOCK_ROW + (3U * DIGITS_LOW) + i][DOTS_COLUMN] = 1;
  }
}

bool digitsdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard) {
  (void)image;
  fb_start(rom, standard);
  memset(&demo, 0, sizeof(demo));
  demo.fire = true;  // held since the menu, it is not a press
  draw(standard);
  fb_show();
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void digitsdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  fb_copy();  // first: the picture drawn in the last frame
  play(standard);
  draw(standard);
  fb_show();
}
