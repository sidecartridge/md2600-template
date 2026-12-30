// units:
// The join from the main loop, with a radio that answers what the test says:
// what the emulator's cannot, a network that goes away among them.
#include <stdio.h>
#include <string.h>

#include "test.h"

// Booster's header reads flash where it is: here the test answers for it.
#define CYW43_SHARED_FIRMWARE_H
#include <stdbool.h>
static bool firmware = true;
static bool cyw43SharedFirmwarePresent(void) { return firmware; }

#include "wifi.c"

static uint64_t now = 1000;
uint64_t time_us_64(void) { return now; }
uint32_t time_us_32(void) { return (uint32_t)now; }

static const char *settings[13][2];
const char *poweronSettingValue(const char *key) {
  for (int i = 0; i < 13 && settings[i][0] != NULL; i++) {
    if (strcmp(settings[i][0], key) == 0) return settings[i][1];
  }
  return NULL;
}
static void set(const char *key, const char *value) {
  int i = 0;
  while (settings[i][0] != NULL && strcmp(settings[i][0], key) != 0) i++;
  settings[i][0] = key;
  settings[i][1] = value;
}

cyw43_t cyw43_state;
static int chipFails;
static bool firmwareFails;
static uint32_t inCountry;
static int joins;
static int joinFails;
static int leaves;
static int polls;
static int signals;
static int link = CYW43_LINK_DOWN;
static char joined[40];
static char with[70];
static uint32_t by;
static int dhcpStops;
static uint32_t names[2];
static uint32_t power;

int cyw43_arch_init_with_country(uint32_t code) {
  inCountry = code;
  now += 1000;
  return chipFails;
}
void cyw43_arch_enable_sta_mode(void) {
  now += 800000;
  cyw43_state.netif[CYW43_ITF_STA].up = !firmwareFails;
}
int cyw43_arch_wifi_connect_async(const char *name, const char *password, uint32_t code) {
  joins++;
  (void)snprintf(joined, sizeof(joined), "%s", name);
  (void)snprintf(with, sizeof(with), "%s", password != NULL ? password : "(none)");
  by = code;
  link = CYW43_LINK_JOIN;
  return joinFails;
}
void cyw43_arch_poll(void) { polls++; }
int cyw43_tcpip_link_status(cyw43_t *self, int which) {
  (void)self;
  (void)which;
  return link;
}
int cyw43_wifi_leave(cyw43_t *self, int which) {
  (void)self;
  (void)which;
  leaves++;
  return 0;
}
int cyw43_wifi_get_rssi(cyw43_t *self, int32_t *signal) {
  (void)self;
  *signal = -60 - signals++;
  return 0;
}
int ip4addr_aton(const char *text, ip4_addr_t *address) {
  unsigned a = 0;
  unsigned b = 0;
  unsigned c = 0;
  unsigned d = 0;
  char more = 0;  // as lwIP's, which takes nothing after it
  if (sscanf(text, "%u.%u.%u.%u%c", &a, &b, &c, &d, &more) != 4) return 0;
  address->addr = a | (b << 8) | (c << 16) | (d << 24);
  return 1;
}
void netif_set_addr(struct netif *n, const ip4_addr_t *address, const ip4_addr_t *mask,
                    const ip4_addr_t *gateway) {
  n->ip_addr = *address;
  CHECK_EQ(mask->addr, 0x00FFFFFF);
  CHECK_EQ(gateway->addr, 0x0100000A);
}
void dhcp_stop(struct netif *n) {
  (void)n;
  dhcpStops++;
}
void dns_setserver(uint8_t number, const ip_addr_t *server) {
  CHECK(number < 2);
  names[number] = server->addr;
}
int cyw43_wifi_pm(cyw43_t *self, uint32_t mode) {
  CHECK(self->netif[CYW43_ITF_STA].up);  // the driver's start sets its own
  power = mode;
  return 0;
}

static void after(uint32_t ms) { now += ms * 1000ULL; }

// A board just switched on, with the settings so far.
static void boot(void) {
  memset((void *)&vcsromWifi, 0, sizeof(vcsromWifi));
  memset(&cyw43_state, 0, sizeof(cyw43_state));
  joins = leaves = polls = dhcpStops = signals = 0;
  names[0] = names[1] = power = 0;
  link = CYW43_LINK_DOWN;
  wifi_start();
}

int main(void) {
  // What stops the radio before it starts: it is never touched, nor tried again.
  CHECK_EQ(wifi_poll(), WIFI_OFF);
  firmware = false;
  set("WIFI_SSID", "A network, with spaces");
  boot();
  CHECK_EQ(wifi_poll(), WIFI_NO_FIRMWARE);
  firmware = true;
  set("WIFI_SSID", "");
  boot();
  CHECK_EQ(wifi_poll(), WIFI_NOT_SET_UP);
  CHECK(strcmp(wifi_name(), "") == 0);
  settings[0][0] = NULL;
  boot();
  CHECK_EQ(wifi_poll(), WIFI_NOT_SET_UP);
  set("WIFI_SSID", "A network, with spaces");
  chipFails = -1;
  boot();
  CHECK_EQ(wifi_poll(), WIFI_NO_RADIO);
  chipFails = 0;
  firmwareFails = true;
  boot();
  CHECK_EQ(wifi_poll(), WIFI_NO_RADIO);
  after(60000);
  CHECK_EQ(wifi_poll(), WIFI_NO_RADIO);
  CHECK(joins == 0 && polls == 0);
  firmwareFails = false;

  // No password, no country, the address from the network.
  boot();
  CHECK_EQ(vcsromWifi.startUs, 801000);
  CHECK(joins == 1 && strcmp(joined, "A network, with spaces") == 0);
  CHECK(strcmp(with, "(none)") == 0);
  CHECK_EQ(inCountry, CYW43_COUNTRY_WORLDWIDE);
  CHECK_EQ(dhcpStops, 0);
  CHECK(cyw43_state.netif[0].hostname == NULL);
  CHECK_EQ(wifi_poll(), WIFI_JOINING);
  after(2500);
  link = CYW43_LINK_NOIP;
  CHECK_EQ(wifi_poll(), WIFI_JOINING);
  after(500);
  link = CYW43_LINK_UP;
  cyw43_state.netif[0].ip_addr.addr = 0x0F02000A;
  CHECK_EQ(wifi_poll(), WIFI_JOINED);
  CHECK_EQ(vcsromWifi.joinMs, 3000);
  CHECK_EQ(vcsromWifi.address, 0x0F02000A);
  CHECK_EQ(vcsromWifi.signal, -60);
  // The signal, every two seconds, and wifi_start() again does nothing.
  after(1999);
  CHECK_EQ(wifi_poll(), WIFI_JOINED);
  CHECK_EQ(vcsromWifi.signal, -60);
  after(1);
  wifi_start();
  CHECK_EQ(wifi_poll(), WIFI_JOINED);
  CHECK_EQ(vcsromWifi.signal, -61);
  CHECK_EQ(joins, 1);

  // The network goes away for longer than a join has, and comes back.
  after(60000);
  link = CYW43_LINK_DOWN;
  CHECK_EQ(wifi_poll(), WIFI_JOINING);
  CHECK(vcsromWifi.address == 0U && vcsromWifi.signal == 0 && joins == 1);
  after(29999);
  CHECK_EQ(wifi_poll(), WIFI_JOINING);
  CHECK_EQ(joins, 1);
  after(1);
  CHECK_EQ(wifi_poll(), WIFI_NO_ANSWER);
  CHECK_EQ(joins, 1);
  after(10000);
  CHECK_EQ(wifi_poll(), WIFI_JOINING);
  CHECK(joins == 2 && leaves == 1);
  after(700);
  link = CYW43_LINK_UP;
  CHECK_EQ(wifi_poll(), WIFI_JOINED);
  CHECK(vcsromWifi.joinMs == 700U && vcsromWifi.signal == -62);
  // Two hours later it is away for three seconds, and comes back by itself.
  after(7200000);
  link = CYW43_LINK_JOIN;
  CHECK_EQ(wifi_poll(), WIFI_JOINING);
  after(3000);
  link = CYW43_LINK_UP;
  CHECK_EQ(wifi_poll(), WIFI_JOINED);
  CHECK(vcsromWifi.joinMs == 3000U && joins == 2);

  // No address, for ever: said, tried again, and taken however late it comes.
  boot();
  for (int i = 1; i <= 3; i++) {
    link = CYW43_LINK_NOIP;
    after(29999);
    CHECK_EQ(wifi_poll(), WIFI_JOINING);
    after(1);
    CHECK_EQ(wifi_poll(), WIFI_NO_ANSWER);
    after(9999);
    CHECK_EQ(wifi_poll(), WIFI_NO_ANSWER);
    CHECK_EQ(joins, i);
    after(1);
    CHECK_EQ(wifi_poll(), WIFI_JOINING);
    CHECK_EQ(joins, i + 1);
  }
  after(30000);
  CHECK_EQ(wifi_poll(), WIFI_NO_ANSWER);
  after(5000);
  link = CYW43_LINK_UP;
  CHECK_EQ(wifi_poll(), WIFI_JOINED);
  CHECK(vcsromWifi.joinMs == 35000U && joins == 4);

  // The joins that fail: said until the next one, ten seconds later.
  static const int ends[] = {CYW43_LINK_NONET, CYW43_LINK_BADAUTH, CYW43_LINK_FAIL};
  static const WifiState says[] = {WIFI_NOT_FOUND, WIFI_BAD_PASSWORD, WIFI_FAILED};
  for (int i = 0; i < 3; i++) {
    boot();
    after(1000);
    link = ends[i];
    CHECK_EQ(wifi_poll(), says[i]);
    after(9999);
    CHECK_EQ(wifi_poll(), says[i]);
    CHECK_EQ(joins, 1);
    after(1);
    CHECK_EQ(wifi_poll(), WIFI_JOINING);
    CHECK_EQ(vcsromWifi.joins, 2);
    link = CYW43_LINK_UP;
    CHECK_EQ(wifi_poll(), WIFI_JOINED);
  }
  joinFails = -1;
  boot();
  link = CYW43_LINK_DOWN;
  CHECK_EQ(wifi_poll(), WIFI_FAILED);
  joinFails = 0;
  after(10000);
  CHECK_EQ(wifi_poll(), WIFI_JOINING);

  // Everything that Booster may have.
  set("WIFI_PASSWORD", "a secret");
  set("WIFI_COUNTRY", "ES");
  set("HOSTNAME", "sidecart");
  set("WIFI_DHCP", "false");
  set("WIFI_IP", "10.0.0.7");
  set("WIFI_NETMASK", "255.255.255.0");
  set("WIFI_GATEWAY", "10.0.0.1");
  set("WIFI_DNS", "9.9.9.9");
  static const char *const codes[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "x"};
  for (int i = 0; i < 11; i++) {
    static const uint32_t wants[] = {
        CYW43_AUTH_OPEN, CYW43_AUTH_WPA_TKIP_PSK, CYW43_AUTH_WPA2_AES_PSK,
        CYW43_AUTH_WPA2_MIXED_PSK};
    set("WIFI_AUTH", codes[i]);
    boot();
    CHECK_EQ(by, wants[i == 0 || i > 8 ? 0 : i < 3 ? 1 : i < 6 ? 2 : 3]);
  }
  CHECK(strcmp(with, "a secret") == 0);
  CHECK_EQ(inCountry, CYW43_COUNTRY('E', 'S', 0));
  CHECK(strcmp(cyw43_state.netif[0].hostname, "sidecart") == 0);
  CHECK_EQ(dhcpStops, 1);
  static const struct {
    const char *text;
    uint32_t first;
    uint32_t second;
  } servers[] = {{"9.9.9.9", 0x09090909, 0},
                 {"9.9.9.9,1.1.1.1", 0x09090909, 0x01010101},
                 {" 9.9.9.9 , 1.1.1.1 ", 0x09090909, 0x01010101},
                 {"", 0, 0}};
  for (int i = 0; i < 4; i++) {
    set("WIFI_DNS", servers[i].text);
    boot();
    CHECK(names[0] == servers[i].first && names[1] == servers[i].second);
  }
  static const char *const modes[] = {"0", "1", "2", "3", "4", ""};
  static const uint32_t saves[] = {
      CYW43_NONE_PM,        CYW43_PERFORMANCE_PM, CYW43_AGGRESSIVE_PM,
      CYW43_PERFORMANCE_PM, CYW43_NONE_PM,        CYW43_NONE_PM};
  for (int i = 0; i < 6; i++) {
    set("WIFI_POWER", modes[i]);
    boot();
    CHECK_EQ(power, saves[i]);
  }
  CHECK_EQ(cyw43_state.netif[0].ip_addr.addr, 0x0700000A);
  // A fixed address that is not whole: the network's.
  set("WIFI_GATEWAY", "");
  boot();
  CHECK_EQ(dhcpStops, 0);
  TEST_END();
}
