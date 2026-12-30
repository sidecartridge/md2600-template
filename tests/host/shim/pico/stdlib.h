/* The SDK's pico/stdlib.h for the host tests: the timer, a wait and a turn
 * of a waiting loop, which each test gives. */
#ifndef HOST_PICO_STDLIB_H
#define HOST_PICO_STDLIB_H

#include <stdbool.h>
#include <stdint.h>

#include "pico.h"

uint32_t time_us_32(void);
void busy_wait_us(uint64_t us);
void tight_loop_contents(void);

// The SDK's moments, on the test's time_us_64().
typedef uint64_t absolute_time_t;
uint64_t time_us_64(void);
static inline absolute_time_t get_absolute_time(void) { return time_us_64(); }
static inline absolute_time_t make_timeout_time_us(uint64_t us) {
  return time_us_64() + us;
}
static inline absolute_time_t make_timeout_time_ms(uint32_t ms) {
  return time_us_64() + (ms * 1000ULL);
}
static inline bool time_reached(absolute_time_t t) { return time_us_64() >= t; }
static inline int64_t absolute_time_diff_us(absolute_time_t from,
                                            absolute_time_t to) {
  return (int64_t)(to - from);
}

#endif
