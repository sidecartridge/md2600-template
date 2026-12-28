/**
 * File: inputtest.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The input test: what a program receives of the console, by name
 * and as its bytes, the frames missed, and fire's presses, counted in every
 * frame and by looking ten times a second. The page: docs/input-windows.md.
 */

#ifndef INPUTTEST_H
#define INPUTTEST_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start and poll (demos.h).
bool inputtest_start(RomemulEntry* rom, const uint8_t* image,
                     tv_standard_t standard);
void inputtest_poll(void);

#endif  // INPUTTEST_H
