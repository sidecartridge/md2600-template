/**
 * File: textstreamdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The streamed text's demo: a text longer than the screen, which
 * goes up a line twice a second, with textpagerom.asm's streamed form. The
 * page: docs/text.md.
 */

#ifndef TEXTSTREAMDEMO_H
#define TEXTSTREAMDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// demos.h's: the demo's start, and what it does when a frame has begun.
bool textstreamdemo_start(RomemulEntry* rom, const uint8_t* image,
                          tv_standard_t standard);
void textstreamdemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // TEXTSTREAMDEMO_H
