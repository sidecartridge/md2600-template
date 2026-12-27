/**
 * File: late_bitmap.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: bitmap.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a piece takes 1.7 ms, less than the streamed text's
 * 2.0 and more than the 24 lines that a piece of the bitmap runs for.
 */

#include "include/stream.h"
#include "pico/stdlib.h"

#define LATE_US 1700U

static StreamWrite inTime;

static bool writeLate(uint32_t piece) {
  if (piece >= 2U) busy_wait_us_32(LATE_US);
  return inTime(piece);
}
#define stream_start(regionB, pieces, write) \
  (inTime = (write), stream_start(regionB, pieces, writeLate))
#include "../rp/src/bitmap.c"
