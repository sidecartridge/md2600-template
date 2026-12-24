/**
 * File: joystick.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The 2600's joystick as Booster's five inputs (see joystick.h).
 * The repeat counts the console's frames from the sets' frame counters, so it
 * keeps its pace whatever Booster's main loop does; the step of a held button
 * after a pause in the sets (a slow turn of the loop) is one repeat at most.
 *
 * From rp2350-booster-bootloader
 * (github.com/sidecartridge/rp2350-booster-bootloader)
 * booster/src/hosts/atari2600/joystick.c at commit a0dd028, unchanged.
 */

#include "include/joystick.h"

// SWCHA's player 0 bits (right 7, left 6, down 5, up 4) and the fire buttons'
// player 0 bit (7); 0 is pressed.
enum {
  SWCHA_RIGHT = 1U << 7,
  SWCHA_LEFT = 1U << 6,
  SWCHA_DOWN = 1U << 5,
  SWCHA_UP = 1U << 4,
  FIRE_P0 = 1U << 7,
  HELD_MAX = 255,
};

void joystick_init(joystick_t *joy) {
  joy->started = false;
  joy->frame = 0;
  joy->held = JOYSTICK_ALL;
  joy->heldFor = 0;
  joy->sinceRep = 0;
  joy->pending = 0;
}

static uint8_t heldFrom(uint8_t swcha, uint8_t fire) {
  uint8_t held = 0;
  if ((swcha & SWCHA_UP) == 0U) held |= JOYSTICK_UP;
  if ((swcha & SWCHA_DOWN) == 0U) held |= JOYSTICK_DOWN;
  if ((swcha & SWCHA_LEFT) == 0U) held |= JOYSTICK_LEFT;
  if ((swcha & SWCHA_RIGHT) == 0U) held |= JOYSTICK_RIGHT;
  if ((fire & FIRE_P0) == 0U) held |= JOYSTICK_FIRE;
  return held;
}

void joystick_set(joystick_t *joy, uint8_t swcha, uint8_t fire, uint8_t frame) {
  const uint8_t held = heldFrom(swcha, fire);
  if (!joy->started) {
    // The first set: only a release can be seen yet (the state is "all
    // pressed"), so nothing is told; its frame is where counting starts.
    joy->started = true;
    joy->frame = frame;
    joy->held = (uint8_t)(joy->held & held);
    joy->heldFor = 0;
    joy->sinceRep = 0;
    return;
  }
  const uint8_t frames = (uint8_t)(frame - joy->frame);
  if (frames == 0U) return;
  joy->frame = frame;

  const uint8_t pressed = (uint8_t)(held & (uint8_t)~joy->held);
  joy->pending |= pressed;
  const uint8_t directions = (uint8_t)(held & JOYSTICK_DIRECTIONS);
  if (directions == 0U || (pressed & JOYSTICK_DIRECTIONS) != 0U) {
    // Nothing held, or a direction newly pushed: the count starts again.
    joy->heldFor = 0;
    joy->sinceRep = 0;
  } else {
    // The same directions held: repeat once the delay is over, at most once a
    // set however many frames it skipped.
    const unsigned total = (unsigned)joy->heldFor + frames;
    joy->heldFor = (uint8_t)(total > HELD_MAX ? HELD_MAX : total);
    if (joy->heldFor >= JOYSTICK_REPEAT_DELAY) {
      const unsigned since = (unsigned)joy->sinceRep + frames;
      if (since >= JOYSTICK_REPEAT_EVERY) {
        joy->pending |= directions;
        joy->sinceRep = 0;
      } else {
        joy->sinceRep = (uint8_t)since;
      }
    }
  }
  joy->held = held;
}

void joystick_stop(joystick_t *joy) { joystick_init(joy); }

uint8_t joystick_next(joystick_t *joy) {
  for (uint8_t bit = 1U; bit <= JOYSTICK_FIRE; bit = (uint8_t)(bit << 1)) {
    if ((joy->pending & bit) != 0U) {
      joy->pending = (uint8_t)(joy->pending & (uint8_t)~bit);
      return bit;
    }
  }
  return 0;
}
