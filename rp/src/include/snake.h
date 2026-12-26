/**
 * File: snake.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Snake, a whole game on the framebuffer: the rules, the picture
 * and the sound, a step for each frame of the console. The page:
 * docs/games.md.
 */

#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The longest a frame's work has taken, from the copy to the next picture
// ready. Read over SWD.
extern volatile uint32_t vcsromSnakeMaxUs;

// The table's start and frame (demos.h).
bool snake_start(RomemulEntry* rom, const uint8_t* image,
                 tv_standard_t standard);
void snake_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // SNAKE_H
