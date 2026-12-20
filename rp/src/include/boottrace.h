/**
 * File: boottrace.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Where the time before serving goes (built with
 * VCSROM_BOOT_TRACE=1 or 2 in the environment; the build ID says +boottrace
 * or +boottrace2). TIMER0 is stamped at each step of the SDK's runtime init
 * that sets up the clocks, and the frequency counter samples the crystal
 * against the ring oscillator while it starts. The firmware serves as any
 * other build; tools/dev/boottrace.py reads the record over SWD with no halt
 * and prints the time line.
 *
 * Mode 1 keeps the board's startup count, sampled until it expires and for
 * BOOT_TRACE_AFTER_US after (the crystal at the boot's real STABLE). The
 * crystal's output is gated until STABLE, so the samples see nothing
 * before. Mode 2 sets the startup counter to its least (BOOT_TRACE_DELAY:
 * 256 cycles), so the gate opens at about the first cycles the counter
 * sees, and samples for BOOT_TRACE_WINDOW_US from enabling, before the
 * PLLs: the crystal's frequency from its first usable cycles on, from which
 * tools/dev/boottrace.py tells when each count would have expired. Both
 * serve later than the plain build (~3.9 ms after the early resets warm,
 * ~6.9 ms cold): mode 1 by ~1.3 ms, mode 2 at ~13.5 ms, which in the
 * console left only ~7.2-7.9 ms before the 6507's reset vector: not with a
 * scheme whose banks are ready later than that after serving (BF: 7.6 ms).
 *
 * TIMER0 is reset at the SDK's early resets and counts ticks of clk_ref / 12:
 * the ring oscillator through clk_ref's divider until clk_ref moves to the
 * crystal, then exactly a microsecond. On a cold start nothing starts the
 * tick generator before the SDK's end of clock setup, so this build starts
 * it right after the early resets. `calibration` (the crystal against
 * clk_ref while clk_ref is still the ring oscillator) converts the early
 * ticks.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/boottrace.h at commit 154da13, unchanged.
 */

#ifndef BOOTTRACE_H
#define BOOTTRACE_H

#include <stdint.h>

// The steps stamped, in boot order.
#define BOOT_STEP_EARLY 0U        // after the SDK's early resets
#define BOOT_STEP_CLOCKS 1U       // runtime_init_clocks entered
#define BOOT_STEP_XOSC_ENABLE 2U  // the crystal enabled
#define BOOT_STEP_XOSC_STABLE 3U  // its startup counter expired
#define BOOT_STEP_CALIBRATED 4U   // the trace's own samples and calibration
#define BOOT_STEP_PLL_SYS 5U      // the system PLL locked
#define BOOT_STEP_PLL_USB 6U      // the USB PLL locked
#define BOOT_STEP_CLK_REF 7U      // clk_ref on the crystal
#define BOOT_STEP_CLK_SYS 8U      // clk_sys on the system PLL
#define BOOT_STEP_CLOCKS_DONE 9U  // every clock set, before the ticks
#define BOOT_STEPS 10U

#define BOOT_TRACE_SAMPLES 640U
#define BOOT_TRACE_MAGIC 0xB0071ACEU
#define BOOT_TRACE_DELAY 1U          // mode 2's STARTUP DELAY
#define BOOT_TRACE_WINDOW_US 12000U  // mode 2's sampling, from enabling
#define BOOT_TRACE_AFTER_US 1000U    // mode 1's sampling past STABLE

typedef struct {
  uint32_t magic;              // BOOT_TRACE_MAGIC once the clocks were set
  uint32_t mode;               // 1 or 2 (above)
  uint32_t chipReset;          // POWMAN CHIP_RESET (POR stays after a watchdog)
  uint32_t watchdogReason;     // WATCHDOG REASON: 0 after a power-on
  uint32_t xoscCtrlAtEntry;    // XOSC CTRL when the clock setup began
  uint32_t xoscStatusAtEntry;  // XOSC STATUS then
  uint32_t clkRefAtEntry;      // clk_ref's SELECTED then
  uint32_t clkSysAtEntry;      // clk_sys's SELECTED then
  uint32_t clkRefDivAtEntry;   // clk_ref's DIV then (the ticks' divider)
  uint32_t xoscStartup;        // the STARTUP value written
  uint32_t stamp[BOOT_STEPS];  // TIMER0 at each step, 0 if not reached
  uint32_t samples;            // crystal samples taken
  uint32_t sampleTime[BOOT_TRACE_SAMPLES];    // TIMER0 at each sample's end
  uint32_t sampleResult[BOOT_TRACE_SAMPLES];  // FC0 RESULT (kHz << 5 | frac)
  uint32_t sampleStatus[BOOT_TRACE_SAMPLES];  // FC0 STATUS; bit 31 STABLE
  // The crystal against clk_ref (still the ring oscillator, divided) once
  // the samples are done, FC0 RESULT over ~256 us: the early ticks' rate.
  uint32_t calibration;
  uint32_t sampleRefKhz;    // the reference the samples assume
  uint32_t sampleInterval;  // their FC0 INTERVAL
  uint32_t pllSysCs;        // pll_sys CS after the boot (LOCK_N: lost lock)
  uint32_t roscKhz;         // the ring oscillator against the crystal
  uint32_t xoscKhz;         // the crystal against itself (12,000)
  uint32_t mainUs;          // vcsromMainUs, copied
  uint32_t readyUs;         // vcsromReadyUs, copied
  uint32_t done;            // 1 once main filled the rest
  // At the SDK's earliest init step, before its early resets reset TIMER0:
  // what the bootrom left. TIMER0 (counting since the bootrom took it out
  // of reset, if the tick generator ran) and the tick generator's CTRL.
  uint32_t timerAtFirst;
  uint32_t ticksCtrlAtFirst;
  // QMI window 0 (the flash's XIP): TIMING (its clock divider in 7:0),
  // RFMT and RCMD (the read's widths and command), at the first step and
  // in main() after serving.
  uint32_t qmiTimingAtFirst;
  uint32_t qmiRfmtAtFirst;
  uint32_t qmiRcmdAtFirst;
  uint32_t qmiTimingMain;
  uint32_t qmiRfmtMain;
  uint32_t qmiRcmdMain;
  uint32_t copiedUs;  // TIMER0 after main()'s copy, before the engine
  // TIMER0 at the image's entry, as the boot stage 2 (boot2_xosc.S) left it
  // in WATCHDOG SCRATCH0 (cleared after reading); 0 if TIMER0 was still in
  // reset there, or in mode 2 (no boot stage 2).
  uint32_t timerAtEntry;
} BootTrace;

// Read over SWD with no halt (tools/dev/boottrace.py).
extern volatile BootTrace vcsromBootTrace;

// After serving: the ring oscillator's frequency and the main figures.
void boottrace_finish(uint32_t mainUs, uint32_t readyUs);

// In main(), between the ROM's copy and the engine's start.
void boottrace_copied(void);

#endif  // BOOTTRACE_H
