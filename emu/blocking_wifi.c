/**
 * File: blocking_wifi.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A build whose radio waits for the join, as the SDK's examples
 * do. Its check must fail: the main loop is away and frames are lost.
 */

#include "pico/cyw43_arch.h"

#define cyw43_arch_wifi_connect_async(name, password, auth) \
  cyw43_arch_wifi_connect_timeout_ms(name, password, auth, 30000)
#include "../rp/src/wifi.c"
