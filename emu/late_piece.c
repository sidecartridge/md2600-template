/**
 * File: late_piece.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: text.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a piece of the streamed text is written 2.5 ms after
 * the 6507 left its region, when it is back there.
 */

#include "include/stream.h"
#include "pico/stdlib.h"

#define LATE_US 2500U

static StreamWrite inTime;

static bool writeLate(uint32_t piece) {
  if (piece >= 2U) busy_wait_us_32(LATE_US);
  return inTime(piece);
}
#define stream_start(regionB, pieces, write) \
  (inTime = (write), stream_start(regionB, pieces, writeLate))
#include "../rp/src/text.c"
