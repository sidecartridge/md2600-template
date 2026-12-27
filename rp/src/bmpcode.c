/**
 * File: bmpcode.c
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The bitmap drawn by generated code (see bmpcode.h and
 * target/atari2600/bmpcode.py, which is the same generator in Python).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/bmpcode.c at commit da539e3, unchanged.
 */

#include "include/bmpcode.h"

#include <string.h>

#define BITS 8
#define BYTE_MASK 0xFFU
#define SLEEP_A_FIRST 14   // kernel A straight after a WSYNC
#define SLEEP_A 13         // after the previous row's kernel
#define SLEEP_A_JUMPED 10  // after the previous segment's 3-cycle jmp
#define STA_ZP 0x85
#define JMP_ABS 0x4C
#define WSYNC 0x02

static const uint8_t staWsync[] = {STA_ZP, WSYNC};
static const uint8_t zeroSprites[] = {0xA2, 0x00, 0x86,
                                      0x1B, 0x86, 0x1C};  // ldx #0, stx GRP0/1

typedef struct {
  uint8_t* out;
  size_t capacity;
  size_t used;
  bool overflow;
} Writer;

static void put(Writer* writer, const uint8_t* bytes, size_t count) {
  if (writer->overflow || writer->used + count > writer->capacity) {
    writer->overflow = true;
    return;
  }
  memcpy(writer->out + writer->used, bytes, count);
  writer->used += count;
}

// The 8 pixels from `column` (0 past the right edge), the leftmost in bit 7.
static uint8_t pixelsAt(const uint8_t* row, int column) {
  const int byte = column / BITS;
  unsigned word = (unsigned)row[byte] << BITS;
  if (byte + 1 < BMPCODE_ROW_BYTES) word |= row[byte + 1];
  return (uint8_t)(((word << (unsigned)(column % BITS)) >> BITS) & BYTE_MASK);
}

void bmpcode_immediates(const uint8_t* row, bool useB,
                        uint8_t out[TXTGEN_IMMEDIATES]) {
  for (int i = 0; i < TXTGEN_IMMEDIATES; i++) {
    out[i] = pixelsAt(row, txtgen_column32(useB, i));
  }
}

static bool valid(const BmpcodeFrame* frame) {
  return frame->rows > 0 && frame->segmentRows > 0 &&
         (frame->segmentRows % 2) == 0 && frame->parity <= 1;
}

int bmpcode_segments(const BmpcodeFrame* frame) {
  if (!valid(frame)) return 0;
  return 1 + ((frame->rows - 1 - (int)frame->parity) / frame->segmentRows);
}

int bmpcode_segmentStart(const BmpcodeFrame* frame, int segment) {
  if (segment <= 0) return 0;
  const int start = (segment * frame->segmentRows) + (int)frame->parity;
  return start < frame->rows ? start : frame->rows;
}

size_t bmpcode_segment(uint8_t* out, size_t capacity, const BmpcodeFrame* frame,
                       int segment, uint16_t next, bool finish) {
  const int count = bmpcode_segments(frame);
  if (count == 0 || segment < 0 || segment >= count) return 0;
  Writer writer = {out, capacity, 0, false};
  if (segment == 0) put(&writer, staWsync, sizeof(staWsync));
  const int start = bmpcode_segmentStart(frame, segment);
  const int end = bmpcode_segmentStart(frame, segment + 1);
  for (int row = start; row < end && !writer.overflow; row++) {
    const bool useB = ((frame->parity + (unsigned)row) & 1U) != 0;
    int sleepA = SLEEP_A;
    if (row == 0) {
      sleepA = SLEEP_A_FIRST;
    } else if (row == start) {
      sleepA = SLEEP_A_JUMPED;
    }
    uint8_t immediates[TXTGEN_IMMEDIATES];
    bmpcode_immediates(frame->pixels + ((size_t)row * BMPCODE_ROW_BYTES), useB,
                       immediates);
    const size_t bytes = txtgen_line32(
        writer.out + writer.used, writer.capacity - writer.used, useB, sleepA,
        frame->colours + ((size_t)row * TXTGEN_LINE_COLOURS), immediates);
    if (bytes == 0) writer.overflow = true;
    writer.used += bytes;
  }
  if (finish || segment == count - 1) {
    put(&writer, zeroSprites, sizeof(zeroSprites));
    put(&writer, staWsync, sizeof(staWsync));
    for (int row = end; row < frame->rows; row++) {
      put(&writer, staWsync, sizeof(staWsync));
    }
  }
  const uint8_t jump[] = {JMP_ABS, (uint8_t)(next & BYTE_MASK),
                          (uint8_t)(next >> BITS)};
  put(&writer, jump, sizeof(jump));
  return writer.overflow ? 0 : writer.used;
}
