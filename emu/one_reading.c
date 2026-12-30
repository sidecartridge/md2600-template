/**
 * File: one_reading.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: pmod.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the converter's input is never chosen, so every pin
 * reads as the first.
 */

#include "hardware/adc.h"
#define adc_gpio_init(gpio) adc_gpio_init(40)
#define adc_select_input(input) adc_select_input(0)
#include "../rp/src/pmod.c"
