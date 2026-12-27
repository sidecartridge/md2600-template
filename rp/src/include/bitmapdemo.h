/**
 * File: bitmapdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The bitmap's demo: a picture that is steady, and a drawing at
 * twice the rows, a few seconds each, with textpagerom.asm's BITMAP=1. The
 * page: docs/bitmap.md.
 */

#ifndef BITMAPDEMO_H
#define BITMAPDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// demos.h's: the demo's start, and what it does when a frame has begun.
bool bitmapdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard);
void bitmapdemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // BITMAPDEMO_H
