/**
 * File: radiodemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The radio's demo, on the banked text's program: the network
 * that Booster was set up with, joined while the TV shows how it goes. The
 * page: docs/radio.md.
 */

#ifndef RADIODEMO_H
#define RADIODEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

bool radiodemo_start(RomemulEntry* rom, const uint8_t* image,
                     tv_standard_t standard);
void radiodemo_poll(void);

#endif  // RADIODEMO_H
