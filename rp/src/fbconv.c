/**
 * File: fbconv.c
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A 40-pixel row to the TIA's playfield bytes (see fbconv.h),
 * the same conversion as target/atari2600/fbtool.py's row_to_pf.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/fbconv.c at commit fb74bc6, unchanged.
 */

#include "include/fbconv.h"

#define HALF_WIDTH 20
#define PF0_PIXELS 4
#define PF0_FIRST_BIT 4
#define PF1_PIXELS 8
#define PF1_FIRST_BIT 7
#define PF2_PIXELS 8

static void halfToPf(const uint8_t* pixels, uint8_t* playfield) {
  uint8_t pf0 = 0;
  uint8_t pf1 = 0;
  uint8_t pf2 = 0;
  for (int i = 0; i < PF0_PIXELS; i++) {
    if (pixels[i]) pf0 |= (uint8_t)(1U << (PF0_FIRST_BIT + i));
  }
  for (int i = 0; i < PF1_PIXELS; i++) {
    if (pixels[PF0_PIXELS + i]) pf1 |= (uint8_t)(1U << (PF1_FIRST_BIT - i));
  }
  for (int i = 0; i < PF2_PIXELS; i++) {
    if (pixels[PF0_PIXELS + PF1_PIXELS + i]) pf2 |= (uint8_t)(1U << i);
  }
  playfield[0] = pf0;
  playfield[1] = pf1;
  playfield[2] = pf2;
}

void fbconv_rowToPf(const uint8_t* pixels, uint8_t* playfield) {
  halfToPf(pixels, playfield);
  halfToPf(pixels + HALF_WIDTH, playfield + (FBCONV_PF_BYTES / 2));
}
