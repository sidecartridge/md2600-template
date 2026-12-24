/**
 * File: select.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: What the board's SELECT asks of a running app, in every demo:
 * a short press, one level up (from a demo to the menu, from the menu to
 * Booster); held 10 s, the factory reset of the Atari ST's microfirmwares.
 * It only says what is asked: main() does it, through the hand-over. The
 * page: docs/buttons.md.
 *
 * SELECT held at power-on is not here: the power-on check (poweron.h) finds
 * it first thing in main(), and Booster runs.
 */

#ifndef SELECT_H
#define SELECT_H

#include <stdint.h>

#include "buttons.h"

// What SELECT asks (vcsromSelectAsk).
#define SELECT_ASK_NONE 0U
#define SELECT_ASK_UP 1U     // a short press: one level up
#define SELECT_ASK_RESET 2U  // held BUTTONS_LONG_MS: the factory reset

// The request not taken yet. SWD writes it as a press does (`swd.py word
// vcsromSelectAsk --set 1 --elf ELF`).
extern volatile uint32_t vcsromSelectAsk;

// Watch the three buttons, on the core that calls select_poll(). A button
// already down is ignored until it is released. A press of UP or DOWN goes to
// `others` (NULL: only counted, in vcsromButtons).
void select_start(buttons_callback_t others);

// From the main loop, on every turn: what SELECT asks, once a press. Never
// blocks.
uint32_t select_poll(void);

// From the main loop, with the last inputs the console sent: its own SELECT
// (SWCHB, input.h) asks one level up too, when it is released. It never
// resets. One already down at the start is ignored until it is released.
void select_console(uint8_t swchb);

#endif  // SELECT_H
