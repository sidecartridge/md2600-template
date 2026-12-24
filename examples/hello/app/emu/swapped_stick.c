/**
 * File: swapped_stick.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: game.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the stick is the wrong way round, up for down and left
 * for right.
 */

#include "include/input.h"

static bool swapped(InputSet* set) {
  if (!input_get(set)) return false;
  const uint8_t stick = set->swcha;  // right, left, down and up: bits 7 to 4
  set->swcha = (uint8_t)((stick & 0x0FU) | ((stick & 0xA0U) >> 1U) |
                         ((stick & 0x50U) << 1U));
  return true;
}
#define input_get(set) swapped(set)
#include "../rp/src/game.c"
