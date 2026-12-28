/**
 * File: sampledemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The samples' demo: a drum pad over music. Each direction of the
 * stick is a drum, and the picture is the wave that sounds. With fire held the
 * app has a frame ready only every other time, and the 2600 plays each of them
 * twice: it buzzes. The page: docs/samples.md.
 */

#ifndef SAMPLEDEMO_H
#define SAMPLEDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start and frame (demos.h).
bool sampledemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard);
void sampledemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // SAMPLEDEMO_H
