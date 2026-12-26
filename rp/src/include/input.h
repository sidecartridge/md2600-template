/**
 * File: input.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The console's inputs as the 6507 sends them through the
 * signalling windows (windows.h), md-framebuffer-template's IKBD scheme on
 * the 2600: both joysticks (SWCHA), their fire buttons and the front
 * switches (SWCHB), once a frame, FRAME last. A set is published when its
 * FRAME arrives with all three values read since the last, so a reader never
 * sees two frames mixed. Core 0's: channel_poll hands it each window read.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/input.h at commit 3ad0d6d, unchanged.
 */

#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stdint.h>

#include "windows.h"

// A frame's inputs as the 6507 read them; 0 is pressed (or held).
typedef struct {
  uint8_t swcha;  // player 0 in bits 7-4 (right, left, down, up), 1 in 3-0
  uint8_t fire;   // bit 7 player 0's fire button, bit 6 player 1's
  uint8_t swchb;  // RESET bit 0, SELECT 1, colour 3, difficulties 6 and 7
  uint8_t frame;  // the 6507's frame counter, low byte
} InputSet;

// The values whose bits are tracked, in this order.
#define INPUT_VALUES 3U
#define INPUT_SWCHA 0U
#define INPUT_FIRE 1U
#define INPUT_SWCHB 2U

typedef struct {
  InputSet set;                        // the last complete set
  uint32_t sets;                       // complete sets taken
  uint32_t reads[WINDOW_INPUT_COUNT];  // reads by window, FRAME page first
  uint32_t partial;                    // FRAMEs without all three values
  uint32_t missedFrames;               // frames skipped between two sets
  uint32_t setMark;                    // vcsromFrameMarks at the last set
  uint8_t seenLow[INPUT_VALUES];       // bits seen 0 since boot
  uint8_t seenHigh[INPUT_VALUES];      // bits seen 1 since boot
} InputState;

// Read over SWD with no halt.
extern volatile InputState vcsromInput;

// A read of input window `page` carrying `byte` (channel.c).
void input_take(uint32_t page, uint8_t byte);

// The last complete set into `out`; false before the first.
bool input_get(InputSet* out);

// Frame marks since the last complete set: 0 or 1 while the 6507 sends
// every frame, more while it does not.
uint32_t input_staleFrames(void);

#endif  // INPUT_H
