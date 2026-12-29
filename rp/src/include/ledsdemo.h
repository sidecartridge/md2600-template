/**
 * File: ledsdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The LEDs' demo (docs/leds.md), on the text's ROM: what the VOL
 * LED says is chosen with the joystick, and the EMUL LED, on since the start,
 * goes dark for a moment every second: the main loop runs.
 */

#ifndef LEDSDEMO_H
#define LEDSDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// Its entry in demos.c's table (demos.h).
bool ledsdemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard);
void ledsdemo_poll(void);

#endif  // LEDSDEMO_H
