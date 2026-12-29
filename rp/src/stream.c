/**
 * File: stream.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The streaming of a frame's code (see stream.h).
 */

#include "include/stream.h"

#include "hardware/pio.h"
#include "include/markpage.h"
#include "include/romemul.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#define REGIONS 2U

volatile StreamStats vcsromStream;

static uint32_t piecesInFrame;
static StreamWrite writePiece;
// The watchers: each region's first addresses, and the frame mark.
static int regionSm[REGIONS];
static int markSm;

// Whether the 6507 was at a watcher's address since the last call.
static __force_inline bool seen(int machine) {
  if (pio_sm_is_rx_fifo_empty(ROMEMUL_HOTSPOT_PIO, (uint)machine)) return false;
  (void)pio_sm_get(ROMEMUL_HOTSPOT_PIO, (uint)machine);
  return true;
}

// Core 1's, for ever.
static void __no_inline_not_in_flash_func(streamLoop)(void) {
  uint32_t next = piecesInFrame;  // the piece to write; none before a mark
  while (true) {
    if (seen(markSm)) {
      // The 6507 is in the program's own code, until the end of VBLANK.
      const uint32_t start = time_us_32();
      if (next < piecesInFrame) vcsromStream.incomplete++;
      next = piecesInFrame;
      if (writePiece(0)) {
        (void)writePiece(1);
        next = 2;
        vcsromStream.pieces += 2U;
        vcsromStream.frames++;
      }
      const uint32_t took = time_us_32() - start;
      if (took > vcsromStream.beginMaxUs) vcsromStream.beginMaxUs = took;
    }
    for (uint32_t region = 0; region < REGIONS; region++) {
      if (!seen(regionSm[region])) continue;
      vcsromStream.entries++;
      // It left the other region: the next piece goes there, if it is its own.
      if (next >= piecesInFrame || next % REGIONS == region) continue;
      const uint32_t start = time_us_32();
      (void)writePiece(next);
      next++;
      vcsromStream.pieces++;
      const uint32_t took = time_us_32() - start;
      vcsromStream.writeUs = took;
      if (took > vcsromStream.writeMaxUs) vcsromStream.writeMaxUs = took;
    }
  }
}

bool stream_start(uint32_t regionB, uint32_t pieces, StreamWrite write) {
  piecesInFrame = pieces;
  writePiece = write;
  regionSm[0] = romemul_hotspotStart(0);
  regionSm[1] = romemul_hotspotStart(regionB);
  markSm = romemul_hotspotStart(MARKPAGE_FRAME_1);
  if (regionSm[0] < 0 || regionSm[1] < 0 || markSm < 0) return false;
  multicore_launch_core1(streamLoop);
  return true;
}
