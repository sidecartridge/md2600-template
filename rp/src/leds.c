/**
 * File: leds.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2024-2026 - GOODDATA LABS SL
 * Description: The board's two LEDs (see leds.h). md-drives-emulator's
 * blink.c (c871cab): its activity pulse and count sequence, per LED, on
 * gpio_put.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator),
 * rp/src/leds.c at commit ac5a887. Unchanged.
 */

#include "include/leds.h"

#include "hardware/gpio.h"
#include "pico/stdlib.h"

typedef struct {
  uint32_t gpio;
  bool activityOn;
  absolute_time_t activityOff;
  bool sequenceActive;
  bool sequenceOn;
  uint32_t sequenceRemaining;
  absolute_time_t sequenceNext;
} Led;

static Led leds[LED_COUNT] = {{.gpio = EMUL_LED_GPIO}, {.gpio = VOL_LED_GPIO}};

static void put(const Led* led, bool lit) { gpio_put(led->gpio, lit); }

void leds_init(void) {
  for (uint32_t i = 0; i < LED_COUNT; i++) {
    gpio_init(leds[i].gpio);
    gpio_set_dir(leds[i].gpio, GPIO_OUT);
    gpio_put(leds[i].gpio, false);
  }
}

void leds_set(uint32_t led, bool lit) {
  if (led >= LED_COUNT) return;
  leds[led].sequenceActive = false;
  leds[led].activityOn = false;
  put(&leds[led], lit);
}

void leds_activityPulse(uint32_t led) {
  if (led >= LED_COUNT || leds[led].sequenceActive) return;
  // During a burst the LED is already on: only the first pulse writes it,
  // the rest push the off time back.
  if (!leds[led].activityOn) {
    leds[led].activityOn = true;
    put(&leds[led], true);
  }
  leds[led].activityOff = make_timeout_time_us(LEDS_ACTIVITY_ON_US);
}

void leds_startCountSequence(uint32_t led, uint32_t count) {
  if (led >= LED_COUNT || count == 0) return;
  Led* state = &leds[led];
  state->activityOn = false;
  state->sequenceActive = true;
  state->sequenceOn = true;
  state->sequenceRemaining = count;
  put(state, true);
  state->sequenceNext = make_timeout_time_ms(LEDS_SEQUENCE_ON_MS);
}

static void pollOne(Led* led) {
  if (led->sequenceActive) {
    if (absolute_time_diff_us(get_absolute_time(), led->sequenceNext) >= 0) {
      return;
    }
    if (led->sequenceOn) {
      put(led, false);
      led->sequenceOn = false;
      if (led->sequenceRemaining > 0) led->sequenceRemaining--;
      if (led->sequenceRemaining == 0) {
        led->sequenceActive = false;
        return;
      }
      led->sequenceNext = make_timeout_time_ms(LEDS_SEQUENCE_OFF_MS);
      return;
    }
    put(led, true);
    led->sequenceOn = true;
    led->sequenceNext = make_timeout_time_ms(LEDS_SEQUENCE_ON_MS);
    return;
  }
  if (!led->activityOn) return;
  if (absolute_time_diff_us(get_absolute_time(), led->activityOff) > 0) return;
  put(led, false);
  led->activityOn = false;
}

void leds_poll(void) {
  for (uint32_t i = 0; i < LED_COUNT; i++) pollOne(&leds[i]);
}
