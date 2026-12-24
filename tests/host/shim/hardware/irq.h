/* The SDK's hardware/irq.h for the host tests. */
#ifndef HOST_HARDWARE_IRQ_H
#define HOST_HARDWARE_IRQ_H

#include <stdbool.h>
#include <stdint.h>

#define IO_IRQ_BANK0 21U
void irq_set_enabled(uint32_t irq, bool enabled);

#endif
