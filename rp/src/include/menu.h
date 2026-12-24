/**
 * File: menu.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's first screen: the demos of the table (demos.h) in a
 * list, and Booster at its end, chosen with player 0's joystick. The page:
 * docs/menu.md.
 */

#ifndef MENU_H
#define MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's calls. The cursor starts on the demo just left.
bool menu_start(RomemulEntry* rom, const uint8_t* image,
                tv_standard_t standard);
void menu_poll(void);

#endif  // MENU_H
