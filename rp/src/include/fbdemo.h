/**
 * File: fbdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The playfield framebuffer's demo: a ball and a bar that move
 * every frame, and at the bottom how much of VBLANK the board used. With fire
 * held the picture is put in too late, and the screen tears. The page:
 * docs/framebuffer.md.
 */

#ifndef FBDEMO_H
#define FBDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start, frame and poll (demos.h).
bool fbdemo_start(RomemulEntry* rom, const uint8_t* image,
                  tv_standard_t standard);
void fbdemo_frame(RomemulEntry* rom, tv_standard_t standard);
void fbdemo_poll(void);

#endif  // FBDEMO_H
