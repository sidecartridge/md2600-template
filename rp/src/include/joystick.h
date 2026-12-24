/**
 * File: joystick.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The 2600's joystick as Booster's five inputs. The menu ROM
 * sends player 0's joystick and fire button every frame through the input
 * windows (input.c gathers them into a set); this turns the sets into
 * presses: a direction or the button newly pushed, and a direction held
 * repeating, counted in the console's frames, for a list. The button does
 * not repeat: one press, one choice.
 *
 * Three rules: everything reads released until the first set and whenever
 * the sets stop coming (the console off, the board busy); the state starts
 * as everything pressed, so a button already held when the sets start (or
 * start again) is not a press; and sampling once a frame is the debounce.
 *
 * No SDK here: the host tests build it.
 *
 * From rp2350-booster-bootloader
 * (github.com/sidecartridge/rp2350-booster-bootloader)
 * booster/src/hosts/atari2600/include/joystick.h at commit a0dd028, unchanged.
 */

#ifndef JOYSTICK_H
#define JOYSTICK_H

#include <stdbool.h>
#include <stdint.h>

// The five inputs as bits, in the order they are told (joystick_next).
enum {
  JOYSTICK_UP = 1U << 0,
  JOYSTICK_DOWN = 1U << 1,
  JOYSTICK_LEFT = 1U << 2,
  JOYSTICK_RIGHT = 1U << 3,
  JOYSTICK_FIRE = 1U << 4,
  JOYSTICK_ALL = 0x1FU,
  JOYSTICK_DIRECTIONS = 0x0FU,
};

enum {
  JOYSTICK_REPEAT_DELAY = 20,  // frames a direction is held before it repeats
  JOYSTICK_REPEAT_EVERY = 6,   // then a press every this many frames
};

typedef struct {
  bool started;      // a set has come since the start or the last stop
  uint8_t frame;     // the last set's frame counter
  uint8_t held;      // the inputs held at the last set
  uint8_t heldFor;   // frames the directions held have been held, at most 255
  uint8_t sinceRep;  // frames since the last repeat
  uint8_t pending;   // presses not yet told
} joystick_t;

void joystick_init(joystick_t *joy);

// A set from the menu ROM: SWCHA and the fire buttons as the 6507 read them
// (0 pressed), and its frame counter's low byte. A set already seen (the same
// frame) changes nothing.
void joystick_set(joystick_t *joy, uint8_t swcha, uint8_t fire, uint8_t frame);

// The sets have stopped: everything released, and the next set starts again
// as if everything were pressed.
void joystick_stop(joystick_t *joy);

// The next press not yet told, as one JOYSTICK_ bit (up first, fire last), or
// 0 when there is none.
uint8_t joystick_next(joystick_t *joy);

#endif  // JOYSTICK_H
