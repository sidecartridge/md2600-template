/**
 * File: playing_samples.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: sample.c with one fault, for the build that must fail
 * tests/emu/app_test.py: VBLANK's samples have one place, so they are written
 * over the ones that are playing.
 */

#include "include/sample_layout.h"
#include "include/sample_ntsc_layout.h"

#undef SAMPLE_SET
#undef SAMPLE_NTSC_SET
#define SAMPLE_SET 0
#define SAMPLE_NTSC_SET 0
#include "../rp/src/sample.c"
