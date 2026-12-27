/**
 * File: textpage.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Five lines of text on the TV, in 32 columns or in 12, for the
 * plain 4 KB program textpagerom.asm. The app writes them again in each frame,
 * in its entry's `frame` (demos.h), before anything longer:
 *
 *   const TextPage page = {.lines = {"Hello"}, .colour = 0x0E, .columns = 32};
 *   textpage_write(rom, &page);
 *
 * It takes no bank switching and no core 1. It leaves the 2600 no place to
 * send the joystick from: for that, text.h. The page: docs/text.md.
 *
 * After vcs-rom-emulator's rp/src/txt.c and include/txt.h at commit fb74bc6.
 */

#ifndef TEXTPAGE_H
#define TEXTPAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"

#define TEXTPAGE_LINES 5

typedef struct {
  const char* lines[TEXTPAGE_LINES];  // ASCII, cut at the width; NULL is empty
  uint8_t colour;
  uint8_t background;  // 0 is black, as the border always is
  int columns;         // 32, or 12 with no flicker
} TextPage;

// Read over SWD.
typedef struct {
  uint32_t written;     // pages written
  uint32_t refused;     // pages of a width there is not
  uint32_t writeUs;     // the last one's writing, in microseconds
  uint32_t writeMaxUs;  // the longest
} TextPageStats;
extern volatile TextPageStats vcsromTextPage;

// Write `page` in `rom`, which serves textpagerom.asm's ROM. Only when
// frame_poll() has just said yes: the 6507 runs what this writes, and a page
// half written jams it. Once in every frame: 32 columns take two frames, and
// each call writes the other half of the letters. False, and the TV keeps what
// it had, when `columns` is neither 32 nor 12.
bool textpage_write(RomemulEntry* rom, const TextPage* page);

#endif  // TEXTPAGE_H
