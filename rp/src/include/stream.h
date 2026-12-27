/**
 * File: stream.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A frame whose code is more than the 4 KB window holds. It is cut
 * in pieces, which the 6507 runs from two regions of the window in turn, A at
 * $F000 and B above it: each piece ends with a jump to the other region, the
 * last one back to the program. While the 6507 runs one, core 1 writes the
 * next where the one before was:
 *
 *   the frame mark             pieces 0 and 1, in A and B
 *   the 6507 enters B, runs 1  piece 2, in A
 *   the 6507 enters A, runs 2  piece 3, in B ...
 *
 * So a program that is streamed only moves forward: a jump back finds other
 * code. In the ROM's own image there is a piece 0 and a piece 1 that ends the
 * picture and goes back to the program, not to A: the 6507 runs them until
 * there is something to stream. The page: docs/text.md.
 *
 * After vcs-rom-emulator's rp/src/txtstream.c at commit fb74bc6, where core 0's
 * main loop does it. Here core 1: a main loop that stops, as it does to hand
 * the console over, would leave the 6507 in the two regions for ever.
 */

#ifndef STREAM_H
#define STREAM_H

#include <stdbool.h>
#include <stdint.h>

// Read over SWD.
typedef struct {
  uint32_t frames;      // frames with something to stream
  uint32_t pieces;      // pieces written
  uint32_t entries;     // times the 6507 entered a region
  uint32_t incomplete;  // frames that ended with pieces not written
  uint32_t writeUs;     // the last piece written at an entry, microseconds
  uint32_t writeMaxUs;  // the longest
  uint32_t beginMaxUs;  // the longest of the first two, at the mark
} StreamStats;
extern volatile StreamStats vcsromStream;

// Write piece `piece` of the frame, from 0 on, in its region: A when it is
// even. On core 1, in SRAM with all that it calls and reads (the Makefile's
// SRAM_ONLY and SRAM_DATA). At piece 0, false: nothing to stream in this frame.
typedef bool (*StreamWrite)(uint32_t piece);

// Start, once, with the program served and `write` ready: `regionB` is that
// region's offset in the ROM, a multiple of 4, `pieces` those of a frame, 2 at
// least. It takes
// core 1 and three of pio2's state machines: no bank switching and no capture
// beside it. False when it could not have them.
bool stream_start(uint32_t regionB, uint32_t pieces, StreamWrite write);

#endif  // STREAM_H
