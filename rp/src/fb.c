/**
 * File: fb.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The playfield framebuffer (see fb.h). The kernel reads seven
 * arrays in the ROM, a byte a row: the colour, then PF0, PF1 and PF2 of the
 * left half and of the right one. fb_show() makes them aside; fb_copy() puts
 * them in, in a few microseconds.
 *
 * After vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/fb.c at commit 644535f, where the drawing is a test's, in the same
 * file.
 */

#include "include/fb.h"

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "include/fb_layout.h"
#include "include/fb_ntsc_layout.h"
#include "include/fbconv.h"
#include "include/markpage.h"
#include "pico/stdlib.h"

static_assert(FB_COLUMNS == FBCONV_WIDTH && FB_MAX_ROWS == FB_ROWS &&
                  FB_NTSC_ROWS <= FB_ROWS && FB_ARRAYS == 1 + FBCONV_PF_BYTES,
              "fb.h and the ROM's layout must agree");

static_assert(sizeof(RomemulEntry) == 1, "fb_copy() copies bytes");

static const uint32_t offsets[FB_ARRAYS] = {
    FB_COLPF_OFFSET, FB_PF0L_OFFSET, FB_PF1L_OFFSET, FB_PF2L_OFFSET,
    FB_PF0R_OFFSET,  FB_PF1R_OFFSET, FB_PF2R_OFFSET};
static const uint32_t standardRows[TV_STANDARDS] = {[TV_PAL] = FB_ROWS,
                                                    [TV_NTSC] = FB_NTSC_ROWS};

volatile FbState vcsromFb;
// Not cleared before the app serves: fb_start() does it.
FbPicture __uninitialized_ram(fbPicture);
static uint8_t __uninitialized_ram(staged)[FB_ARRAYS][FB_ROWS];
static FbSound stagedSound;

static RomemulEntry* served;
static uint32_t rows;
static bool ready;  // `staged` has a picture not put in yet

void fb_start(RomemulEntry* rom, tv_standard_t standard) {
  served = rom;
  rows = standardRows[standard];
  ready = false;
  memset(&fbPicture, 0, sizeof(fbPicture));
}

uint32_t fb_rows(void) { return rows; }

void fb_show(void) {
  const uint32_t start = time_us_32();
  for (uint32_t row = 0; row < rows; row++) {
    uint8_t playfield[FBCONV_PF_BYTES];
    fbconv_rowToPf(fbPicture.cells[row], playfield);
    staged[0][row] = fbPicture.colours[row];
    for (uint32_t i = 0; i < FBCONV_PF_BYTES; i++) {
      staged[1 + i][row] = playfield[i];
    }
  }
  stagedSound = fbPicture.sound;
  ready = true;
  vcsromFb.shown++;
  const uint32_t took = time_us_32() - start;
  if (took > vcsromFb.showMaxUs) vcsromFb.showMaxUs = took;
}

void fb_copy(void) {
  if (!ready) return;
  const uint32_t start = time_us_32();
  for (uint32_t i = 0; i < FB_ARRAYS; i++) {
    memcpy(served + offsets[i], staged[i], rows);
  }
  served[MARKPAGE_SOUND_AUDC] = stagedSound.audc;
  served[MARKPAGE_SOUND_AUDF] = stagedSound.audf;
  served[MARKPAGE_SOUND_AUDV] = stagedSound.audv;
  ready = false;
  vcsromFb.copied++;
  const uint32_t took = time_us_32() - start;
  if (took > vcsromFb.copyMaxUs) vcsromFb.copyMaxUs = took;
}
