/**
 * File: textstreamdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The streamed text's demo (see textstreamdemo.h).
 */

#include "include/textstreamdemo.h"

#include "include/frame.h"
#include "include/text.h"

#define COLUMNS 32
#define LINES_PER_SECOND 2U

// The text, which begins again after its last line.
static const char* const story[] = {"A PROGRAM LONGER THAN ITS WINDOW",
                                    "The 2600 sees 4 KB. These twelve",
                                    "lines are 8 KB of its code.",
                                    "",
                                    "So the board cuts them in pieces",
                                    "of two lines, and has two places",
                                    "for them. While the 2600 runs",
                                    "one piece, the board writes the",
                                    "next where the last one was.",
                                    "",
                                    "The colours are the places: one",
                                    "for the first, one for the other",
                                    "",
                                    "The rule: never jump back. What",
                                    "was there is gone, and there is",
                                    "new code in its place.",
                                    "",
                                    "The board's SELECT: one level up",
                                    "",
                                    ""};
#define STORY_LINES (sizeof(story) / sizeof(story[0]))

// Of the pieces that run in each region, and the background.
static const uint8_t colours[TV_STANDARDS][2] = {[TV_PAL] = {0x0E, 0x2C},
                                                 [TV_NTSC] = {0x0E, 0x1C}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static uint32_t shownStep;

static void show(uint32_t step, tv_standard_t standard) {
  TextScreen screen = {.background = backgrounds[standard], .columns = COLUMNS};
  for (uint32_t i = 0; i < TEXT_LINES; i++) {
    screen.lines[i] = story[(step + i) % STORY_LINES];
  }
  for (uint32_t i = 0; i < TEXT_COLOURS; i++) {
    screen.colours[i] = colours[standard][i % 2U];
  }
  (void)text_show(&screen);
  shownStep = step;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
bool textstreamdemo_start(RomemulEntry* rom, const uint8_t* image,
                          tv_standard_t standard) {
  (void)image;
  if (!text_startStreamed(rom)) return false;
  show(0, standard);
  return true;
}

// NOLINTNEXTLINE(readability-non-const-parameter)
void textstreamdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  const uint32_t step =
      vcsromFrameMarks * LINES_PER_SECOND / tvFigures[standard].framesPerSec;
  if (step != shownStep) show(step, standard);
}
