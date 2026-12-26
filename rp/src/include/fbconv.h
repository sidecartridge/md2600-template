/**
 * File: fbconv.h
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A 40-pixel framebuffer row to the TIA's six playfield bytes.
 * Plain C, no SDK: tools/dev/fbconv_test.py compiles it on the host and
 * checks it against target/atari2600/fbtool.py.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/fbconv.h at commit fb74bc6, unchanged.
 */

#ifndef FBCONV_H
#define FBCONV_H

#include <stdint.h>

#define FBCONV_WIDTH 40
#define FBCONV_PF_BYTES 6

// pixels: 40, 0 off, anything else on. playfield: PF0, PF1, PF2 for the left
// half, then the right half. The TIA draws PF0 bits 4-7 (bit 4 first), PF1
// bits 7-0 (bit 7 first), PF2 bits 0-7 (bit 0 first).
void fbconv_rowToPf(const uint8_t* pixels, uint8_t* playfield);

#endif  // FBCONV_H
