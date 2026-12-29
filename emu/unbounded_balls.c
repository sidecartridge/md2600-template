/**
 * File: unbounded_balls.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: timed_balls.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the time left is always the whole frame's.
 */

#include "../rp/src/include/budget.h"
static uint32_t wholeFrame(void) { return vcsromBudget.limitUs; }
#define budget_leftUs wholeFrame
#include "timed_balls.c"
