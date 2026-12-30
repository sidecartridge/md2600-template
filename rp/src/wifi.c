/**
 * File: wifi.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The radio, from the main loop (see wifi.h).
 */

#include "include/wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/flash.h"
#include "include/cyw43_shared_firmware.h"
#include "include/poweron.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/netif.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#define JOIN_TIMEOUT_MS 30000U  // Booster's
#define RETRY_MS 10000U
#define SIGNAL_MS 2000U
#define US_PER_MS 1000

volatile WifiStats vcsromWifi;

static absolute_time_t joinBegan;
static absolute_time_t joinEnds;  // or, once it failed, when it is tried again
static absolute_time_t nextSignal;

static const char* setting(const char* key) {
  const char* const value = poweronSettingValue(key);
  return value != NULL ? value : "";
}

const char* wifi_name(void) { return setting("WIFI_SSID"); }

const char* wifi_says(WifiState state) {
  static const char* const states[] = {
      [WIFI_OFF] = "Starting the radio",
      [WIFI_NO_FIRMWARE] = "No firmware: install Booster",
      [WIFI_NO_RADIO] = "The radio does not start",
      [WIFI_NOT_SET_UP] = "No network: set it up in Booster",
      [WIFI_JOINING] = "Joining",
      [WIFI_JOINED] = "Joined",
      [WIFI_NOT_FOUND] = "Not found: trying again",
      [WIFI_BAD_PASSWORD] = "Wrong password: trying again",
      [WIFI_FAILED] = "It failed: trying again",
      [WIFI_NO_ANSWER] = "No answer: trying again"};
  return states[state];
}

// Booster's WIFI_AUTH: 0 open, 1-2 WPA, 3-5 WPA2, 6-8 WPA2 mixed.
static uint32_t authentication(void) {
  static const uint32_t codes[] = {
      CYW43_AUTH_OPEN,           CYW43_AUTH_WPA_TKIP_PSK,
      CYW43_AUTH_WPA_TKIP_PSK,   CYW43_AUTH_WPA2_AES_PSK,
      CYW43_AUTH_WPA2_AES_PSK,   CYW43_AUTH_WPA2_AES_PSK,
      CYW43_AUTH_WPA2_MIXED_PSK, CYW43_AUTH_WPA2_MIXED_PSK,
      CYW43_AUTH_WPA2_MIXED_PSK};
  const unsigned long code = strtoul(setting("WIFI_AUTH"), NULL, 10);
  return code < count_of(codes) ? codes[code] : CYW43_AUTH_OPEN;
}

static void join(void) {
  const char* const password = setting("WIFI_PASSWORD");
  joinBegan = get_absolute_time();
  joinEnds = make_timeout_time_ms(JOIN_TIMEOUT_MS);
  vcsromWifi.joins++;
  vcsromWifi.state = WIFI_JOINING;
  if (cyw43_arch_wifi_connect_async(wifi_name(),
                                    password[0] != '\0' ? password : NULL,
                                    authentication()) != 0) {
    vcsromWifi.state = WIFI_FAILED;
    joinEnds = make_timeout_time_ms(RETRY_MS);
  }
}

// One, or two with a comma between them.
static void nameServers(void) {
  const char* text = setting("WIFI_DNS");
  for (uint8_t i = 0; i < DNS_MAX_SERVERS; i++) {
    char one[IP4ADDR_STRLEN_MAX];
    ip_addr_t server;
    text += strspn(text, ", ");
    const size_t length = strcspn(text, ", ");
    (void)snprintf(one, sizeof(one), "%.*s", (int)length, text);
    if (ipaddr_aton(one, &server) != 0) dns_setserver(i, &server);
    text += length;
  }
}

// The address that the player gave in Booster, in place of DHCP's.
static void fixedAddress(struct netif* station) {
  ip4_addr_t address;
  ip4_addr_t mask;
  ip4_addr_t gateway;
  const char first = setting("WIFI_DHCP")[0];
  if ((first != 'f' && first != 'F') ||
      ip4addr_aton(setting("WIFI_IP"), &address) == 0 ||
      ip4addr_aton(setting("WIFI_NETMASK"), &mask) == 0 ||
      ip4addr_aton(setting("WIFI_GATEWAY"), &gateway) == 0) {
    return;
  }
  dhcp_stop(station);
  netif_set_addr(station, &address, &mask, &gateway);
  nameServers();
}

static uint32_t country(void) {
  const char* const code = setting("WIFI_COUNTRY");
  return strlen(code) == 2U && strcmp(code, "XX") != 0
             ? CYW43_COUNTRY(code[0], code[1], 0)
             : CYW43_COUNTRY_WORLDWIDE;
}

// Booster's WIFI_POWER: 1 and 3 save power between packets, 2 even more, and
// the rest never. The driver's own start saves it.
static uint32_t powerSaving(void) {
  const char mode = setting("WIFI_POWER")[0];
  if (mode == '1' || mode == '3') return CYW43_PERFORMANCE_PM;
  return mode == '2' ? CYW43_AGGRESSIVE_PM : CYW43_NONE_PM;
}

void wifi_start(void) {
  if (vcsromWifi.state != WIFI_OFF) return;
  if (!cyw43SharedFirmwarePresent()) {
    vcsromWifi.state = WIFI_NO_FIRMWARE;
    return;
  }
  if (wifi_name()[0] == '\0') {
    vcsromWifi.state = WIFI_NOT_SET_UP;
    return;
  }
  const uint32_t began = time_us_32();
  struct netif* const station = &cyw43_state.netif[CYW43_ITF_STA];
  const bool ready = cyw43_arch_init_with_country(country()) == 0;
  // The chip takes its firmware here, and the SDK does not say when it fails:
  // the interface is then not up.
  if (ready) cyw43_arch_enable_sta_mode();
  vcsromWifi.startUs = time_us_32() - began;
  if (!ready || !netif_is_up(station)) {
    vcsromWifi.state = WIFI_NO_RADIO;
    return;
  }
  (void)cyw43_wifi_pm(&cyw43_state, powerSaving());
  const char* const host = setting("HOSTNAME");
  if (host[0] != '\0') netif_set_hostname(station, host);
  fixedAddress(station);
  join();
}

static void ended(WifiState state) {
  if (vcsromWifi.state != (uint32_t)WIFI_JOINING) return;
  vcsromWifi.state = state;
  joinEnds = make_timeout_time_ms(RETRY_MS);
}

static void readSignal(void) {
  if (!time_reached(nextSignal)) return;
  nextSignal = make_timeout_time_ms(SIGNAL_MS);
  int32_t signal = 0;
  if (cyw43_wifi_get_rssi(&cyw43_state, &signal) == 0) {
    vcsromWifi.signal = signal;
  }
}

static void look(void) {
  const int link = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
  if (link == CYW43_LINK_UP) {
    if (vcsromWifi.state != (uint32_t)WIFI_JOINED) {
      vcsromWifi.joinMs =
          (uint32_t)(absolute_time_diff_us(joinBegan, get_absolute_time()) /
                     US_PER_MS);
      vcsromWifi.state = WIFI_JOINED;
      nextSignal = get_absolute_time();
    }
    vcsromWifi.address =
        netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA])->addr;
    readSignal();
    return;
  }
  vcsromWifi.address = 0;
  vcsromWifi.signal = 0;
  if (vcsromWifi.state == (uint32_t)WIFI_JOINED) {
    // The network went away: the same as a join that begins.
    vcsromWifi.state = WIFI_JOINING;
    joinBegan = get_absolute_time();
    joinEnds = make_timeout_time_ms(JOIN_TIMEOUT_MS);
  }
  if (link == CYW43_LINK_NONET) ended(WIFI_NOT_FOUND);
  if (link == CYW43_LINK_BADAUTH) ended(WIFI_BAD_PASSWORD);
  if (link == CYW43_LINK_FAIL) ended(WIFI_FAILED);
  if (!time_reached(joinEnds)) return;
  if (vcsromWifi.state == (uint32_t)WIFI_JOINING) {
    ended(WIFI_NO_ANSWER);
  } else {
    (void)cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    join();
  }
}

WifiState wifi_poll(void) {
  if (vcsromWifi.state >= (uint32_t)WIFI_JOINING) {
    const uint32_t began = time_us_32();
    cyw43_arch_poll();
    look();
    const uint32_t took = time_us_32() - began;
    if (took > vcsromWifi.pollMaxUs) vcsromWifi.pollMaxUs = took;
  }
  return (WifiState)vcsromWifi.state;
}
