/**
 * File: pmoddemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The PMOD connector's demo (docs/pmod.md): its eight pins on the
 * banked text, what each is and what it reads, chosen with the joystick.
 */

#ifndef PMODDEMO_H
#define PMODDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

bool pmoddemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard);
void pmoddemo_poll(void);

#endif  // PMODDEMO_H
