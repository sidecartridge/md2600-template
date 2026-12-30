/**
 * File: pmoddemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The PMOD connector's demo (see pmoddemo.h). It drives no pin
 * until the player says so, and pin 1 never: something that switches the
 * console's power may be there.
 */

#include "include/pmoddemo.h"

#include <stdio.h>
#include <string.h>

#include "include/input.h"
#include "include/joystick.h"
#include "include/pmod.h"
#include "include/text.h"
#include "pico/stdlib.h"

#define COLUMNS 32
#define LINE_BYTES 40
#define FIRST_LINE 2U
#define LOOK_MS 100
#define MILLIVOLTS 3300U
#define WHITE 0x0EU
#define NO_DIRECTION 0xF0U  // SWCHA's bits of player 0: 0 is pressed
#define STALE_FRAMES 2U

// What a pin is. Left and right go through the first three.
enum { PULLED_DOWN, PULLED_UP, ANALOGUE, OUTPUT, KINDS };
static const char* const names[KINDS] = {[PULLED_DOWN] = "pulled down",
                                         [PULLED_UP] = "pulled up",
                                         [ANALOGUE] = "analogue",
                                         [OUTPUT] = "output"};

static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};
static const uint8_t titles[TV_STANDARDS] = {[TV_PAL] = 0x2C, [TV_NTSC] = 0x1C};

typedef char Rows[PMOD_PINS][LINE_BYTES];

static struct {
  tv_standard_t standard;
  joystick_t joystick;
  bool centred;  // the stick, once: it may be held from the menu
  bool ready;
  uint32_t cursor;
  uint8_t kind[PMOD_PINS];
  bool level[PMOD_PINS];  // an output's
  absolute_time_t lookAt;
  Rows shown;
} pins;

static void apply(uint32_t row) {
  const uint32_t pin = row + 1U;
  switch (pins.kind[row]) {
    case OUTPUT:
      pmod_output(pin, pins.level[row]);
      break;
    case ANALOGUE:
      break;  // each reading makes it so
    default:
      pmod_input(pin, pins.kind[row] == PULLED_UP ? PMOD_UP : PMOD_DOWN);
      break;
  }
}

static void show(void) {
  const uint8_t title = titles[pins.standard];
  TextScreen screen = {
      .lines = {[0] = "THE EXPANSION PINS",
                [1] = "Left, right: what a pin is",
                [TEXT_LINES - 2] = "Fire: drive it, low or high",
                [TEXT_LINES - 1] = "Pin 1 is only read here"},
      .colours = {title, WHITE, WHITE, WHITE, WHITE, title},
      .background = backgrounds[pins.standard],
      .columns = COLUMNS};
  for (uint32_t row = 0; row < PMOD_PINS; row++) {
    screen.lines[FIRST_LINE + row] = pins.shown[row];
  }
  (void)text_show(&screen);
}

// Every pin as it is now, on the TV only when a line changes.
static void look(void) {
  Rows now;
  memset(now, 0, sizeof(now));
  for (uint32_t row = 0; row < PMOD_PINS; row++) {
    const uint32_t pin = row + 1U;
    char value[LINE_BYTES];
    if (pins.kind[row] == ANALOGUE) {
      const uint32_t volts =
          pmod_analogue(pin) * MILLIVOLTS / PMOD_ANALOGUE_MAX;
      (void)snprintf(value, sizeof(value), "%lu mV", (unsigned long)volts);
    } else {
      (void)snprintf(value, sizeof(value), "%s",
                     pmod_get(pin) ? "high" : "low");
    }
    (void)snprintf(now[row], LINE_BYTES, "%c %lu GPIO%lu %-12s%s",
                   pins.cursor == row ? '>' : ' ', (unsigned long)pin,
                   (unsigned long)pmod_gpio(pin), names[pins.kind[row]], value);
  }
  if (memcmp(now, pins.shown, sizeof(now)) == 0) return;
  memcpy(pins.shown, now, sizeof(now));
  show();
}

static void change(uint8_t press) {
  const uint32_t row = pins.cursor;
  switch (press) {
    case JOYSTICK_UP:
      pins.cursor = (row + PMOD_PINS - 1U) % PMOD_PINS;
      break;
    case JOYSTICK_DOWN:
      pins.cursor = (row + 1U) % PMOD_PINS;
      break;
    case JOYSTICK_LEFT:
      if (pins.kind[row] == 0U) return;
      pins.kind[row]--;
      apply(row);
      break;
    case JOYSTICK_RIGHT:
      if (row == 0U || pins.kind[row] >= ANALOGUE) return;
      pins.kind[row]++;
      apply(row);
      break;
    case JOYSTICK_FIRE:
      // The one way to an output: a direction held repeats, and fire does not.
      if (row == 0U) return;
      pins.level[row] = pins.kind[row] == OUTPUT && !pins.level[row];
      pins.kind[row] = OUTPUT;
      apply(row);
      break;
    default:
      return;
  }
  look();
}

bool pmoddemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard) {
  if (!text_start(rom, image)) return false;
  memset(&pins, 0, sizeof(pins));
  pins.standard = standard;
  joystick_init(&pins.joystick);
  show();
  return true;
}

void pmoddemo_poll(void) {
  if (!pins.ready) {
    // Here and not in the start: the console waits for nobody's pins.
    pins.ready = true;
    for (uint32_t row = 0; row < PMOD_PINS; row++) apply(row);
  }
  if (time_reached(pins.lookAt)) {
    pins.lookAt = make_timeout_time_ms(LOOK_MS);
    look();
  }
  InputSet set;
  if (input_get(&set) && input_staleFrames() <= STALE_FRAMES) {
    if ((set.swcha & NO_DIRECTION) == NO_DIRECTION) pins.centred = true;
    joystick_set(&pins.joystick, pins.centred ? set.swcha : NO_DIRECTION,
                 set.fire, set.frame);
  } else {
    joystick_stop(&pins.joystick);
  }
  change(joystick_next(&pins.joystick));
}
