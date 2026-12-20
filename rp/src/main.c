/**
 * File: main.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Firmware entry point. First the power-on check Booster asks
 * of every app (SELECT held, the "go to Booster" flag, or another app
 * selected, and Booster runs instead); then serve first: the ROM is copied
 * from flash into SRAM and the bus engine started before anything else runs.
 * Then the EMUL LED says the app started (startup.h). Then the main loop
 * keeps a heartbeat for tools/dev/swd.py, counts the ROM's frame marks, runs
 * the bench's tests when SWD asks for them, and goes back to Booster when
 * asked over SWD (Booster's flag and a watchdog reboot).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/main.c at commit 154da13: its plain build's order and state (the
 * ROM in uninitialised SRAM, romemul_start(), the first addresses, the frame
 * and fail marks, the margin knob, the bench, the boot trace), with the names
 * the developer tools read. Cut: the other builds' ROMs, screens, schemes and
 * peripherals, and the LEDs (the board's LEDs are a sample of their own).
 * Changed: the ROM served is the hand-over test ROM; the banner names this
 * firmware; a start that fails blinks its error code (startup.h). Added: the power-on check and the way back, as
 * rp2350-booster-bootloader's tools/dev/testapp/main.c does them (commit
 * 02e77eb).
 */

#include <stdio.h>
#include <string.h>

#include "build_id.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "include/benchtest.h"
#include "include/hand_firmware.h"
#include "include/poweron.h"
#include "include/romemul.h"
#include "include/startup.h"
#include "pico/stdlib.h"
#if defined(VCSROM_BOOT_TRACE) && (VCSROM_BOOT_TRACE != 0)
#include "include/boottrace.h"
#endif

#if defined(_DEBUG) && (_DEBUG != 0)
#define DPRINTF(fmt, ...)                                                    \
  do {                                                                       \
    printf("%s:%d:%s(): " fmt, __FILE__, __LINE__, __func__, ##__VA_ARGS__); \
  } while (0)
#else
#define DPRINTF(fmt, ...)
#endif

// The ROM served: the hand-over test ROM (target/atari2600/src/handrom.asm), a
// plain 4 KB ROM with a green screen.
#define SERVED_ROM hand_rom
#define SERVED_ROM_SIZE HAND_ROM_SIZE
static_assert(SERVED_ROM_SIZE == ROMEMUL_ROM_SIZE, "the ROM must be 4 KB");

// How often a debug build prints its heartbeat on the console.
#define HEARTBEAT_PRINT_MS 1000

// The ROM's marks, read by watcher state machines: the frame mark once a
// frame ($FE10), the fail mark ($FE40) while a check of the ROM's has failed.
#define FRAME_MARK_ADDR 0xE10U
#define FAIL_MARK_ADDR 0xE40U
#define MARK_RATE_PERIOD_MS 1000

// The first addresses the console reads after the engine starts, and how
// long main() watches for them before its loop.
#define FIRST_ADDRS 8
#define FIRST_ADDRS_WAIT_US 2000000U
#define ADDR_OFFSET_MASK (ROMEMUL_ROM_SIZE - 1U)

// The ROM the engine serves, in SRAM crt0 does not zero: copied from flash
// first thing, before the engine starts.
static RomemulEntry __uninitialized_ram(romSram)[ROMEMUL_ROM_SIZE]
    __attribute__((aligned(ROMEMUL_BANK_BYTES)));

// Read over SWD. vcsromReadyUs: the timer's microseconds when the engine was
// serving; the timer starts in the SDK's runtime init, after the boot ROM and
// the boot stage 2, so this is not the time since power-on. vcsromMainUs: the
// same timer when main() began. vcsromLive: 1 when the engine started.
volatile uint32_t vcsromHeartbeat = 0;
volatile uint32_t vcsromMainUs = 0;
volatile uint32_t vcsromReadyUs = 0;
volatile uint32_t vcsromLive = 0;

// The power-on check, read over SWD: its answer (poweron_reason_t; only
// POWERON_RUN_APP is ever seen running, or another answer when Booster is not
// in flash and the jump came back), and the timer when it had answered.
volatile uint32_t vcsromPoweronReason = 0;
volatile uint32_t vcsromPoweronUs = 0;

// The way back to Booster, asked over SWD: write 1 (`swd.py word
// vcsromBackToBooster --set 1`) and the main loop sets Booster's flag and
// reboots through the watchdog.
volatile uint32_t vcsromBackToBooster = 0;

// The cold-boot race, read over SWD: the first FIRST_ADDRS addresses (A0-A11)
// the console put on the bus with CE high after the engine started, and the
// timer when each was seen. The 6507 starts by reading its reset vector,
// $FFFC-$FFFD ($FFC-$FFD here): if that comes first, the ROM was served in
// time.
volatile uint32_t vcsromFirstAddr[FIRST_ADDRS];
volatile uint32_t vcsromFirstAddrUs[FIRST_ADDRS];
volatile uint32_t vcsromFirstAddrCount = 0;

// The ROM's marks, counted by two watcher state machines: frames since
// power-on, frames since the first failed check, and the frame marks in the
// last second (the console's frame rate).
volatile uint32_t vcsromFrameMarks = 0;
volatile uint32_t vcsromFailMarks = 0;
volatile uint32_t vcsromFrameRate = 0;

// The margin sweep's knob, written over SWD: the engine's state machine clock
// divider as 8.8 fixed point (0x100 = 1.0, full speed). The main loop applies
// a change.
#define CLKDIV_ONE 0x100U
#define CLKDIV_FRAC_BITS 8
#define CLKDIV_FRAC_MASK 0xFFU
volatile uint32_t vcsromPioClkdiv = CLKDIV_ONE;

// Watch the bus for the first addresses: a value counts once it is read the
// same twice in a row, so a sample taken while the lines change is skipped.
static void __no_inline_not_in_flash_func(captureFirstAddresses)(
    uint32_t waitUs) {
  const uint32_t start = time_us_32();
  uint32_t last = UINT32_MAX;
  uint32_t prev = UINT32_MAX;
  while (vcsromFirstAddrCount < FIRST_ADDRS && time_us_32() - start < waitUs) {
    uint32_t pins = gpio_get_all();
    uint32_t sample = (pins & (1U << CE_GPIO))
                          ? (pins >> ADDR_GPIO_BASE) & ADDR_OFFSET_MASK
                          : UINT32_MAX;
    if (sample == prev && sample != UINT32_MAX && sample != last) {
      vcsromFirstAddr[vcsromFirstAddrCount] = sample;
      vcsromFirstAddrUs[vcsromFirstAddrCount] = time_us_32();
      vcsromFirstAddrCount++;
      last = sample;
    }
    prev = sample;
  }
}

int main(void) {
  vcsromMainUs = time_us_32();

  // Decide first: before the app does anything, whether Booster runs instead.
  // An app that served and then jumped could give the 6507 its reset vector
  // from a ROM that then changes under it.
  vcsromPoweronReason = (uint32_t)poweronCheck(CURRENT_APP_UUID_KEY);
  vcsromPoweronUs = time_us_32();
  if (vcsromPoweronReason != POWERON_RUN_APP) {
    poweronJumpToBooster();  // returns only when no Booster is in flash
    startup_fail(STARTUP_NO_BOOSTER);
  }

  // Serve first: the 6507 reads its reset vector as soon as it is powered.
  memcpy(romSram, SERVED_ROM, ROMEMUL_ROM_SIZE);
#if defined(VCSROM_BOOT_TRACE) && (VCSROM_BOOT_TRACE != 0)
  boottrace_copied();
#endif
  vcsromLive = romemul_start(romSram) ? 1 : 0;
  vcsromReadyUs = time_us_32();

  if (!vcsromLive) startup_fail(STARTUP_NO_ENGINE);
  captureFirstAddresses(FIRST_ADDRS_WAIT_US);
  // Started: the EMUL LED on, steady (startup.h).
  startup_ok();
  const int frameWatch = romemul_watchStart(FRAME_MARK_ADDR);
  const int failWatch = romemul_watchStart(FAIL_MARK_ADDR);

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
  DPRINTF("ROM %s at %p, %lu us after the timer started\n",
          vcsromLive ? "served" : "NOT served (engine did not start)",
          (void*)romSram, (unsigned long)vcsromReadyUs);
  DPRINTF("first addresses: %lu seen\n", (unsigned long)vcsromFirstAddrCount);
  for (uint32_t i = 0; i < vcsromFirstAddrCount; i++) {
    DPRINTF("  $%03lX at %lu us\n", (unsigned long)vcsromFirstAddr[i],
            (unsigned long)vcsromFirstAddrUs[i]);
  }
#endif
#if defined(VCSROM_BOOT_TRACE) && (VCSROM_BOOT_TRACE != 0)
  // After the first addresses: its frequency counts take ~2 ms.
  boottrace_finish(vcsromMainUs, vcsromReadyUs);
#endif

  absolute_time_t nextRate = make_timeout_time_ms(MARK_RATE_PERIOD_MS);
#if defined(_DEBUG) && (_DEBUG != 0)
  absolute_time_t nextPrint = make_timeout_time_ms(HEARTBEAT_PRINT_MS);
#endif
  uint32_t framesAtLastRate = 0;
  uint32_t clkdivApplied = CLKDIV_ONE;
  while (true) {
    vcsromHeartbeat++;
    bench_poll(romSram);
    vcsromFrameMarks += frameWatch >= 0 ? romemul_watchTake(frameWatch) : 0;
    if (failWatch >= 0) vcsromFailMarks += romemul_watchTake(failWatch);
    if (vcsromBackToBooster != 0) {
      DPRINTF("back to Booster\n");
      poweronSetFlag();
      watchdog_reboot(0, 0, 0);
      while (true) tight_loop_contents();
    }
    if (vcsromPioClkdiv != clkdivApplied) {
      clkdivApplied = vcsromPioClkdiv;
      romemul_setClkdiv((uint16_t)(clkdivApplied >> CLKDIV_FRAC_BITS),
                        (uint8_t)(clkdivApplied & CLKDIV_FRAC_MASK));
    }
    if (time_reached(nextRate)) {
      vcsromFrameRate = vcsromFrameMarks - framesAtLastRate;
      framesAtLastRate = vcsromFrameMarks;
      nextRate = delayed_by_ms(nextRate, MARK_RATE_PERIOD_MS);
    }
#if defined(_DEBUG) && (_DEBUG != 0)
    if (time_reached(nextPrint)) {
      nextPrint = delayed_by_ms(nextPrint, HEARTBEAT_PRINT_MS);
      DPRINTF("heartbeat %lu, frames %lu (%lu/s), fails %lu\n",
              (unsigned long)vcsromHeartbeat, (unsigned long)vcsromFrameMarks,
              (unsigned long)vcsromFrameRate, (unsigned long)vcsromFailMarks);
    }
#endif
  }
}
