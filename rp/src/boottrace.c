/**
 * File: boottrace.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Where the time before serving goes (see boottrace.h). Built
 * only with VCSROM_BOOT_TRACE=1. runtime_init_clocks here replaces the SDK's
 * weak one with the same steps (pico-sdk 2.3.1's
 * src/rp2_common/pico_runtime_init/runtime_init_clocks.c, BSD-3-Clause,
 * Raspberry Pi; on the RP2350 its voltage adjustment is compiled out, and
 * this board runs on no FPGA) and a stamp after each; the SDK's xosc_init
 * becomes a loop that samples the crystal while its startup counter runs.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/boottrace.c at commit 154da13, unchanged.
 */

#include "include/boottrace.h"

#include <stdbool.h>

#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/structs/clocks.h"
#include "hardware/structs/powman.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/ticks.h"
#include "hardware/structs/timer.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/xosc.h"
#include "hardware/ticks.h"
#include "hardware/xosc.h"  // PICO_XOSC_STARTUP_DELAY_MULTIPLIER
#include "pico/runtime_init.h"

// The build defines it (1 or 2); 1 for a parse without it (the linter).
#ifndef VCSROM_BOOT_TRACE
#define VCSROM_BOOT_TRACE 1
#endif

volatile BootTrace vcsromBootTrace;

#define TICK_CYCLES 12U  // clk_ref cycles a tick: a microsecond at 12 MHz
// The crystal's startup counter: as the SDK's xosc_init sets it (mode 1),
// or its least (mode 2).
#if VCSROM_BOOT_TRACE == 2
#define XOSC_STARTUP_DELAY BOOT_TRACE_DELAY
#else
#define XOSC_STARTUP_DELAY \
  ((((XOSC_HZ / KHZ) + 128U) / 256U) * PICO_XOSC_STARTUP_DELAY_MULTIPLIER)
#endif
// The samples: the crystal against the ring oscillator, taken as 12 MHz
// (the calibration gives its rate), over ~16 of its microseconds; a sample
// still waiting for the crystal gives up after FC_TIMEOUT_TICKS.
#define SAMPLE_REF_KHZ 12000U
#define SAMPLE_INTERVAL 4U
#define FC_TIMEOUT_TICKS 200U
#define FC_INTERVAL_MAIN 10U             // ~1 ms: the measures after serving
#define CALIBRATION_INTERVAL 8U          // ~256 us
#define CALIBRATION_TIMEOUT_TICKS 2000U  // ~2 ms

static inline uint32_t now(void) { return timer0_hw->timerawl; }

static inline void stamp(uint32_t step) { vcsromBootTrace.stamp[step] = now(); }

// Start a measurement of `src` and wait for it, at most FC_TIMEOUT_TICKS
// (the crystal may not run yet). The FC0 status comes back in *status.
static uint32_t measure(uint32_t src, uint32_t refKhz, uint32_t interval,
                        uint32_t timeoutTicks, uint32_t* status) {
  fc_hw_t* counter = &clocks_hw->fc0;
  const uint32_t start = now();
  while ((counter->status & CLOCKS_FC0_STATUS_RUNNING_BITS) &&
         now() - start < timeoutTicks) {
  }
  counter->ref_khz = refKhz;
  counter->interval = interval;
  counter->min_khz = 0;
  counter->max_khz = UINT32_MAX;
  counter->src = src;
  while (!(counter->status & CLOCKS_FC0_STATUS_DONE_BITS) &&
         now() - start < timeoutTicks) {
  }
  *status = counter->status;
  // Left on its source, as the SDK does: a NULL source starts another count.
  return counter->result;
}

// The SDK's earliest init step, before its early resets: what the bootrom
// left (TIMER0 and its ticks, the flash's XIP mode).
static void bootTraceFirst(void) {
  vcsromBootTrace.timerAtFirst = now();
  vcsromBootTrace.timerAtEntry = watchdog_hw->scratch[0];
  watchdog_hw->scratch[0] = 0;
  vcsromBootTrace.ticksCtrlAtFirst = ticks_hw->ticks[TICK_TIMER0].ctrl;
  vcsromBootTrace.qmiTimingAtFirst = qmi_hw->m[0].timing;
  vcsromBootTrace.qmiRfmtAtFirst = qmi_hw->m[0].rfmt;
  vcsromBootTrace.qmiRcmdAtFirst = qmi_hw->m[0].rcmd;
}
PICO_RUNTIME_INIT_FUNC_HW(bootTraceFirst, PICO_RUNTIME_INIT_EARLIEST);

void boottrace_copied(void) { vcsromBootTrace.copiedUs = now(); }

// Right after the SDK's early resets (TIMER0 just out of reset): the ticks
// started, so TIMER0 counts from here on a cold start too.
static void bootTraceEarly(void) {
  tick_start(TICK_TIMER0, TICK_CYCLES);
  vcsromBootTrace.magic = 0;
  vcsromBootTrace.mode = VCSROM_BOOT_TRACE;
  vcsromBootTrace.done = 0;
  vcsromBootTrace.samples = 0;
  for (uint32_t i = 0; i < BOOT_STEPS; i++) vcsromBootTrace.stamp[i] = 0;
  vcsromBootTrace.chipReset = powman_hw->chip_reset;
  vcsromBootTrace.watchdogReason = watchdog_hw->reason;
  stamp(BOOT_STEP_EARLY);
}
PICO_RUNTIME_INIT_FUNC_HW(bootTraceEarly, "00102");

static inline bool stable(void) {
  return (xosc_hw->status & XOSC_STATUS_STABLE_BITS) != 0;
}

// Whether the sampling is over: mode 1 BOOT_TRACE_AFTER_US after STABLE,
// mode 2 at the end of its window from enabling (STABLE by then).
static inline bool sampled(uint32_t enabled, uint32_t stableAt, bool seen) {
#if VCSROM_BOOT_TRACE == 2
  (void)stableAt;
  return seen && now() - enabled >= BOOT_TRACE_WINDOW_US;
#else
  (void)enabled;
  return seen && now() - stableAt >= BOOT_TRACE_AFTER_US;
#endif
}

// The SDK's xosc_init, sampling the crystal as it starts; STABLE stamped
// at the first check that sees it (within a sample, ~20 us).
static void startCrystal(void) {
  xosc_hw->ctrl = XOSC_CTRL_FREQ_RANGE_VALUE_1_15MHZ;
  xosc_hw->startup = XOSC_STARTUP_DELAY;
  vcsromBootTrace.xoscStartup = XOSC_STARTUP_DELAY;
  hw_set_bits(&xosc_hw->ctrl,
              XOSC_CTRL_ENABLE_VALUE_ENABLE << XOSC_CTRL_ENABLE_LSB);
  stamp(BOOT_STEP_XOSC_ENABLE);
  const uint32_t enabled = now();
  vcsromBootTrace.sampleRefKhz = SAMPLE_REF_KHZ;
  vcsromBootTrace.sampleInterval = SAMPLE_INTERVAL;
  uint32_t samples = 0;
  uint32_t stableAt = 0;
  bool seen = false;
  while (!sampled(enabled, stableAt, seen)) {
    if (!seen && stable()) {
      stamp(BOOT_STEP_XOSC_STABLE);
      stableAt = now();
      seen = true;
    }
    if (samples < BOOT_TRACE_SAMPLES) {
      uint32_t status = 0;
      const uint32_t result =
          measure(CLOCKS_FC0_SRC_VALUE_XOSC_CLKSRC, SAMPLE_REF_KHZ,
                  SAMPLE_INTERVAL, FC_TIMEOUT_TICKS, &status);
      vcsromBootTrace.sampleTime[samples] = now();
      vcsromBootTrace.sampleResult[samples] = result;
      vcsromBootTrace.sampleStatus[samples] =
          status | (xosc_hw->status & XOSC_STATUS_STABLE_BITS);
      samples++;
      vcsromBootTrace.samples = samples;
    }
  }
  uint32_t status = 0;
  vcsromBootTrace.calibration =
      measure(CLOCKS_FC0_SRC_VALUE_XOSC_CLKSRC, SAMPLE_REF_KHZ,
              CALIBRATION_INTERVAL, CALIBRATION_TIMEOUT_TICKS, &status);
  // The trace's own time, left out of the PLL's step.
  stamp(BOOT_STEP_CALIBRATED);
}

// NOLINTNEXTLINE(readability-identifier-naming): the SDK's weak function
void runtime_init_clocks(void) {
  stamp(BOOT_STEP_CLOCKS);
  vcsromBootTrace.xoscCtrlAtEntry = xosc_hw->ctrl;
  vcsromBootTrace.xoscStatusAtEntry = xosc_hw->status;
  vcsromBootTrace.clkRefAtEntry = clocks_hw->clk[clk_ref].selected;
  vcsromBootTrace.clkSysAtEntry = clocks_hw->clk[clk_sys].selected;
  vcsromBootTrace.clkRefDivAtEntry = clocks_hw->clk[clk_ref].div;

  // Disable resus that may be enabled from previous software
  clocks_hw->resus.ctrl = 0;

  startCrystal();

  // Before we touch PLLs, switch sys and ref cleanly away from their aux
  // sources.
  hw_clear_bits(&clocks_hw->clk[clk_sys].ctrl, CLOCKS_CLK_SYS_CTRL_SRC_BITS);
  while (clocks_hw->clk[clk_sys].selected != 0x1) {
  }
  hw_clear_bits(&clocks_hw->clk[clk_ref].ctrl, CLOCKS_CLK_REF_CTRL_SRC_BITS);
  while (clocks_hw->clk[clk_ref].selected != 0x1) {
  }

  pll_init(pll_sys, PLL_SYS_REFDIV, PLL_SYS_VCO_FREQ_HZ, PLL_SYS_POSTDIV1,
           PLL_SYS_POSTDIV2);
  stamp(BOOT_STEP_PLL_SYS);
  // LOCK_N is sticky: set before the lock, so cleared now; set again later
  // only if the PLL loses its lock (boottrace_finish and the reader).
  pll_sys->cs = PLL_CS_LOCK_N_BITS;
  pll_init(pll_usb, PLL_USB_REFDIV, PLL_USB_VCO_FREQ_HZ, PLL_USB_POSTDIV1,
           PLL_USB_POSTDIV2);
  stamp(BOOT_STEP_PLL_USB);

  clock_configure_undivided(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC,
                            0, XOSC_HZ);
  stamp(BOOT_STEP_CLK_REF);
  clock_configure_undivided(
      clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
      CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, SYS_CLK_HZ);
  stamp(BOOT_STEP_CLK_SYS);
  clock_configure_undivided(
      clk_usb, 0, CLOCKS_CLK_USB_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
  clock_configure_undivided(
      clk_adc, 0, CLOCKS_CLK_ADC_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
  clock_configure_undivided(
      clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, SYS_CLK_HZ);
  clock_configure_undivided(
      clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLK_SYS, SYS_CLK_HZ);
  stamp(BOOT_STEP_CLOCKS_DONE);

  // The SDK's start_all_ticks: every tick generator from clk_ref.
  const uint32_t cycles = clock_get_hz(clk_ref) / MHZ;
  for (uint32_t i = 0; i < (uint32_t)TICK_COUNT; i++) {
    tick_start((tick_gen_num_t)i, cycles);
  }
  vcsromBootTrace.magic = BOOT_TRACE_MAGIC;
}

void boottrace_finish(uint32_t mainUs, uint32_t readyUs) {
  uint32_t status = 0;
  const uint32_t refKhz = clock_get_hz(clk_ref) / KHZ;
  const uint32_t timeout = UINT32_MAX;
  vcsromBootTrace.roscKhz = measure(CLOCKS_FC0_SRC_VALUE_ROSC_CLKSRC, refKhz,
                                    FC_INTERVAL_MAIN, timeout, &status) >>
                            CLOCKS_FC0_RESULT_KHZ_LSB;
  vcsromBootTrace.xoscKhz = measure(CLOCKS_FC0_SRC_VALUE_XOSC_CLKSRC, refKhz,
                                    FC_INTERVAL_MAIN, timeout, &status) >>
                            CLOCKS_FC0_RESULT_KHZ_LSB;
  vcsromBootTrace.pllSysCs = pll_sys->cs;
  vcsromBootTrace.qmiTimingMain = qmi_hw->m[0].timing;
  vcsromBootTrace.qmiRfmtMain = qmi_hw->m[0].rfmt;
  vcsromBootTrace.qmiRcmdMain = qmi_hw->m[0].rcmd;
  vcsromBootTrace.mainUs = mainUs;
  vcsromBootTrace.readyUs = readyUs;
  vcsromBootTrace.done = 1;
}
