/**
 * File: setswap.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Two sets of finished pages between the cores, for a screen that
 * core 0 writes and core 1 copies under the 6507 (text.c, bitmap.c): core 0
 * writes the set that is not on the TV and publishes it, core 1 takes the last
 * one published and says so until it has done with it. No lock: each word has
 * one writer.
 */

#ifndef SETSWAP_H
#define SETSWAP_H

#include <stdint.h>

#include "hardware/sync.h"
#include "pico/stdlib.h"

#define SETSWAP_SETS 2U
#define SETSWAP_NONE UINT32_MAX
#define SETSWAP_STOPPED_US 50000U  // two frames and a half of PAL

typedef struct {
  volatile uint32_t published;  // the set to show: core 0's word
  volatile uint32_t taken;      // the one in use: core 1's
} SetSwap;

#define SETSWAP_INIT {SETSWAP_NONE, SETSWAP_NONE}

// Core 1's: the set to show, SETSWAP_NONE before the first. Core 0 keeps away
// from it until setswap_release().
static __force_inline uint32_t setswap_take(SetSwap* swap) {
  // Say which set, then look again: core 0 may have published the other one
  // meanwhile, and be writing this.
  uint32_t set = SETSWAP_NONE;
  do {
    set = swap->published;
    if (set == SETSWAP_NONE) break;
    swap->taken = set;
    __dmb();
  } while (swap->published != set);
  return set;
}

static __force_inline void setswap_release(SetSwap* swap) {
  __dmb();
  swap->taken = SETSWAP_NONE;
}

// Core 0's: the set to write in. It waits when core 1 still has it, but not for
// a 6507 that stopped in the middle of a frame: that one runs none of it.
static inline uint32_t setswap_free(const SetSwap* swap) {
  const uint32_t start = time_us_32();
  const uint32_t set = swap->published == 0U ? 1U : 0U;
  while (swap->taken == set && time_us_32() - start < SETSWAP_STOPPED_US) {
    tight_loop_contents();
  }
  return set;
}

static inline void setswap_publish(SetSwap* swap, uint32_t set) {
  __dmb();
  swap->published = set;
  __dmb();
}

// Whole words, `bytes` rounded up: what core 1 copies with.
static __force_inline void setswap_copy(volatile void* dest,
                                        const volatile void* from,
                                        uint32_t bytes) {
  volatile uint32_t* out = (volatile uint32_t*)dest;
  const volatile uint32_t* in = (const volatile uint32_t*)from;
  const uint32_t words = (bytes + sizeof(uint32_t) - 1U) / sizeof(uint32_t);
  for (uint32_t i = 0; i < words; i++) out[i] = in[i];
}

#endif  // SETSWAP_H
