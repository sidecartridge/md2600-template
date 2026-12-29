/**
 * File: ledsdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The LEDs' demo (see ledsdemo.h).
 */

#include "include/ledsdemo.h"

#include <stdio.h>
#include <string.h>

#include "include/input.h"
#include "include/joystick.h"
#include "include/leds.h"
#include "include/text.h"
#include "pico/stdlib.h"

#define COLUMNS 32
#define LINE_BYTES 40
#define BEAT_MS 1000
#define DARK_MS 100  // the EMUL LED, at every beat
#define BLINKS 3U
#define NO_DIRECTION 0xF0U  // SWCHA's bits of player 0: 0 is pressed
#define STALE_FRAMES 2U

// What the VOL LED says.
enum { DARK, LIT, BEATS, FIRE, COUNTS, CHOICES };
static const char* const names[CHOICES] = {
    [DARK] = "Off",
    [LIT] = "On",
    [BEATS] = "A flash every second",
    [FIRE] = "A flash when you press fire",
    [COUNTS] = "Three blinks when you do"};

static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};
static const uint8_t titles[TV_STANDARDS] = {[TV_PAL] = 0x2C, [TV_NTSC] = 0x1C};

static struct {
  tv_standard_t standard;
  joystick_t joystick;
  bool centred;  // the stick, once: it may be held from the menu
  bool ready;    // the LEDs are this demo's
  bool dark;     // the EMUL LED, for a moment
  absolute_time_t lightAt;
  absolute_time_t beatAt;
  uint32_t choice;
} demo;

static void show(void) {
  char lines[CHOICES][LINE_BYTES];
  for (uint32_t i = 0; i < CHOICES; i++) {
    (void)snprintf(lines[i], LINE_BYTES, "%c %s", demo.choice == i ? '>' : ' ',
                   names[i]);
  }
  const uint8_t title = titles[demo.standard];
  const TextScreen screen = {
      .lines = {"THE BOARD'S LEDS", NULL, "VOL is the app's. Up, down:", NULL,
                lines[DARK], lines[LIT], lines[BEATS], lines[FIRE],
                lines[COUNTS], NULL, "EMUL is on, dark for a moment",
                "every second: the app runs"},
      .colours = {title, 0x0E, 0x0E, 0x0E, 0x0E, title},
      .background = backgrounds[demo.standard],
      .columns = COLUMNS};
  (void)text_show(&screen);
}

static void choose(uint32_t choice) {
  demo.choice = choice % CHOICES;
  leds_set(LED_VOL, demo.choice == LIT);
  show();
}

// Never a wait: each turn looks at the time and goes on.
static void beat(void) {
  if (demo.dark && time_reached(demo.lightAt)) {
    leds_set(LED_EMUL, true);
    demo.dark = false;
  }
  if (!time_reached(demo.beatAt)) return;
  demo.beatAt = make_timeout_time_ms(BEAT_MS);
  demo.lightAt = make_timeout_time_ms(DARK_MS);
  demo.dark = true;
  leds_set(LED_EMUL, false);
  if (demo.choice == BEATS) leds_activityPulse(LED_VOL);
}

bool ledsdemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard) {
  memset(&demo, 0, sizeof(demo));
  demo.standard = standard;
  joystick_init(&demo.joystick);
  if (!text_start(rom, image)) return false;
  show();
  return true;
}

void ledsdemo_poll(void) {
  if (!demo.ready) {
    // Here and not in the start: until the app runs, the EMUL LED is the
    // start's (startup.h). It stays on.
    leds_init();
    leds_set(LED_EMUL, true);
    demo.beatAt = make_timeout_time_ms(BEAT_MS);
    demo.ready = true;
  }
  leds_poll();
  beat();
  InputSet set;
  if (input_get(&set) && input_staleFrames() <= STALE_FRAMES) {
    if ((set.swcha & NO_DIRECTION) == NO_DIRECTION) demo.centred = true;
    joystick_set(&demo.joystick, demo.centred ? set.swcha : NO_DIRECTION,
                 set.fire, set.frame);
  } else {
    joystick_stop(&demo.joystick);
  }
  switch (joystick_next(&demo.joystick)) {
    case JOYSTICK_UP:
      choose(demo.choice + CHOICES - 1U);
      break;
    case JOYSTICK_DOWN:
      choose(demo.choice + 1U);
      break;
    case JOYSTICK_FIRE:
      if (demo.choice == FIRE) leds_activityPulse(LED_VOL);
      if (demo.choice == COUNTS) leds_startCountSequence(LED_VOL, BLINKS);
      break;
    default:
      break;
  }
}
