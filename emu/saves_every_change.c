/**
 * File: saves_every_change.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: appsettings.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a change is written at once, not when the player says
 * so.
 */

#include "../rp/src/include/appsettings.h"

static bool putInt(const char* key, int value);
#define appsettings_putInt static putInt
#include "../rp/src/appsettings.c"
#undef appsettings_putInt

bool appsettings_putInt(const char* key, int value) {
  return putInt(key, value) && appsettings_save();
}
