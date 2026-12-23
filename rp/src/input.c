/**
 * File: input.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The console's inputs from the signalling windows (input.h):
 * each window read updates the frame's pending set, and FRAME, sent last,
 * publishes it when all three values came since the last.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/input.c at commit 3ad0d6d, unchanged.
 */

#include "include/input.h"

#define BYTE_MASK 0xFFU
// The values a frame's set needs before its FRAME publishes it.
#define SEEN_SWCHA (1U << INPUT_SWCHA)
#define SEEN_FIRE (1U << INPUT_FIRE)
#define SEEN_SWCHB (1U << INPUT_SWCHB)
#define SEEN_ALL (SEEN_SWCHA | SEEN_FIRE | SEEN_SWCHB)

volatile InputState vcsromInput;

// main.c's frame mark count (the pio0 watcher).
extern volatile uint32_t vcsromFrameMarks;

static uint8_t pending[INPUT_VALUES];
static uint32_t pendingSeen;  // SEEN_* since the last FRAME

static void value(uint32_t index, uint8_t byte) {
  pending[index] = byte;
  pendingSeen |= 1U << index;
  vcsromInput.seenLow[index] |= (uint8_t)~byte;
  vcsromInput.seenHigh[index] |= byte;
}

// FRAME: the set published if it is whole.
static void frame(uint8_t counter) {
  if (pendingSeen != SEEN_ALL) {
    vcsromInput.partial++;
  } else {
    if (vcsromInput.sets != 0) {
      const uint32_t step = (counter - vcsromInput.set.frame) & BYTE_MASK;
      if (step > 1U) vcsromInput.missedFrames += step - 1U;
    }
    vcsromInput.set.swcha = pending[INPUT_SWCHA];
    vcsromInput.set.fire = pending[INPUT_FIRE];
    vcsromInput.set.swchb = pending[INPUT_SWCHB];
    vcsromInput.set.frame = counter;
    vcsromInput.setMark = vcsromFrameMarks;
    vcsromInput.sets++;
  }
  pendingSeen = 0;
}

void input_take(uint32_t page, uint8_t byte) {
  const uint32_t index = page - WINDOW_INPUT_FIRST;
  if (index >= WINDOW_INPUT_COUNT) return;
  vcsromInput.reads[index]++;
  switch (page) {
    case WINDOW_SWCHA_PAGE:
      value(INPUT_SWCHA, byte);
      break;
    case WINDOW_FIRE_PAGE:
      value(INPUT_FIRE, byte);
      break;
    case WINDOW_SWCHB_PAGE:
      value(INPUT_SWCHB, byte);
      break;
    default:  // WINDOW_FRAME_PAGE
      frame(byte);
      break;
  }
}

bool input_get(InputSet* out) {
  if (vcsromInput.sets == 0) return false;
  out->swcha = vcsromInput.set.swcha;
  out->fire = vcsromInput.set.fire;
  out->swchb = vcsromInput.set.swchb;
  out->frame = vcsromInput.set.frame;
  return true;
}

uint32_t input_staleFrames(void) {
  return vcsromFrameMarks - vcsromInput.setMark;
}
