/**
 * File: blocking_fetch.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The network's demos (local_net.c) in a build that waits for the
 * whole file. Its check must fail: the main loop is away and frames are lost.
 */

#include <stdbool.h>
#include <stdint.h>

#include "../rp/src/include/fetch.h"
#include "pico/cyw43_arch.h"

static bool fetchAndWait(const char* url, void* buffer, uint32_t size) {
  if (!fetch_start(url, buffer, size)) return false;
  while (fetch_poll() == FETCH_GOING) cyw43_arch_poll();
  return true;
}
#define fetch_start fetchAndWait
#include "local_net.c"
