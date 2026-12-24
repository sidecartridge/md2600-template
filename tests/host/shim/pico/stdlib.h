/* The SDK's pico/stdlib.h for the host tests: the timer and a turn of a
 * waiting loop, which each test gives. */
#ifndef HOST_PICO_STDLIB_H
#define HOST_PICO_STDLIB_H

#include <stdbool.h>
#include <stdint.h>

#include "pico.h"

uint32_t time_us_32(void);
void tight_loop_contents(void);

#endif
