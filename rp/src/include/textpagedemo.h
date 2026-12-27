/**
 * File: textpagedemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The one-page text's demo: five lines written again in every
 * frame, four seconds of 32 columns, then four of 12, with textpagerom.asm.
 * The page: docs/text.md.
 */

#ifndef TEXTPAGEDEMO_H
#define TEXTPAGEDEMO_H

#include "romemul.h"
#include "tvsetting.h"

// demos.h's: when a frame has begun.
void textpagedemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // TEXTPAGEDEMO_H
