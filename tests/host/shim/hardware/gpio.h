/* The SDK's hardware/gpio.h for the host tests: what rp/src/buttons.c,
 * select.c, poweron.c and leds.c call, each a function of the test's. */
#ifndef HOST_HARDWARE_GPIO_H
#define HOST_HARDWARE_GPIO_H

#include <stdbool.h>
#include <stdint.h>

#include "pico.h"

#define GPIO_IN false
#define GPIO_OUT true
#define GPIO_IRQ_EDGE_FALL 0x4U
#define GPIO_IRQ_EDGE_RISE 0x8U

bool gpio_get(uint32_t pin);
void gpio_put(uint32_t pin, bool value);
void gpio_init(uint32_t pin);
void gpio_set_dir(uint32_t pin, bool out);
void gpio_pull_down(uint32_t pin);
void gpio_set_pulls(uint32_t pin, bool up, bool down);
uint32_t gpio_get_irq_event_mask(uint32_t pin);
void gpio_acknowledge_irq(uint32_t pin, uint32_t events);
void gpio_set_irq_enabled(uint32_t pin, uint32_t events, bool enabled);
void gpio_add_raw_irq_handler_masked64(uint64_t pins, void (*handler)(void));

#endif
