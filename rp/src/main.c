/**
 * File: main.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Firmware entry point. For now a minimal firmware that touches
 * no cartridge bus pin: it keeps a heartbeat for tools/dev/swd.py and blinks
 * the EMUL LED, and a debug build prints its banner on the debug console.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/main.c at commit e8574f6. Kept: the names the developer tools read
 * (vcsromHeartbeat, vcsromMainUs), the LEDs, the heartbeat's blink and the
 * debug console. Cut: the ROM, the bus engine and everything built on it.
 * Changed: the banner names this firmware.
 */

#include <stdio.h>

#include "build_id.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"

#if defined(_DEBUG) && (_DEBUG != 0)
#define DPRINTF(fmt, ...)                                                    \
  do {                                                                       \
    printf("%s:%d:%s(): " fmt, __FILE__, __LINE__, __func__, ##__VA_ARGS__); \
  } while (0)
#else
#define DPRINTF(fmt, ...)
#endif

// The EMUL LED blinks once a second while the main loop runs.
#define HEARTBEAT_BLINK_MS 1000U

// Read over SWD (tools/dev/swd.py). vcsromHeartbeat: counts the main loop's
// turns, so a moving value says the firmware runs. vcsromMainUs: the timer's
// microseconds when main() began; the timer starts in the SDK's runtime init,
// after the boot ROM and the boot stage 2, so this is not the time since
// power-on. The names are the ones the tools taken from vcs-rom-emulator read.
volatile uint32_t vcsromHeartbeat = 0;
volatile uint32_t vcsromMainUs = 0;

int main(void) {
  vcsromMainUs = time_us_32();

  gpio_init(EMUL_LED_GPIO);
  gpio_set_dir(EMUL_LED_GPIO, GPIO_OUT);
  gpio_put(EMUL_LED_GPIO, 0);
  gpio_init(VOL_LED_GPIO);
  gpio_set_dir(VOL_LED_GPIO, GPIO_OUT);
  gpio_put(VOL_LED_GPIO, 0);

#if defined(_DEBUG) && (_DEBUG != 0)
  stdio_init_all();
  setvbuf(stdout, NULL, _IONBF, 0);
  printf(
      "SidecarTridge Multi-device 2600 template. %s (%s). DEBUG mode. Build "
      "%s.\n",
      RELEASE_VERSION, RELEASE_DATE, RELEASE_BUILD_ID);
  DPRINTF("clk_sys: %lu Hz\n", (unsigned long)clock_get_hz(clk_sys));
  DPRINTF("main() at %lu us after the timer started\n",
          (unsigned long)vcsromMainUs);
#endif

  const uint32_t halfPeriodMs = HEARTBEAT_BLINK_MS / 2;
  absolute_time_t nextBlink = make_timeout_time_ms(halfPeriodMs);
  bool led = false;
  while (true) {
    vcsromHeartbeat++;
    if (time_reached(nextBlink)) {
      led = !led;
      gpio_put(EMUL_LED_GPIO, led);
      nextBlink = delayed_by_ms(nextBlink, halfPeriodMs);
#if defined(_DEBUG) && (_DEBUG != 0)
      if (led) {
        DPRINTF("heartbeat %lu\n", (unsigned long)vcsromHeartbeat);
      }
#endif
    }
  }
}
