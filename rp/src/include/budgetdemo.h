/**
 * File: budgetdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The time budget's demo (docs/rp2350.md), on the framebuffer's
 * ROM: balls that the joystick adds, each more work for core 0, and the time
 * that the frame's work takes against the time that it has.
 */

#ifndef BUDGETDEMO_H
#define BUDGETDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// Its entry in demos.c's table (demos.h).
bool budgetdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard);
void budgetdemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // BUDGETDEMO_H
