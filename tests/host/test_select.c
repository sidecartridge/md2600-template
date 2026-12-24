// units: rp/src/buttons.c rp/src/select.c rp/src/factoryreset.c
// defines: -DBUTTONS_LONG_MS=10000
// What SELECT asks for, from presses on simulated pins and a simulated clock,
// the main loop at its pace or away; and what the factory reset erases.
#include <stdbool.h>
#include <stddef.h>

#include "hardware/flash.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "include/factoryreset.h"
#include "include/select.h"
#include "test.h"

#define MS 1000U
#define SECOND (1000U * MS)
#define PIN(which) (vcsromButtons.button[which].gpio)

static uint32_t now = 4294000000U;  // the clock wraps during the tests
static bool level[64];
static uint32_t events[64];
static bool pulledDown[64];
static void (*handler)(void);
static bool masked;

uint32_t time_us_32(void) { return now; }
bool gpio_get(uint32_t pin) { return level[pin]; }
void gpio_init(uint32_t pin) { (void)pin; }
void gpio_set_dir(uint32_t pin, bool out) {
  (void)pin;
  CHECK(!out);
}
void gpio_set_pulls(uint32_t pin, bool up, bool down) {
  pulledDown[pin] = down && !up;
}
uint32_t gpio_get_irq_event_mask(uint32_t pin) { return events[pin]; }
void gpio_acknowledge_irq(uint32_t pin, uint32_t seen) { events[pin] &= ~seen; }
void gpio_set_irq_enabled(uint32_t pin, uint32_t mask, bool enabled) {
  CHECK(enabled && mask == (GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL));
  events[pin] = 0;  // the SDK clears the stale ones
}
void gpio_add_raw_irq_handler_masked64(uint64_t pins, void (*handle)(void)) {
  CHECK(pins == ((1ULL << SELECT_GPIO) | (1ULL << SELECT_UP_GPIO) |
                 (1ULL << SELECT_DOWN_GPIO)));
  handler = handle;
}
void irq_set_enabled(uint32_t irq, bool enabled) {
  CHECK(irq == IO_IRQ_BANK0 && enabled);
}
uint32_t save_and_disable_interrupts(void) {
  const uint32_t before = masked ? 1U : 0U;
  masked = true;
  return before;
}
void restore_interrupts(uint32_t status) { masked = status != 0U; }

static uint32_t erasedAt, erasedBytes, erases;
static bool erasedMasked;
void flash_range_erase(uint32_t offset, size_t bytes) {
  erasedAt = offset;
  erasedBytes = (uint32_t)bytes;
  erasedMasked = masked;
  erases++;
}

static uint32_t others, lastOther;
static bool lastOtherLong;
static void onOther(uint32_t button, bool longPress) {
  others++;
  lastOther = button;
  lastOtherLong = longPress;
}

static void set(uint32_t button, bool down) {
  const uint32_t pin = PIN(button);
  if (level[pin] == down) return;
  level[pin] = down;
  events[pin] |= down ? GPIO_IRQ_EDGE_RISE : GPIO_IRQ_EDGE_FALL;
  if (handler != NULL) handler();
}

static uint32_t ups, resets;
// The main loop polls every 0.5 ms for `us`.
static void loop(uint32_t us) {
  for (uint32_t t = 0; t < us; t += MS / 2U) {
    now += MS / 2U;
    const uint32_t ask = select_poll();
    if (ask == SELECT_ASK_UP) ups++;
    if (ask == SELECT_ASK_RESET) resets++;
  }
}
static void away(uint32_t us) { now += us; }

// Held `us` with the loop polling, then released.
static void press(uint32_t button, uint32_t us) {
  set(button, true);
  loop(us);
  set(button, false);
  loop(100U * MS);
}

// What was asked since the last call: `up` and `reset` times.
#define ASKED(up, reset)     \
  do {                       \
    CHECK_EQ(ups, up);       \
    CHECK_EQ(resets, reset); \
    ups = resets = 0;        \
  } while (0)

// The console's SELECT in every other input's company, 0 pressed.
#define CONSOLE_UP 0xFFU
#define CONSOLE_DOWN 0xFDU
#define CONSOLE_RESET 0xFEU

static void checkConsole(void) {
  // Down at the start: ignored until released, however often it is seen.
  select_console(CONSOLE_DOWN);
  select_console(CONSOLE_DOWN);
  loop(MS);
  ASKED(0, 0);
  select_console(CONSOLE_UP);
  loop(MS);
  ASKED(0, 0);
  // A press asks when it is released, once, however long it was.
  for (int i = 0; i < 1000; i++) {
    select_console(CONSOLE_DOWN);
    loop(20U * MS);
  }
  ASKED(0, 0);
  select_console(CONSOLE_UP);
  select_console(CONSOLE_UP);
  loop(MS);
  ASKED(1, 0);
  // RESET is the program's.
  select_console(CONSOLE_RESET);
  select_console(CONSOLE_UP);
  loop(MS);
  ASKED(0, 0);
}

int main(void) {
  // Each button on its own pin.
  buttons_init(NULL);
  CHECK_EQ(PIN(BUTTON_SELECT), SELECT_GPIO);
  CHECK_EQ(PIN(BUTTON_UP), SELECT_UP_GPIO);
  CHECK_EQ(PIN(BUTTON_DOWN), SELECT_DOWN_GPIO);

  // SELECT is down before the app watches, after the power-on check: ignored
  // when it is released, and the next press is one.
  level[SELECT_GPIO] = true;
  select_start(onOther);
  CHECK(pulledDown[SELECT_GPIO] && pulledDown[SELECT_UP_GPIO] &&
        pulledDown[SELECT_DOWN_GPIO]);
  loop(SECOND);
  set(BUTTON_SELECT, false);
  loop(100U * MS);
  ASKED(0, 0);
  press(BUTTON_SELECT, 100U * MS);
  ASKED(1, 0);

  // Down since before, and held past 10 s: no reset, and nothing at its
  // release.
  level[SELECT_GPIO] = true;
  select_start(onOther);
  loop(12U * SECOND);
  set(BUTTON_SELECT, false);
  loop(100U * MS);
  ASKED(0, 0);
  press(BUTTON_SELECT, 100U * MS);
  ASKED(1, 0);

  // Down since before and released before it settled: the next press counts.
  level[SELECT_GPIO] = true;
  select_start(onOther);
  loop(5U * MS);
  set(BUTTON_SELECT, false);
  loop(100U * MS);
  ASKED(0, 0);
  press(BUTTON_SELECT, 100U * MS);
  ASKED(1, 0);

  // Down since before, a bounce, and still held past 10 s: no reset.
  level[SELECT_GPIO] = true;
  select_start(onOther);
  loop(5U * MS);
  set(BUTTON_SELECT, false);
  loop(MS);
  set(BUTTON_SELECT, true);
  loop(12U * SECOND);
  set(BUTTON_SELECT, false);
  loop(100U * MS);
  ASKED(0, 0);

  // Nothing is asked while it is down, and once when it is released.
  set(BUTTON_SELECT, true);
  loop(SECOND);
  ASKED(0, 0);
  set(BUTTON_SELECT, false);
  loop(SECOND);
  ASKED(1, 0);

  // A bounce is no press.
  press(BUTTON_SELECT, 10U * MS);
  ASKED(0, 0);

  // Under 10 s: one level up. At 10 s: the reset, still down, and nothing
  // more at the release.
  press(BUTTON_SELECT, (10U * SECOND) - (50U * MS));
  ASKED(1, 0);
  set(BUTTON_SELECT, true);
  loop((10U * SECOND) - (50U * MS));
  ASKED(0, 0);
  loop(100U * MS);
  ASKED(0, 1);
  loop(12U * SECOND);
  set(BUTTON_SELECT, false);
  loop(100U * MS);
  ASKED(0, 0);

  // A whole press while the loop was away.
  set(BUTTON_SELECT, true);
  away(200U * MS);
  set(BUTTON_SELECT, false);
  away(200U * MS);
  loop(100U * MS);
  ASKED(1, 0);

  // A short press the loop saw begin, and then the loop away for longer than
  // 10 s: never a reset. Nor a long one that ended meanwhile.
  set(BUTTON_SELECT, true);
  loop(100U * MS);
  away(100U * MS);
  set(BUTTON_SELECT, false);
  away(11U * SECOND);
  loop(100U * MS);
  ASKED(1, 0);
  set(BUTTON_SELECT, true);
  away(11U * SECOND);
  set(BUTTON_SELECT, false);
  away(100U * MS);
  loop(100U * MS);
  ASKED(1, 0);

  // UP and DOWN are the app's, and ask nothing.
  others = 0;
  press(BUTTON_UP, 100U * MS);
  CHECK(others == 1 && lastOther == BUTTON_UP && !lastOtherLong);
  press(BUTTON_DOWN, 11U * SECOND);
  CHECK(others == 2 && lastOther == BUTTON_DOWN && lastOtherLong);
  ASKED(0, 0);
  select_start(NULL);
  press(BUTTON_UP, 100U * MS);
  CHECK_EQ(others, 2);
  CHECK_EQ(vcsromButtons.button[BUTTON_UP].shortPresses, 2);

  // As a press, written over SWD.
  vcsromSelectAsk = SELECT_ASK_RESET;
  loop(MS);
  ASKED(0, 1);

  // The erase: the global settings' sector alone, with interrupts off.
  CHECK_EQ(erases, 0);
  factoryreset_eraseSettings();
  CHECK_EQ(erases, 1);
  CHECK_EQ(erasedAt, 0xFFF000);
  CHECK_EQ(erasedBytes, 4096);
  CHECK(erasedMasked && !masked);
  checkConsole();

  TEST_END();
}
