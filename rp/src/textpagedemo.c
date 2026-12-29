/**
 * File: textpagedemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The one-page text's demo (see textpagedemo.h).
 */

#include "include/textpagedemo.h"

#include <stdio.h>

#include "include/frame.h"
#include "include/textpage.h"

#define WIDE 32
#define NARROW 12
#define WIDTH_SECONDS 4U  // each width stays this long
#define WHITE 0x0E

static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

void textpagedemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  const uint32_t frames = vcsromFrameMarks;
  const uint32_t seconds = frames / tvFigures[standard].framesPerSec;
  const bool wide = (seconds / WIDTH_SECONDS) % 2U == 0U;
  char count[WIDE + 1];
  char second[NARROW + 1];
  char took[WIDE + 1];
  (void)snprintf(count, sizeof(count),
                 wide ? "Frame %lu, second %lu" : "Frame %lu",
                 (unsigned long)frames, (unsigned long)seconds);
  (void)snprintf(second, sizeof(second), "Second %lu", (unsigned long)seconds);
  // The writing of the page before this one.
  (void)snprintf(took, sizeof(took),
                 wide ? "Written every frame, in %lu us" : "In %lu us",
                 (unsigned long)vcsromTextPage.writeUs);
  const TextPage wideText = {
      .lines = {"FIVE LINES OF 32 COLUMNS", "on one page of a 4 KB cartridge",
                count, took, "The board's SELECT: one level up"},
      .colour = WHITE,
      .background = backgrounds[standard],
      .columns = WIDE};
  const TextPage narrowText = {
      .lines = {"12 COLUMNS", count, second, took, "SELECT: up"},
      .colour = WHITE,
      .background = backgrounds[standard],
      .columns = NARROW};
  (void)textpage_write(rom, wide ? &wideText : &narrowText);
}
