/**
 * File: pmod.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The eight pins of the board's PMOD connector, for what you
 * connect to it: digital inputs and outputs, and analogue inputs on all but the
 * first. A pin here is its number on the connector, 1 to 8; 9 and 10 are the
 * ground, 11 and 12 are 3.3 V.
 *
 *   pmod_input(3, PMOD_UP);         // a switch to ground
 *   if (!pmod_get(3)) jump();
 *   pmod_output(2, false);          // a LED, with its resistor
 *   paddle = pmod_analogue(4);      // 0 to 4095
 *
 * From the main loop, once the app serves. 3.3 V at most on any pin: they go
 * straight to the chip. The page: docs/pmod.md.
 *
 * After vcs-rom-emulator's draft (github.com/sidecartridge/vcs-rom-emulator,
 * expansion.c, never released): the connector's order is its, checked with the
 * board's sheet.
 */

#ifndef PMOD_H
#define PMOD_H

#include <stdbool.h>
#include <stdint.h>

#define PMOD_PINS 8U
#define PMOD_ANALOGUE_MAX 4095U  // 3.3 V

// What an input reads with nothing connected.
typedef enum {
  PMOD_DOWN,   // low
  PMOD_UP,     // high
  PMOD_LOOSE,  // anything: for what always drives it
} PmodPull;

// An input. Until a call here a pin is let go, and reads low.
void pmod_input(uint32_t pin, PmodPull pull);
bool pmod_get(uint32_t pin);

// An output, which starts at `level`: never on a pin that something else
// drives.
void pmod_output(uint32_t pin, bool level);
void pmod_put(uint32_t pin, bool level);

// The voltage of pins 2 to 8, 0 to PMOD_ANALOGUE_MAX, in two microseconds: the
// pin is an analogue input from then on, until one of the calls above. 0 for
// pin 1, which has none.
uint32_t pmod_analogue(uint32_t pin);

// The chip's name for a pin, GPIO 21 for pin 1.
uint32_t pmod_gpio(uint32_t pin);

#endif  // PMOD_H
