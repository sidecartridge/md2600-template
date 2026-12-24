/**
 * File: demos.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The table of the app's programs (see demos.h). The first is
 * what a power-on starts; SELECT goes from it to Booster, and to it from any
 * other.
 */

#include "include/demos.h"

#include <assert.h>

#include "include/fb_firmware.h"
#include "include/fb_ntsc_firmware.h"
#include "include/game.h"

static_assert(FB_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  FB_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE,
              "a ROM must be 4 KB");

const Demo demos[] = {
    {.name = "Your game",
     .rom = {[TV_PAL] = fb_rom, [TV_NTSC] = fb_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = game_start,
     .frame = game_frame},
};
const uint32_t demosCount = sizeof(demos) / sizeof(demos[0]);
