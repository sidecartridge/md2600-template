/**
 * File: tvsetting.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The console's TV standard and its figures (tvsetting.h).
 */

#include "include/tvsetting.h"

// The 6507's clock is the colour crystal's over 3: 3,546,894 Hz on PAL,
// 3,579,545 Hz on NTSC.
const TvFigures tvFigures[TV_STANDARDS] = {
    [TV_PAL] = {.name = "PAL", .lines = 312, .framesPerSec = 50,
                .cpuHz = 1182298},
    [TV_NTSC] = {.name = "NTSC", .lines = 262, .framesPerSec = 60,
                 .cpuHz = 1193182},
};

tv_standard_t tvsetting_standard(poweron_tv_t measured) {
  return measured == POWERON_TV_NTSC ? TV_NTSC : TV_PAL;
}
