/**
 * File: pmod.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The pins of the PMOD connector (see pmod.h).
 */

#include "include/pmod.h"

#include "hardware/adc.h"
#include "hardware/gpio.h"

#define ANALOGUE_FIRST 40U  // GPIO 40 is the converter's input 0

// By the connector's numbers. GPIO 41, between them, is the microSD's.
static const uint8_t gpios[PMOD_PINS] = {21, 44, 40, 45, 42, 46, 43, 47};

static bool there(uint32_t pin) { return pin >= 1U && pin <= PMOD_PINS; }

uint32_t pmod_gpio(uint32_t pin) { return there(pin) ? gpios[pin - 1U] : 0U; }

void pmod_input(uint32_t pin, PmodPull pull) {
  if (!there(pin)) return;
  const uint32_t gpio = pmod_gpio(pin);
  gpio_init(gpio);
  gpio_set_pulls(gpio, pull == PMOD_UP, pull == PMOD_DOWN);
}

bool pmod_get(uint32_t pin) { return there(pin) && gpio_get(pmod_gpio(pin)); }

void pmod_output(uint32_t pin, bool level) {
  if (!there(pin)) return;
  const uint32_t gpio = pmod_gpio(pin);
  // The level before the pin is let out, so it never shows the other one.
  gpio_put(gpio, level);
  gpio_set_dir(gpio, GPIO_OUT);
  gpio_set_function(gpio, GPIO_FUNC_SIO);
}

void pmod_put(uint32_t pin, bool level) {
  if (there(pin)) gpio_put(pmod_gpio(pin), level);
}

uint32_t pmod_analogue(uint32_t pin) {
  static bool ready;
  const uint32_t gpio = pmod_gpio(pin);
  if (gpio < ANALOGUE_FIRST) return 0U;
  if (!ready) {
    adc_init();
    ready = true;
  }
  adc_gpio_init(gpio);
  adc_select_input(gpio - ANALOGUE_FIRST);
  return adc_read();
}
