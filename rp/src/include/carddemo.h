/**
 * File: carddemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The microSD card's demo, on the banked text's program: a
 * folder browsed with the joystick, a text file read, a note written. The
 * card's calls block: they run on core 0, in the entry's poll, while core 1
 * keeps the text on the TV. The page: docs/microsd.md.
 */

#ifndef CARDDEMO_H
#define CARDDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

bool carddemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard);
void carddemo_poll(void);

#endif  // CARDDEMO_H
