/**
 * File: bmpcode.h
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A 128-pixel-wide bitmap drawn by generated 6507 code, with no
 * bus stuffing: each row is one scanline of the 32-column text kernel A or
 * B (txtgen_line32), its pixels in the kernel's immediates. A and B each
 * draw half the columns, alternating down the rows and between frames, so
 * every row shows whole every two frames (25 Hz flicker on PAL). Columns
 * 88, 104 and 120 are drawn by neither kernel (their late copies land on
 * 3-pixel steps); 96 and 112 by both. Each row has two colours, set in the
 * horizontal blank before it: COLUP1 for columns 32-79 (player 1 in both
 * kernels), COLUP0 for the rest. A frame's code (about 59 bytes a row)
 * is more than the 4 KB window holds: it is cut into segments, streamed
 * into the two regions of the streaming ROM (src/txtstream.asm with
 * BITMAP=1) ahead of the 6507. Plain C, no SDK: tools/dev/bmpcode_test.py
 * compiles it on the host and checks it against target/atari2600/bmpcode.py.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/bmpcode.h at commit da539e3, unchanged. Its txtstream.asm is
 * textpagerom.asm here.
 */

#ifndef BMPCODE_H
#define BMPCODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "txtgen.h"

#define BMPCODE_WIDTH 128
#define BMPCODE_ROW_BYTES (BMPCODE_WIDTH / 8)
#define BMPCODE_X 16  // the bitmap's first pixel on the screen

typedef struct {
  const uint8_t* pixels;  // rows x BMPCODE_ROW_BYTES, 1 lit; bit 7 of a
                          // row's byte 0 its leftmost pixel
  int rows;
  unsigned parity;  // the frame variant: row r is kernel B when parity + r
                    // is odd
  const uint8_t* colours;  // rows x TXTGEN_LINE_COLOURS: each row's COLUP0
                           // and COLUP1 (the columns player 0 draws and
                           // those player 1 draws)
  int segmentRows;         // rows a segment, even (the first and last segments
                           // differ by the parity)
} BmpcodeFrame;

// The immediates for one row in kernel A or B (txtgen_line32's order).
void bmpcode_immediates(const uint8_t* row, bool useB,
                        uint8_t out[TXTGEN_IMMEDIATES]);

// The frame's segments. Each after the first starts on a kernel A row: the
// previous one's `jmp` takes the 3 cycles of that row's `nop $00`, so the
// timing does not move.
int bmpcode_segments(const BmpcodeFrame* frame);

// Segment `segment`'s first row (bmpcode_segments: one past the last row).
int bmpcode_segmentStart(const BmpcodeFrame* frame, int segment);

// Writes segment `segment` into `out` and returns its size, or 0 when it
// does not fit or the frame is not valid. The first starts with a WSYNC
// (one scanline). The segment ends with `jmp next`: the other region's start,
// or after the last (or with `finish`, the emulator's image, which cannot
// stream) a scanline clearing the players, empty scanlines for the rows
// left, and the ROM's TextDone.
size_t bmpcode_segment(uint8_t* out, size_t capacity, const BmpcodeFrame* frame,
                       int segment, uint16_t next, bool finish);

#endif  // BMPCODE_H
