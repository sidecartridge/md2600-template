/**
 * File: textdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The banked text's demo: a screen of text in 32 columns, then in
 * 12, with the time and player 0's joystick. The page: docs/text.md.
 */

#ifndef TEXTDEMO_H
#define TEXTDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The table's start (demos.h): the text's, and the first screen.
bool textdemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard);

// On any turn of the main loop: the screen again when what it says has changed.
// It needs no frame_poll(): core 1 puts a screen on the TV between two frames.
void textdemo_poll(void);

#endif  // TEXTDEMO_H
