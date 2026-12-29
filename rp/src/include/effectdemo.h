/**
 * File: effectdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The sound effects' demo: a board of six, over a quiet tick that
 * never stops. Up and down choose one, fire plays it, and the picture is its
 * volume over time. With the stick to the right the tick matters as much as the
 * effects, and cuts them. The page: docs/sound.md.
 */

#ifndef EFFECTDEMO_H
#define EFFECTDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start and frame (demos.h).
bool effectdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard);
void effectdemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // EFFECTDEMO_H
