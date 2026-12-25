/**
 * File: pal_speed.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: snake.c with one fault, for the build that must fail
 * tests/emu/app_test.py: it counts PAL's frames a second on NTSC too, and there
 * the game runs a fifth faster.
 */

#include "include/tvsetting.h"

static const TvFigures palTwice[TV_STANDARDS] = {{.framesPerSec = 50},
                                                 {.framesPerSec = 50}};
#define tvFigures palTwice
#include "../rp/src/snake.c"
