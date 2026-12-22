/**
 * File: always_pal.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: tvsetting.c with one fault, for the build that must fail
 * tests/emu/app_test.py: whatever Booster's setting says, PAL is served.
 */

#define tvsetting_standard tvsetting_standard_right
#include "../rp/src/tvsetting.c"
#undef tvsetting_standard

tv_standard_t tvsetting_standard(poweron_tv_t measured) {
  (void)measured;
  return TV_PAL;
}
