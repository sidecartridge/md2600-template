/**
 * File: startup.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's start on the EMUL LED (see startup.h).
 */

#include "include/startup.h"

#include "pico/stdlib.h"

enum {
  BLINK_ON_MS = 200,   // a blink: on, then off as long
  BLINK_OFF_MS = 200,
  CODE_PAUSE_MS = 1500,  // between two runs of the code
};

volatile uint32_t vcsromStartupError = 0;

static void emulLedInit(void) {
  gpio_init(EMUL_LED_GPIO);
  gpio_set_dir(EMUL_LED_GPIO, GPIO_OUT);
}

void startup_ok(void) {
  emulLedInit();
  gpio_put(EMUL_LED_GPIO, 1);
}

void startup_fail(startup_error_t code) {
  vcsromStartupError = (uint32_t)code;
  emulLedInit();
  while (true) {
    for (uint32_t i = 0; i < (uint32_t)code; i++) {
      gpio_put(EMUL_LED_GPIO, 1);
      sleep_ms(BLINK_ON_MS);
      gpio_put(EMUL_LED_GPIO, 0);
      sleep_ms(BLINK_OFF_MS);
    }
    sleep_ms(CODE_PAUSE_MS);
  }
}
