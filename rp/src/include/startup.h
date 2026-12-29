/**
 * File: startup.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's start, shown on the board's EMUL (green) LED for
 * troubleshooting with no probe and no console: on, steady, once the app has
 * started and serves its ROM; an error code blinked when it could not start
 * (the code's number of short blinks, a pause, again), never returning. The
 * code is also kept for SWD in vcsromStartupError. Every app made from this
 * template follows it; nothing else drives the LEDs in the critical path.
 */

#ifndef STARTUP_H
#define STARTUP_H

#include <stdint.h>

// Why the app could not start: the number of blinks.
typedef enum {
  STARTUP_NO_BOOSTER = 1,  // Booster should run (the power-on check), but no
                           // Booster is in flash
  STARTUP_NO_ENGINE = 2,   // the bus engine did not start: nothing is served
  STARTUP_NO_BANKS = 3,    // a banked ROM's switching, or a streamed one's
                           // core 1, did not start: bank 0 alone is served
} startup_error_t;

// The error code blinked, 0 when the app started; read over SWD.
extern volatile uint32_t vcsromStartupError;

// The app started and serves its ROM: the EMUL LED on, steady.
void startup_ok(void);

// The app could not start: blink `code` on the EMUL LED for ever.
void __attribute__((noreturn)) startup_fail(startup_error_t code);

#endif  // STARTUP_H
