/**
 * File: budget.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The time that an app's frame has on core 0, and what is left of
 * it: from frame_poll()'s yes until the next frame mark. Work that goes past it
 * loses a frame, and what the entry's `poll` takes is not counted: keep as much
 * free. The page: docs/rp2350.md.
 *
 *   void game_frame(RomemulEntry* rom, tv_standard_t standard) {
 *     budget_begin();
 *     fb_copy();
 *     // what the frame needs, then more while budget_leftUs() has room
 *     fb_show();
 *     budget_end();
 *   }
 */

#ifndef BUDGET_H
#define BUDGET_H

#include <stdint.h>

#include "tvsetting.h"

// Read over SWD.
typedef struct {
  uint32_t limitUs;  // a frame's length, less what its mark may have waited
  uint32_t lastUs;   // the last frame's work, from begin to end
  uint32_t maxUs;    // the longest
  uint32_t over;     // of them, the ones past the limit
} Budget;
extern volatile Budget vcsromBudget;

// Once, in the entry's start: the console's frame, and the counts to zero.
void budget_start(tv_standard_t standard);

// First thing in the entry's frame, and last.
void budget_begin(void);
void budget_end(void);

// Microseconds left for this frame's work, 0 when there are none: to leave the
// rest of a long work for the next frame.
uint32_t budget_leftUs(void);

#endif  // BUDGET_H
