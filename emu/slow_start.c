/**
 * File: slow_start.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: channel.c in a build that must pass tests/emu/app_test.py: the
 * channel starts when the 2600 has asked already, and lost its command, as after
 * a slow start of the app's; and the build ID is longer than the demo's line.
 */

#include "build_id.h"
#include "pico/stdlib.h"
#undef RELEASE_BUILD_ID
#define RELEASE_BUILD_ID "0123456789abcdefghijklmnopqrstuvwxyzAB"

#define SLOW_MS 450

#define channel_start startNow
#include "../rp/src/channel.c"
#undef channel_start

bool channel_start(RomemulEntry* window, uint32_t banks, bool core1);
bool channel_start(RomemulEntry* window, uint32_t banks, bool core1) {
  sleep_ms(SLOW_MS);
  return startNow(window, banks, core1);
}
