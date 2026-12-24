/**
 * File: late_copy.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: fbdemo.c with one fault, for the build that must fail
 * tests/emu/app_test.py: every picture is put in at half the frame, as with
 * fire held, and the screen shows a piece of each of two.
 */

#include "include/input.h"

static bool fireHeld(InputSet* set) {
  set->fire = 0;
  return true;
}
#define input_get(set) fireHeld(set)
#define input_staleFrames() 0U
#include "../rp/src/fbdemo.c"
