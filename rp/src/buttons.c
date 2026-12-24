/**
 * File: buttons.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2024-2026 - GOODDATA LABS SL
 * Description: The board's three buttons (see buttons.h). The state machine
 * is md-microfirmware-template's select.c (cd3f930), its static state made a
 * struct per button; its reset callbacks are a press callback here.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/buttons.c at commit fb74bc6 (v0.1.4), unchanged.
 */

#include "include/buttons.h"

#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "include/debug.h"
#include "pico/stdlib.h"

#define US_PER_MS 1000U
#define DEBOUNCE_US ((uint32_t)BUTTONS_DEBOUNCE_MS * US_PER_MS)
#define LONG_US ((uint32_t)BUTTONS_LONG_MS * US_PER_MS)

volatile ButtonsState vcsromButtons;

static buttons_callback_t pressCallback = NULL;

// A button's edge history (written by the interrupt) and debounced state
// (owned by buttons_poll()), as select.c keeps them for SELECT. The edge
// history lets the poll see a press that started and ended while its core
// was busy. Times are time_us_32() values.
typedef struct {
  volatile bool edgeSeen;
  volatile uint32_t lastEdgeUs;
  volatile bool riseSeen;
  volatile uint32_t riseUs;  // first rise of a candidate press
  volatile bool fallSeen;
  volatile uint32_t fallUs;  // last fall after that rise
  bool lastLevel;
  uint32_t lastLevelChangeUs;
  bool pressed;
  bool longPressHandled;
  uint32_t pressStartUs;
} Button;

static Button buttons[BUTTON_COUNT];
static const uint32_t buttonGpios[BUTTON_COUNT] = {SELECT_GPIO, SELECT_UP_GPIO,
                                                   SELECT_DOWN_GPIO};

static void __not_in_flash_func(buttonsIrq)(void) {
  const uint32_t now = time_us_32();
  for (uint32_t i = 0; i < BUTTON_COUNT; i++) {
    const uint32_t pin = buttonGpios[i];
    const uint32_t events = gpio_get_irq_event_mask(pin) &
                            (GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL);
    if (events == 0) continue;
    gpio_acknowledge_irq(pin, events);
    Button* button = &buttons[i];
    vcsromButtons.button[i].edges++;
    button->edgeSeen = true;
    button->lastEdgeUs = now;
    if ((events & GPIO_IRQ_EDGE_RISE) != 0U && !button->riseSeen) {
      button->riseSeen = true;
      button->riseUs = now;
    }
    if ((events & GPIO_IRQ_EDGE_FALL) != 0U && button->riseSeen) {
      button->fallSeen = true;
      button->fallUs = now;
    }
  }
}

static void clearPressHistory(Button* button) {
  const uint32_t ints = save_and_disable_interrupts();
  button->riseSeen = false;
  button->fallSeen = false;
  restore_interrupts(ints);
}

static void report(uint32_t index, bool longPress) {
  if (longPress) {
    vcsromButtons.button[index].longPresses++;
  } else {
    vcsromButtons.button[index].shortPresses++;
  }
  DPRINTF("button %lu: %s press\n", (unsigned long)index,
          longPress ? "long" : "short");
  if (pressCallback != NULL) pressCallback(index, longPress);
}

void buttons_init(buttons_callback_t callback) {
  pressCallback = callback;
  uint64_t mask = 0;
  for (uint32_t i = 0; i < BUTTON_COUNT; i++) mask |= 1ULL << buttonGpios[i];
  // A raw handler, so the radio driver's own GPIO interrupt is not replaced;
  // installed before any pin's interrupt is enabled (the SDK asserts it).
  gpio_add_raw_irq_handler_masked64(mask, buttonsIrq);
  for (uint32_t i = 0; i < BUTTON_COUNT; i++) {
    const uint32_t pin = buttonGpios[i];
    vcsromButtons.button[i].gpio = pin;
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_set_pulls(pin, false, true);  // to 3V3 when pressed
    gpio_set_irq_enabled(pin, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);
  }
  irq_set_enabled(IO_IRQ_BANK0, true);
}

static void pollOne(uint32_t index, uint32_t now) {
  Button* button = &buttons[index];
  const bool level = gpio_get(buttonGpios[index]) != 0;

  const uint32_t ints = save_and_disable_interrupts();
  const bool anyEdge = button->edgeSeen;
  const uint32_t lastEdge = button->lastEdgeUs;
  const bool rose = button->riseSeen;
  const uint32_t rise = button->riseUs;
  const bool fell = button->fallSeen;
  const uint32_t fall = button->fallUs;
  restore_interrupts(ints);

  if (level != button->lastLevel) {
    button->lastLevel = level;
    button->lastLevelChangeUs = now;
  }
  const bool settled = (now - button->lastLevelChangeUs) >= DEBOUNCE_US &&
                       (!anyEdge || (now - lastEdge) >= DEBOUNCE_US);

  if (!button->pressed) {
    if (!settled) return;
    if (level) {
      button->pressed = true;
      button->longPressHandled = false;
      button->pressStartUs = rose ? rise : button->lastLevelChangeUs;
      clearPressHistory(button);
      vcsromButtons.button[index].level = 1;
      return;
    }
    // Released and stable: a whole press may have happened since the last
    // call. Shorter than the debounce window, it was a bounce.
    if (rose && fell && (fall - rise) >= DEBOUNCE_US) {
      clearPressHistory(button);
      vcsromButtons.button[index].busyPresses++;
      report(index, (fall - rise) >= LONG_US);
      return;
    }
    if (rose) clearPressHistory(button);
    return;
  }

  if (!button->longPressHandled && (now - button->pressStartUs) >= LONG_US) {
    button->longPressHandled = true;
    report(index, true);
    return;
  }

  if (level || !settled) return;

  button->pressed = false;
  vcsromButtons.button[index].level = 0;
  clearPressHistory(button);
  if (!button->longPressHandled) report(index, false);
}

void buttons_poll(void) {
  const uint32_t now = time_us_32();
  for (uint32_t i = 0; i < BUTTON_COUNT; i++) pollOne(i, now);
}
