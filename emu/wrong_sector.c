/**
 * File: wrong_sector.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: appsettings.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a save goes one sector too far, in the neighbour's.
 */

#include "../rp/src/include/appsettings.h"
#define settings_save(context, off) \
  ((context)->flashSettingsOffset += 4096U, settings_save(context, off))
#include "../rp/src/appsettings.c"
