/* The SDK's pico/cyw43_arch.h and lwIP for the host tests: what wifi.c calls,
 * which its test gives. */
#ifndef HOST_PICO_CYW43_ARCH_H
#define HOST_PICO_CYW43_ARCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define count_of(a) (sizeof(a) / sizeof((a)[0]))

typedef struct {
  uint32_t addr;
} ip4_addr_t;
typedef ip4_addr_t ip_addr_t;
struct netif {
  ip4_addr_t ip_addr;
  bool up;
  const char *hostname;
};
#define netif_ip4_addr(n) (&(n)->ip_addr)
#define netif_is_up(n) ((n)->up)
#define netif_set_hostname(n, name) ((n)->hostname = (name))
#define ipaddr_aton ip4addr_aton
#define IP4ADDR_STRLEN_MAX 16
#define DNS_MAX_SERVERS 2
int ip4addr_aton(const char *text, ip4_addr_t *address);
void netif_set_addr(struct netif *n, const ip4_addr_t *address,
                    const ip4_addr_t *mask, const ip4_addr_t *gateway);
void dhcp_stop(struct netif *n);
void dns_setserver(uint8_t number, const ip_addr_t *server);

// The SDK's values (cyw43_ll.h, cyw43_country.h).
#define CYW43_AUTH_OPEN 0
#define CYW43_AUTH_WPA_TKIP_PSK 0x00200002
#define CYW43_AUTH_WPA2_AES_PSK 0x00400004
#define CYW43_AUTH_WPA2_MIXED_PSK 0x00400006
#define CYW43_COUNTRY(a, b, revision) \
  ((unsigned char)(a) | ((unsigned char)(b) << 8) | ((revision) << 16))
#define CYW43_COUNTRY_WORLDWIDE CYW43_COUNTRY('X', 'X', 0)
#define CYW43_NONE_PM 0x10U
#define CYW43_AGGRESSIVE_PM 0x11U
#define CYW43_PERFORMANCE_PM 0xA11142U
enum { CYW43_ITF_STA = 0 };
enum {
  CYW43_LINK_BADAUTH = -3,
  CYW43_LINK_NONET,
  CYW43_LINK_FAIL,
  CYW43_LINK_DOWN,
  CYW43_LINK_JOIN,
  CYW43_LINK_NOIP,
  CYW43_LINK_UP
};
typedef struct {
  struct netif netif[2];
} cyw43_t;
extern cyw43_t cyw43_state;
int cyw43_arch_init_with_country(uint32_t country);
void cyw43_arch_enable_sta_mode(void);
int cyw43_arch_wifi_connect_async(const char *name, const char *password,
                                  uint32_t authentication);
void cyw43_arch_poll(void);
int cyw43_tcpip_link_status(cyw43_t *self, int which);
int cyw43_wifi_leave(cyw43_t *self, int which);
int cyw43_wifi_pm(cyw43_t *self, uint32_t mode);
int cyw43_wifi_get_rssi(cyw43_t *self, int32_t *signal);

#endif
