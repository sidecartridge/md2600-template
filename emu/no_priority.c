/**
 * File: no_priority.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: effect.c with one fault, for the build that must fail
 * tests/emu/app_test.py: every effect matters the same, so the tick cuts the
 * others.
 */

#define effect_play effect_playRight
#include "../rp/src/effect.c"
#undef effect_play

bool effect_play(const Effect* effect) {
  static Effect equal;
  equal = *effect;
  equal.priority = 0;
  return effect_playRight(&equal);
}
