/* The SDK's hardware/pio.h for the host tests: a state machine's queue, two
 * functions of the test's. */
#ifndef HOST_HARDWARE_PIO_H
#define HOST_HARDWARE_PIO_H

#include <stdbool.h>
#include <stdint.h>

#include "pico.h"

typedef unsigned int uint;
typedef int PIO;
#define pio2 2
bool pio_sm_is_rx_fifo_empty(PIO pio, uint machine);
uint32_t pio_sm_get(PIO pio, uint machine);

#endif
