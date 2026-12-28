/**
 * File: effect_in_frames.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: effect.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a tick is a frame, and on NTSC the effects are a sixth
 * shorter.
 */

#include "include/effect.h"

#undef EFFECT_TICKS_PER_S
#define EFFECT_TICKS_PER_S (tvFigures[standard].framesPerSec)
#include "../rp/src/effect.c"
