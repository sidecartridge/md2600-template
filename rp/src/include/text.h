/**
 * File: text.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Twelve lines of text on the TV, in 32 columns or in 12, for the
 * programs textrom.asm (eight banks, and the inputs) and textpagerom.asm with
 * STREAMED=1 (4 KB). The app fills a TextScreen and shows it:
 *
 *   text_start(romSram, text_rom);       // once, with bank 0 served
 *   TextScreen screen = {.columns = 32, .colours = {0x0E, 0x0E, ...}};
 *   screen.lines[0] = "Hello";
 *   text_show(&screen);                  // again only when it changes
 *
 * From then on core 1 keeps the text on the TV by itself: the main loop may
 * wait for a card or the radio. The page: docs/text.md.
 *
 * After rp2350-booster-bootloader's pageset.c, include/pageset.h and
 * host_atari2600.c, in booster/src/hosts/atari2600 at commit a0dd028: two sets
 * of pages, one on the TV and one to write, and the two words by which the
 * cores agree on them. The pages are vcs-rom-emulator's generator's (txtgen.h).
 */

#ifndef TEXT_H
#define TEXT_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"

#define TEXT_LINES 12
#define TEXT_COLOURS 6  // a colour for every two lines

typedef struct {
  const char* lines[TEXT_LINES];  // ASCII, cut at the width; NULL is empty
  uint8_t colours[TEXT_COLOURS];  // of lines 0 and 1, of 2 and 3...
  uint8_t background;             // 0 is black, as the border always is
  int columns;                    // 32, or 12 with no flicker
} TextScreen;

// Read over SWD.
typedef struct {
  uint32_t shown;       // screens shown
  uint32_t refused;     // screens it could not write
  uint32_t buildUs;     // the last one's writing, in microseconds
  uint32_t buildMaxUs;  // the longest
  uint32_t copies;      // frames core 1 has put on the TV
} TextStats;
extern volatile TextStats vcsromText;

// With bank 0 of `image` (textrom.asm's) already served from `rom`: copy the
// other banks and start the switching, before the 6507's first hotspot. It
// takes core 1 and the page work. False when the switching did not start.
bool text_start(RomemulEntry* rom, const uint8_t* image);

// The same for textpagerom.asm with STREAMED=1, already served from `rom`: the
// text goes through its two regions (stream.h) in place of the banks. It takes
// core 1 and three of pio2's state machines.
bool text_startStreamed(RomemulEntry* rom);

// Put `screen` on the TV, from the next frame on. Core 0's, and longer than a
// turn of the main loop should be (docs/text.md): once a frame at most, as with
// the streamed text a second call waits for the frame to end. `screen` and its
// lines are not used after it returns. False, and the TV keeps what it had,
// when `columns` is neither 32 nor 12.
bool text_show(const TextScreen* screen);

#endif  // TEXT_H
