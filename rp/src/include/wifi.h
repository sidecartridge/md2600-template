/**
 * File: wifi.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The network that Booster was set up with, joined from the main
 * loop: nothing here waits for the join. After it, lwIP is the app's. The
 * radio's firmware is Booster's copy in flash (cyw43_shared_firmware.h).
 *
 *   wifi_start();                      // once, from the entry's poll
 *   if (wifi_poll() == WIFI_JOINED) ...  // on every turn from then on
 *
 * The page: docs/radio.md.
 */

#ifndef WIFI_H
#define WIFI_H

#include <stdint.h>

typedef enum {
  WIFI_OFF = 0,
  WIFI_NO_FIRMWARE,  // none in flash: a board with no Booster 3
  WIFI_NO_RADIO,     // the chip did not start
  WIFI_NOT_SET_UP,   // Booster has no network's name
  WIFI_JOINING,
  WIFI_JOINED,        // with an address
  WIFI_NOT_FOUND,     // the last join's end, and the ones below; it is tried
  WIFI_BAD_PASSWORD,  // again after a while
  WIFI_FAILED,
  WIFI_NO_ANSWER,  // in half a minute, or no address
} WifiState;

// Read over SWD. Never the password.
typedef struct {
  uint32_t state;    // WifiState
  uint32_t joins;    // tried
  uint32_t startUs;  // the chip's start, the long wait
  uint32_t joinMs;   // the last join's, up to the address
  uint32_t pollMaxUs;
  uint32_t address;  // IPv4, as lwIP has it, 0 with none
  int32_t signal;    // dBm, asked every two seconds, 0 with none
} WifiStats;
extern volatile WifiStats vcsromWifi;

// Start the radio and the first join: a second, during which the main loop is
// away. Once; what it could not do is the state.
void wifi_start(void);

// The radio's and lwIP's work, and the state. On every turn of the main loop:
// lwIP's callbacks run from here, and nowhere else. A join that is tried again,
// and the signal, wait some milliseconds for the chip.
WifiState wifi_poll(void);

// The state in a few words, for the TV.
const char* wifi_says(WifiState state);

// The network's name in Booster's settings, "" with none.
const char* wifi_name(void);

#endif  // WIFI_H
