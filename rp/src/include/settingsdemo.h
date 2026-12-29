/**
 * File: settingsdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Three settings of the app's own, a text, a number and a yes or
 * no, changed with the joystick, written with fire and there again after a
 * power-on; and one of Booster's, only read. The page: docs/settings.md.
 */

#ifndef SETTINGSDEMO_H
#define SETTINGSDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start and poll (demos.h).
bool settingsdemo_start(RomemulEntry* rom, const uint8_t* image,
                        tv_standard_t standard);
void settingsdemo_poll(void);

#endif  // SETTINGSDEMO_H
