/**
 * File: adc.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The analogue inputs of emuMD2600's board: what each of the eight
 * reads, GPIO 40 to 47, as `-O adc=0,100,...` says, and 0 without it. A pin
 * that was never made analogue is a fault of the app's.
 */

#include "hardware/adc.h"

#include <stdlib.h>

#include "mdfw.h"
#include "pico/stdlib.h"

#define INPUTS 8U
#define FIRST_GPIO 40U

static bool ready;
static uint32_t analogue;  // bit i: input i
static uint32_t selected;

void adc_init(void) { ready = true; }

void adc_gpio_init(uint gpio) {
  if (gpio < FIRST_GPIO || gpio >= FIRST_GPIO + INPUTS) {
    panic("adc: GPIO %u has no analogue input", gpio);
  }
  analogue |= 1U << (gpio - FIRST_GPIO);
}

void adc_select_input(uint input) { selected = input; }

uint16_t adc_read(void) {
  if (!ready) panic("adc: read before adc_init()");
  if ((analogue >> selected & 1U) == 0U) {
    panic("adc: input %u's pin is not analogue", (unsigned)selected);
  }
  const char* at = mdfw_option("adc");
  for (uint32_t i = 0; at != NULL && i < selected; i++) {
    at = strchr(at, ',');
    if (at != NULL) at++;
  }
  return at != NULL ? (uint16_t)strtoul(at, NULL, 10) : 0U;
}
