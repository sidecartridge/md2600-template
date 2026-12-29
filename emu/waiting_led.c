/**
 * File: waiting_led.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: leds.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a flash waits for its end, and the main loop with it.
 */

#include "../rp/src/include/leds.h"

static void __attribute__((unused)) pulse(uint32_t led);
#define leds_activityPulse pulse
#include "../rp/src/leds.c"
#undef leds_activityPulse

void leds_activityPulse(uint32_t led) {
  leds_set(led, true);
  sleep_us(LEDS_ACTIVITY_ON_US);
  leds_set(led, false);
}
