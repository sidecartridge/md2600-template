/**
 * File: buttons.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2024-2026 - GOODDATA LABS SL
 * Description: The board's three buttons (SELECT, SELECT_UP, SELECT_DOWN),
 * read on the core that runs the peripherals (core 1, md.c).
 * md-microfirmware-template's select.c (cd3f930) for each of them: a GPIO
 * edge interrupt (a raw handler, so the radio's own GPIO interrupt stays;
 * enabled on the core that calls buttons_init()) records presses, and
 * buttons_poll(), from that core's loop,
 * debounces them (BUTTONS_DEBOUNCE_MS), takes a press held BUTTONS_LONG_MS as
 * long, and sees a whole press that came while the loop was busy. Each
 * button is to 3V3 when pressed, with the pad's pull-down. Presses are
 * counted (vcsromButtons, over SWD) and handed to a callback; nothing resets
 * the RP (a restart crashes the console's program).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/buttons.h at commit 73ec7ad, unchanged.
 */

#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdbool.h>
#include <stdint.h>

#define BUTTONS_DEBOUNCE_MS 30  // a level stable this long counts
// Held this long: a long press. A firmware that takes this file may set its
// own in its build (-DBUTTONS_LONG_MS=10000 for a press held 10 s).
#ifndef BUTTONS_LONG_MS
#define BUTTONS_LONG_MS 2000
#endif

// The buttons, in this order (vcsromButtons.button[]).
#define BUTTON_SELECT 0U
#define BUTTON_UP 1U
#define BUTTON_DOWN 2U
#define BUTTON_COUNT 3U

typedef struct {
  uint32_t gpio;
  uint32_t shortPresses;  // released before BUTTONS_LONG_MS
  uint32_t longPresses;   // held BUTTONS_LONG_MS
  uint32_t edges;         // edges the interrupt saw (bounces included)
  uint32_t busyPresses;   // whole presses seen only by the interrupt
  uint32_t level;         // 1 while pressed (debounced)
} ButtonState;

typedef struct {
  ButtonState button[BUTTON_COUNT];
} ButtonsState;

// Read over SWD with no halt.
extern volatile ButtonsState vcsromButtons;

// A press: the button (BUTTON_*), and whether it was long.
typedef void (*buttons_callback_t)(uint32_t button, bool longPress);

// Configures the pins, the pull-downs and the edge interrupt, on the core
// that polls them.
void buttons_init(buttons_callback_t callback);

// From the peripherals' loop; never blocks.
void buttons_poll(void);

#endif  // BUTTONS_H
