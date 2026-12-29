/**
 * File: digitsdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The digits' demo: fire is ten points while a clock goes down
 * from a minute, and RESET starts again. The score is in tall digits and the
 * clock in low ones. The page: docs/digits.md.
 */

#ifndef DIGITSDEMO_H
#define DIGITSDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start and frame (demos.h).
bool digitsdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard);
void digitsdemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // DIGITSDEMO_H
