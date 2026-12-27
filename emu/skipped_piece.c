/**
 * File: skipped_piece.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: text.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the board never writes the streamed text's piece 3, so
 * the 6507 finds piece 1 still there, and shows lines 3 and 4 again.
 */

#include "include/stream.h"

#define SKIPPED 3U

static StreamWrite whole;

static bool writeNotAll(uint32_t piece) {
  return piece == SKIPPED || whole(piece);
}
#define stream_start(regionB, pieces, write) \
  (whole = (write), stream_start(regionB, pieces, writeNotAll))
#include "../rp/src/text.c"
