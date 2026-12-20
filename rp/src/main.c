/**
 * File: main.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Firmware entry point. First, before anything else, the power-on
 * check Booster asks of every app: SELECT held, the "go to Booster" flag, or
 * another app selected, and Booster runs instead. Then the app, which touches
 * no cartridge bus pin yet: it keeps a heartbeat for tools/dev/swd.py, blinks
 * the EMUL LED, prints its banner on the debug console in a debug build, and
 * goes back to Booster when asked over SWD (Booster's flag and a watchdog
 * reboot).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/main.c at commit e8574f6. Kept: the names the developer tools read
 * (vcsromHeartbeat, vcsromMainUs), the LEDs, the heartbeat's blink and the
 * debug console. Cut: the ROM, the bus engine and everything built on it.
 * Changed: the banner names this firmware. Added: the power-on check and the
 * way back, as rp2350-booster-bootloader's tools/dev/testapp/main.c does them
 * (commit 02e77eb).
 */

#include <stdio.h>

#include "build_id.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "include/poweron.h"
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

// The power-on check, read over SWD: its answer (poweron_reason_t; only
// POWERON_RUN_APP is ever seen running, or another answer when Booster is not
// in flash and the jump came back), and the timer when it had answered.
volatile uint32_t vcsromPoweronReason = 0;
volatile uint32_t vcsromPoweronUs = 0;

// The way back to Booster, asked over SWD: write 1 (`swd.py word
// vcsromBackToBooster --set 1`) and the main loop sets Booster's flag and
// reboots through the watchdog.
volatile uint32_t vcsromBackToBooster = 0;

int main(void) {
  vcsromMainUs = time_us_32();

  // Decide first: before the app does anything, whether Booster runs instead.
  vcsromPoweronReason = (uint32_t)poweronCheck(CURRENT_APP_UUID_KEY);
  vcsromPoweronUs = time_us_32();
  if (vcsromPoweronReason != POWERON_RUN_APP) {
    poweronJumpToBooster();  // returns only when no Booster is in flash
  }

  gpio_init(EMUL_LED_GPIO);
  gpio_set_dir(EMUL_LED_GPIO, GPIO_OUT);
  gpio_put(EMUL_LED_GPIO, 0);
  gpio_init(VOL_LED_GPIO);
  gpio_set_dir(VOL_LED_GPIO, GPIO_OUT);
  // The VOL LED on: Booster should have run, but no Booster is in flash.
  gpio_put(VOL_LED_GPIO, vcsromPoweronReason != POWERON_RUN_APP);

#if defined(_DEBUG) && (_DEBUG != 0)
  stdio_init_all();
  setvbuf(stdout, NULL, _IONBF, 0);
  printf(
      "SidecarTridge Multi-device 2600 template. %s (%s). DEBUG mode. Build "
      "%s.\n",
      RELEASE_VERSION, RELEASE_DATE, RELEASE_BUILD_ID);
  DPRINTF("clk_sys: %lu Hz\n", (unsigned long)clock_get_hz(clk_sys));
  DPRINTF("app %s, power-on check %lu after %lu us\n", CURRENT_APP_UUID_KEY,
          (unsigned long)vcsromPoweronReason,
          (unsigned long)(vcsromPoweronUs - vcsromMainUs));
#endif

  const uint32_t halfPeriodMs = HEARTBEAT_BLINK_MS / 2;
  absolute_time_t nextBlink = make_timeout_time_ms(halfPeriodMs);
  bool led = false;
  while (true) {
    vcsromHeartbeat++;
    if (vcsromBackToBooster != 0) {
      DPRINTF("back to Booster\n");
      gpio_put(EMUL_LED_GPIO, 0);
      gpio_put(VOL_LED_GPIO, 0);
      poweronSetFlag();
      watchdog_reboot(0, 0, 0);
      while (true) tight_loop_contents();
    }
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
