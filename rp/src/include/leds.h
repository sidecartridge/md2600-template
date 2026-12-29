/**
 * File: leds.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2024-2026 - GOODDATA LABS SL
 * Description: The board's two LEDs, EMUL (GPIO 4) and VOL (GPIO 5), driven
 * without blocking. md-drives-emulator's blink.c (c871cab) state machine for
 * each LED: an activity pulse (on now, off LEDS_ACTIVITY_ON_US after the last
 * pulse) and a count sequence (N blinks), run by leds_poll() from the main
 * loop. The Multi-device's LED is the radio's (each write a bus transaction);
 * these are plain GPIOs. Their meanings follow sidecartos's (the same pins):
 * EMUL the board serving, VOL activity.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator),
 * rp/src/include/leds.h at commit ac5a887. Unchanged.
 */

#ifndef LEDS_H
#define LEDS_H

#include <stdbool.h>
#include <stdint.h>

#define LED_EMUL 0U
#define LED_VOL 1U
#define LED_COUNT 2U

#define LEDS_ACTIVITY_ON_US 25000  // an activity pulse's length
#define LEDS_SEQUENCE_ON_MS 200    // a count sequence's blink
#define LEDS_SEQUENCE_OFF_MS 200

// Configures the pins (off).
void leds_init(void);

// On or off now (ends a sequence or a pulse).
void leds_set(uint32_t led, bool lit);

// On now, off LEDS_ACTIVITY_ON_US after the last call; ignored during a
// count sequence.
void leds_activityPulse(uint32_t led);

// `count` blinks of LEDS_SEQUENCE_ON_MS, LEDS_SEQUENCE_OFF_MS apart.
void leds_startCountSequence(uint32_t led, uint32_t count);

// From the peripherals' loop; never blocks.
void leds_poll(void);

#endif  // LEDS_H
