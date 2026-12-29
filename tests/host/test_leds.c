// units: rp/src/leds.c
// The board's LEDs: a flash, a count of blinks and what ends them, each LED on
// its own.
#include "hardware/gpio.h"
#include "include/leds.h"
#include "pico/stdlib.h"
#include "test.h"

static uint64_t now;
static bool pins[48];
static uint32_t writes;

uint64_t time_us_64(void) { return now; }
void gpio_init(uint32_t pin) { pins[pin] = false; }
void gpio_set_dir(uint32_t pin, bool out) {
  CHECK(out);
  CHECK(pin == EMUL_LED_GPIO || pin == VOL_LED_GPIO);
}
void gpio_put(uint32_t pin, bool value) {
  pins[pin] = value;
  writes++;
}

// The main loop, for some milliseconds, turning every 100 us: how many of its
// turns end with the VOL LED on.
static uint32_t litFor(uint32_t ms) {
  uint32_t lit = 0;
  for (uint32_t i = 0; i < ms * 10U; i++) {
    now += 100;
    leds_poll();
    lit += pins[VOL_LED_GPIO] ? 1U : 0U;
  }
  return lit;
}

int main(void) {
  now = 5000000000ULL;  // past 32 bits
  pins[EMUL_LED_GPIO] = pins[VOL_LED_GPIO] = true;
  leds_init();
  CHECK(!pins[EMUL_LED_GPIO] && !pins[VOL_LED_GPIO]);
  leds_set(LED_EMUL, true);
  CHECK(pins[EMUL_LED_GPIO] && !pins[VOL_LED_GPIO]);

  // A flash: on at once, and off 25 ms after.
  leds_activityPulse(LED_VOL);
  CHECK(pins[VOL_LED_GPIO]);
  CHECK_EQ(litFor(100), 249);
  // Another before the end makes it longer, and writes nothing.
  leds_activityPulse(LED_VOL);
  CHECK_EQ(litFor(20), 200);
  const uint32_t before = writes;
  leds_activityPulse(LED_VOL);
  CHECK_EQ(writes, before);
  CHECK_EQ(litFor(100), 249);

  // A count: as many blinks, 200 ms each, and it stays dark.
  leds_startCountSequence(LED_VOL, 2);
  CHECK(pins[VOL_LED_GPIO]);
  CHECK(litFor(199) == 1990U && litFor(2) <= 11U);
  CHECK_EQ(litFor(198), 0);
  CHECK(litFor(202) >= 1990U);
  CHECK_EQ(litFor(1000), 0);
  // A flash waits for no one: during a count it is not seen.
  leds_startCountSequence(LED_VOL, 1);
  leds_activityPulse(LED_VOL);
  CHECK(litFor(1000) >= 1990U);
  leds_startCountSequence(LED_VOL, 0);
  CHECK(!pins[VOL_LED_GPIO]);

  // Set ends either of them.
  leds_startCountSequence(LED_VOL, 3);
  leds_set(LED_VOL, false);
  CHECK_EQ(litFor(2000), 0);
  leds_activityPulse(LED_VOL);
  leds_set(LED_VOL, true);
  CHECK_EQ(litFor(100), 1000);

  // The other LED never noticed, and there is no third one.
  CHECK(pins[EMUL_LED_GPIO]);
  const uint32_t all = writes;
  leds_set(LED_COUNT, true);
  leds_activityPulse(LED_COUNT);
  leds_startCountSequence(LED_COUNT, 1);
  CHECK_EQ(writes, all);
  TEST_END();
}
