/**
 * File: select.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: What the board's SELECT asks of a running app (see select.h),
 * from the presses buttons.c finds.
 */

#include "include/select.h"

#include <stdbool.h>
#include <stddef.h>

#include "hardware/gpio.h"
#include "pico/stdlib.h"

// As on the Atari ST. Under it, a press meant to leave a demo could erase the
// settings.
#define RESET_HOLD_MS 10000
#define RELEASED_US ((uint32_t)BUTTONS_DEBOUNCE_MS * 1000U)
#if BUTTONS_LONG_MS != RESET_HOLD_MS
#error "BUTTONS_LONG_MS=10000 is needed: SELECT held that long erases settings"
#endif

#define SWCHB_SELECT 0x02U  // 0 is pressed

volatile uint32_t vcsromSelectAsk = SELECT_ASK_NONE;

static buttons_callback_t otherButtons = NULL;
static bool ignored[BUTTON_COUNT];  // down at the start, not released yet
static uint32_t lastDownUs[BUTTON_COUNT];

static bool isDown(uint32_t button) {
  return gpio_get(vcsromButtons.button[button].gpio);
}

static void onPress(uint32_t button, bool longPress) {
  if (ignored[button]) {
    ignored[button] = false;
    return;
  }
  if (button != BUTTON_SELECT) {
    if (otherButtons != NULL) otherButtons(button, longPress);
    return;
  }
  // buttons.c times a press by its poll: a short one that ended while the
  // main loop was away for 10 s would come as long. The erase needs the
  // button still down.
  vcsromSelectAsk =
      longPress && isDown(button) ? SELECT_ASK_RESET : SELECT_ASK_UP;
}

void select_start(buttons_callback_t others) {
  otherButtons = others;
  buttons_init(onPress);
  const uint32_t now = time_us_32();
  for (uint32_t i = 0; i < BUTTON_COUNT; i++) {
    ignored[i] = isDown(i);
    lastDownUs[i] = now;
  }
}

uint32_t select_poll(void) {
  buttons_poll();
  const uint32_t now = time_us_32();
  for (uint32_t i = 0; i < BUTTON_COUNT; i++) {
    if (isDown(i)) {
      lastDownUs[i] = now;
    } else if (vcsromButtons.button[i].level == 0U &&
               now - lastDownUs[i] >= RELEASED_US) {
      // Released, and not a bounce, before buttons.c took it for a press:
      // nothing left to ignore.
      ignored[i] = false;
    }
  }
  const uint32_t ask = vcsromSelectAsk;
  if (ask != SELECT_ASK_NONE) vcsromSelectAsk = SELECT_ASK_NONE;
  return ask;
}

void select_console(uint8_t swchb) {
  static bool seenUp = false;
  static bool wasDown = false;
  const bool down = (swchb & SWCHB_SELECT) == 0U;
  if (!down && wasDown) vcsromSelectAsk = SELECT_ASK_UP;
  if (!down) seenUp = true;
  wasDown = down && seenUp;
}
