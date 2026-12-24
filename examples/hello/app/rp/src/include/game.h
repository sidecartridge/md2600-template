/**
 * File: game.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Your game. It starts as a square that the joystick moves
 * between two lines, on the framebuffer (docs/framebuffer.md): fire changes
 * its colour and the console's RESET puts it back in the middle.
 */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start and frame (demos.h).
bool game_start(RomemulEntry* rom, const uint8_t* image,
                tv_standard_t standard);
void game_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // GAME_H
