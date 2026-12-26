// units: rp/src/fb.c rp/src/fbconv.c rp/src/tvsetting.c
// The framebuffer: what fb_show() and fb_copy() write in the ROM and when, for
// PAL and NTSC.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "include/fb.h"
#include "include/fb_firmware.h"
#include "include/fb_layout.h"
#include "include/fb_ntsc_firmware.h"
#include "include/markpage.h"
#include "test.h"

#define EMPTY 0xEEU
static RomemulEntry rom[ROMEMUL_ROM_SIZE];

uint32_t time_us_32(void) { return 0; }

// The bytes of the ROM that are not `EMPTY`.
static uint32_t written(void) {
  uint32_t count = 0;
  for (uint32_t i = 0; i < ROMEMUL_ROM_SIZE; i++) count += rom[i] != EMPTY;
  return count;
}

static void pictures(tv_standard_t standard, uint32_t rows) {
  memset(rom, EMPTY, sizeof(rom));
  memset(&fbPicture, 0xFF, sizeof(fbPicture));  // as a power-on leaves it
  fb_start(rom, standard);
  CHECK_EQ(fb_rows(), rows);
  CHECK_EQ(fbPicture.cells[rows - 1][FB_COLUMNS - 1], 0);
  CHECK_EQ(fbPicture.sound.audv, 0);
  fb_copy();
  CHECK_EQ(written(), 0);  // nothing finished yet

  // A cell of each register, on the last row; any value but 0 is lit.
  const uint32_t last = rows - 1;
  static const uint8_t columns[] = {0, 4, 12, 20, 24, 32};
  for (uint32_t i = 0; i < 6; i++) fbPicture.cells[last][columns[i]] = 0x80;
  fbPicture.colours[last] = 0x5A;
  fbPicture.sound = (FbSound){.audc = 4, .audf = 6, .audv = 12};
  fb_show();
  CHECK_EQ(written(), 0);
  // Drawn after fb_show(): not of this picture.
  fbPicture.cells[last][1] = 1;
  fbPicture.sound.audv = 3;
  fb_copy();
  CHECK_EQ(written(), (FB_ARRAYS * rows) + 3U);  // and not a byte more
  CHECK_EQ(rom[MARKPAGE_SOUND_AUDC], 4);
  CHECK_EQ(rom[MARKPAGE_SOUND_AUDF], 6);
  CHECK_EQ(rom[MARKPAGE_SOUND_AUDV], 12);
  CHECK_EQ(rom[FB_COLPF_OFFSET + last], 0x5A);
  CHECK_EQ(rom[FB_PF0L_OFFSET + last], 0x10);
  CHECK_EQ(rom[FB_PF1L_OFFSET + last], 0x80);
  CHECK_EQ(rom[FB_PF2L_OFFSET + last], 0x01);
  CHECK_EQ(rom[FB_PF0R_OFFSET + last], 0x10);
  CHECK_EQ(rom[FB_PF1R_OFFSET + last], 0x80);
  CHECK_EQ(rom[FB_PF2R_OFFSET + last], 0x01);
  CHECK_EQ(rom[FB_COLPF_OFFSET], 0);

  // Copied once; and of two shown, the last.
  memset(rom, EMPTY, sizeof(rom));
  fb_copy();
  CHECK_EQ(written(), 0);
  fb_show();
  fbPicture.colours[last] = 0x24;
  fb_show();
  fb_copy();
  CHECK_EQ(rom[FB_COLPF_OFFSET + last], 0x24);
  CHECK_EQ(rom[FB_PF0L_OFFSET + last], 0x30);
}

int main(void) {
  // The 2600 plays these bytes before the first picture is in.
  for (uint32_t at = MARKPAGE_SOUND_AUDC; at <= MARKPAGE_SOUND_AUDV; at++) {
    CHECK_EQ(fb_rom[at], 0);
    CHECK_EQ(fb_ntsc_rom[at], 0);
  }
  pictures(TV_PAL, 113);
  pictures(TV_NTSC, 95);
  TEST_END();
}
