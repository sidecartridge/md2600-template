/**
 * File: adc.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The analogue inputs for emuMD2600, which has none: the calls of
 * the Pico SDK's hardware/adc.h that pmod.c makes. emu/adc.c answers.
 */

#ifndef HARDWARE_ADC_H
#define HARDWARE_ADC_H

#include <stdint.h>

#include "pico/types.h"

void adc_init(void);
void adc_gpio_init(uint gpio);
void adc_select_input(uint input);
uint16_t adc_read(void);

#endif  // HARDWARE_ADC_H
