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
 * keeps a heartbeat for tools/dev/swd.py, follows the ROM's frames
 * (frame.h), runs the bench's tests when SWD asks for them, does what the
 * board's SELECT asks (select.h), and goes back to Booster when asked over SWD
 * (Booster's flag and a watchdog reboot).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/main.c at commit 154da13: its plain build's order and state (the
 * ROM in uninitialised SRAM, romemul_start(), the first addresses, the frame
 * and fail marks, the margin knob, the bench, the boot trace), with the names
 * the developer tools read. Cut: the other builds' ROMs, screens, schemes and
 * peripherals, and the LEDs (the board's LEDs are a sample of their own).
 * Changed: the ROMs served are this repository's; the banner names this
 * firmware; a start that fails blinks its error code (startup.h). Added: the power-on check and the way back, as
 * rp2350-booster-bootloader's tools/dev/testapp/main.c does them (commit
 * 02e77eb).
 */

#include <stdio.h>
#include <string.h>

#include "build_id.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "include/banks_firmware.h"
#include "include/banks_ntsc_firmware.h"
#include "include/banksdemo.h"
#include "include/benchtest.h"
#include "include/capture_firmware.h"
#include "include/capture_ntsc_firmware.h"
#include "include/channel.h"
#include "include/factoryreset.h"
#include "include/frame.h"
#include "include/hand_firmware.h"
#include "include/hand_ntsc_firmware.h"
#include "include/handover.h"
#include "include/input_firmware.h"
#include "include/input_ntsc_firmware.h"
#include "include/inputdemo.h"
#include "include/keptword.h"
#include "include/poweron.h"
#include "include/romemul.h"
#include "include/select.h"
#include "include/startup.h"
#include "include/text.h"
#include "include/text_firmware.h"
#include "include/text_ntsc_firmware.h"
#include "include/textdemo.h"
#include "include/tvsetting.h"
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

// What the app serves, chosen at each start by the kept word: each choice's
// ROM, in the set of the console's standard. A banked one's first 4 KB is the
// bank the console starts in.
enum {
  CHOICE_GREEN = 0,    // the hand-over test ROM (handrom.asm), as built
  CHOICE_BLUE = 1,     // the same ROM, its colour patched before serving
  CHOICE_CAPTURE = 2,  // the capture's demo (capturerom.asm): docs/capture.md
  CHOICE_INPUT = 3,    // the input windows' (inputrom.asm):
                       // docs/input-windows.md
  CHOICE_BANKS = 4,    // the bank switching's, 8 banks (banksrom.asm):
                       // docs/bank-switching.md
  CHOICE_TEXT = 5,     // the banked text's, 8 banks (textrom.asm):
                       // docs/text.md
  CHOICES = 6,
  CHOICE_MENU = CHOICE_GREEN,  // where SELECT goes from a demo: there is no
                               // menu yet, and the green screen stands for it
};
static const uint8_t* const servedRoms[CHOICES][TV_STANDARDS] = {
    [CHOICE_GREEN] = {[TV_PAL] = hand_rom, [TV_NTSC] = hand_ntsc_rom},
    [CHOICE_BLUE] = {[TV_PAL] = hand_rom, [TV_NTSC] = hand_ntsc_rom},
    [CHOICE_CAPTURE] = {[TV_PAL] = capture_rom, [TV_NTSC] = capture_ntsc_rom},
    [CHOICE_INPUT] = {[TV_PAL] = input_rom, [TV_NTSC] = input_ntsc_rom},
    [CHOICE_BANKS] = {[TV_PAL] = banks_rom, [TV_NTSC] = banks_ntsc_rom},
    [CHOICE_TEXT] = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
};
static_assert(HAND_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  HAND_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  CAPTURE_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  CAPTURE_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  INPUT_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  INPUT_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE,
              "a ROM must be 4 KB");
static_assert(BANKS_ROM_SIZE == BANKSDEMO_ROM_SIZE &&
                  BANKS_NTSC_ROM_SIZE == BANKSDEMO_ROM_SIZE &&
                  TEXT_ROM_SIZE == BANKSDEMO_ROM_SIZE &&
                  TEXT_NTSC_ROM_SIZE == BANKSDEMO_ROM_SIZE,
              "a banked ROM must be 8 banks of 4 KB");

// The blue, in each standard's palette, and where it goes: the operand of
// handrom's `lda #COL_SCREEN` at $F04D (target/atari2600/build/pal/
// handrom.lst; `make check` checks the byte is still there).
#define SCREEN_COLOUR_OFFSET 0x04EU
#define SCREEN_COLOUR_OPCODE_OFFSET 0x04DU
#define LDA_IMMEDIATE 0xA9U
static const uint8_t screenBlue[TV_STANDARDS] = {
    [TV_PAL] = 0xB6, [TV_NTSC] = 0x86};

// How often a debug build prints its heartbeat on the console.
#define HEARTBEAT_PRINT_MS 1000

// The first addresses the console reads after the engine starts, and how
// long main() watches for them before its loop.
#define FIRST_ADDRS 8
#define FIRST_ADDRS_WAIT_US 2000000U
#define ADDR_OFFSET_MASK (ROMEMUL_ROM_SIZE - 1U)

// The ROM the engine serves, in SRAM crt0 does not zero: copied from flash
// first thing, before the engine starts. Room for the largest: a banked ROM's
// banks, one after the other.
static RomemulEntry __uninitialized_ram(romSram)[BANKSDEMO_ROM_SIZE]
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
// vcsromBackToBooster --set 1`) and the main loop hands the running console
// over (when one runs the ROM), sets Booster's flag and reboots through the
// watchdog.
volatile uint32_t vcsromBackToBooster = 0;

// The console's TV standard, read before serving from the global setting
// Booster writes (tvsetting.h): TV_PAL or TV_NTSC.
volatile uint32_t vcsromTvStandard = 0;

// The choice this start serves (the kept word's, or 0), and the next one: the
// main loop hands the console over and reboots into the app with
// vcsromNextChoice kept when SWD writes 1 to vcsromHandoverAsk (`swd.py
// handover --ask`).
volatile uint32_t vcsromChoice = 0;
volatile uint32_t vcsromNextChoice = 0;

// The kept word, in SRAM crt0 does not zero (keptword.h).
static volatile KeptWord __uninitialized_ram(keptWord);

// The hand-over (handover.h), asked over SWD. The board writes the go word,
// watches for the trigger and, once the 6507 read it, reboots: into the app
// itself with a choice kept, or into Booster with its flag. With no trigger
// in HANDOVER_WAIT_US the go word goes back to what it was and nothing
// changes. The way back to Booster with no console running the ROM
// (frame_consoleRunning()) reboots at once.
//
// The record is in SRAM a watchdog reboot keeps, with a mark: at a power-on
// it is noise, and main() zeroes it. The outcomes are numbered as Booster's;
// tools/dev/swd.py handover reads it.
#define HANDOVER_WAIT_US 100000U  // five frames: the trigger comes within two
#define HANDOVER_RECORD_MARK 0x48414E44U  // "HAND"
enum {
  HANDOVER_PENDING = 0,    // asked, not decided yet
  HANDOVER_TRIGGERED = 1,  // the 6507 read the trigger: the board rebooted
  HANDOVER_TIMEOUT = 3,    // no trigger in time: nothing changed
};
typedef struct {
  uint32_t mark;       // HANDOVER_RECORD_MARK once main() has seen it
  uint32_t asked;      // hand-overs asked since power-on
  uint32_t triggered;  // of them, with the trigger read
  uint32_t timeouts;   // of them, with no trigger in time
  uint32_t outcome;    // the last one's (HANDOVER_*)
  uint32_t triggerUs;  // the last one's: the go word's write to the trigger
} VcsromHandover;
volatile uint32_t vcsromHandoverAsk = 0;
volatile VcsromHandover __uninitialized_ram(vcsromHandover);

// The cold-boot race, read over SWD: the first FIRST_ADDRS addresses (A0-A11)
// the console put on the bus with CE high after the engine started, and the
// timer when each was seen. The 6507 starts by reading its reset vector,
// $FFFC-$FFFD ($FFC-$FFD here): if that comes first, the ROM was served in
// time.
volatile uint32_t vcsromFirstAddr[FIRST_ADDRS];
volatile uint32_t vcsromFirstAddrUs[FIRST_ADDRS];
volatile uint32_t vcsromFirstAddrCount = 0;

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

// What the board starts after its reboot.
typedef enum {
  NEXT_APP,      // the app, with a choice kept
  NEXT_BOOSTER,  // Booster, by its flag
  NEXT_SETUP,    // Booster, as its settings are erased: with no flag, which
                 // the power-on check leaves set when it finds SELECT down
} next_t;

static void __attribute__((noreturn)) rebootInto(next_t next, uint32_t choice) {
  if (next == NEXT_BOOSTER) {
    poweronSetFlag();
  } else if (next == NEXT_APP) {
    keptword_set(&keptWord, choice);
  }
  watchdog_reboot(0, 0, 0);
  while (true) tight_loop_contents();
}

// Hand the console over, then reboot. Returns only when no trigger came: then
// nothing changed.
static void handOverAndReboot(next_t next, uint32_t choice) {
  vcsromHandover.asked++;
  vcsromHandover.outcome = HANDOVER_PENDING;
  const RomemulEntry stay = romSram[HANDOVER_GO_OFFSET];
  // The test ROM reads nothing near the trigger's page: the go word may be
  // written at any moment.
  handover_go(romSram);
  const uint32_t armed = time_us_32();
  const bool seen = handover_waitTrigger(HANDOVER_WAIT_US);
  vcsromHandover.triggerUs = time_us_32() - armed;
  if (!seen) {
    romSram[HANDOVER_GO_OFFSET] = stay;
    vcsromHandover.timeouts++;
    vcsromHandover.outcome = HANDOVER_TIMEOUT;
    return;
  }
  vcsromHandover.triggered++;
  vcsromHandover.outcome = HANDOVER_TRIGGERED;
  // At once: every microsecond before the reboot is taken from the wait.
  rebootInto(next, choice);
}

// Leave what is served: at once when no console runs the ROM, through the
// hand-over when one does. Never a reboot under a program that did not leave
// the cartridge: the 6507 would jam until a power cycle.
static void leave(next_t next, uint32_t choice) {
  if (!frame_consoleRunning()) rebootInto(next, choice);
  handOverAndReboot(next, choice);  // returns when no trigger came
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
  // The program chosen by the kept word, then the copy, then the engine.
  // The standard from Booster's global setting, PAL unless it says NTSC.
  const tv_standard_t standard = tvsetting_standard(poweronTvStandard());
  vcsromTvStandard = (uint32_t)standard;
  vcsromChoice = keptword_take(&keptWord, CHOICES, CHOICE_GREEN);
  memcpy(romSram, servedRoms[vcsromChoice][standard], ROMEMUL_ROM_SIZE);
  if (vcsromChoice == CHOICE_BLUE &&
      romSram[SCREEN_COLOUR_OPCODE_OFFSET] == LDA_IMMEDIATE) {
    romSram[SCREEN_COLOUR_OFFSET] = screenBlue[standard];
  }
#if defined(VCSROM_BOOT_TRACE) && (VCSROM_BOOT_TRACE != 0)
  boottrace_copied();
#endif
  vcsromLive = romemul_start(romSram) ? 1 : 0;
  vcsromReadyUs = time_us_32();

  if (!vcsromLive) startup_fail(STARTUP_NO_ENGINE);
  // The other banks and core 1 at the switching, before the 6507's first
  // hotspot.
  if (vcsromChoice == CHOICE_BANKS) {
    if (!banksdemo_start(romSram, servedRoms[CHOICE_BANKS][standard],
                         standard)) {
      startup_fail(STARTUP_NO_BANKS);
    }
    bench_setBanks(BANKS_F4_COUNT);
  }
  if (vcsromChoice == CHOICE_TEXT) {
    if (!text_start(romSram, servedRoms[CHOICE_TEXT][standard])) {
      startup_fail(STARTUP_NO_BANKS);
    }
    textdemo_start(standard);
    bench_setBanks(BANKS_F4_COUNT);
    // The inputs too: core 1's switching loop takes them.
    bench_setChannel(channel_start(romSram, BANKS_F4_COUNT, false));
  }
  // Before the 6507's first command: the reply page's seed, and core 1 at the
  // capture. Only for a ROM that keeps the channel's pages and the input
  // windows free.
  if (vcsromChoice == CHOICE_CAPTURE || vcsromChoice == CHOICE_INPUT) {
    bench_setChannel(channel_start(romSram, 1U, true));
  }
  captureFirstAddresses(FIRST_ADDRS_WAIT_US);
  // The hand-over's record: kept across the board's own reboot, not across a
  // power-on.
  if (vcsromHandover.mark != HANDOVER_RECORD_MARK) {
    vcsromHandover = (VcsromHandover){.mark = HANDOVER_RECORD_MARK};
  }
  // Started: the EMUL LED on, steady (startup.h).
  startup_ok();
  (void)frame_start();
  // The board's buttons. A press of UP or DOWN is the app's: give a function.
  select_start(NULL);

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
  DPRINTF("%s, choice %lu\n", tvFigures[standard].name,
          (unsigned long)vcsromChoice);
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

#if defined(_DEBUG) && (_DEBUG != 0)
  absolute_time_t nextPrint = make_timeout_time_ms(HEARTBEAT_PRINT_MS);
#endif
  uint32_t clkdivApplied = CLKDIV_ONE;
  while (true) {
    vcsromHeartbeat++;
    bench_poll(romSram);
    if (frame_poll()) {
      // A screen's work goes here (frame.h). The other ROMs draw their own.
      if (vcsromChoice == CHOICE_INPUT) inputdemo_frame(romSram, standard);
    }
    // What the 6507 sent, commands and inputs; nothing until it is started.
    channel_poll();
    if (vcsromChoice == CHOICE_TEXT) textdemo_poll();
    if (vcsromBackToBooster != 0) {
      vcsromBackToBooster = 0;
      DPRINTF("back to Booster\n");
      leave(NEXT_BOOSTER, 0);
    }
    switch (select_poll()) {
      case SELECT_ASK_UP:
        DPRINTF("SELECT: one level up\n");
        leave(vcsromChoice == CHOICE_MENU ? NEXT_BOOSTER : NEXT_APP,
              CHOICE_MENU);
        break;
      case SELECT_ASK_RESET:
        DPRINTF("SELECT held: factory reset\n");
        // Erased first, with the console served. With no trigger the app goes
        // on, and the next power-on finds no settings: Booster.
        factoryreset_eraseSettings();
        leave(NEXT_SETUP, 0);
        break;
      default:
        break;
    }
    if (vcsromHandoverAsk != 0) {
      vcsromHandoverAsk = 0;
      DPRINTF("hand-over into choice %lu\n", (unsigned long)vcsromNextChoice);
      handOverAndReboot(NEXT_APP, vcsromNextChoice);
    }
    if (vcsromPioClkdiv != clkdivApplied) {
      clkdivApplied = vcsromPioClkdiv;
      romemul_setClkdiv((uint16_t)(clkdivApplied >> CLKDIV_FRAC_BITS),
                        (uint8_t)(clkdivApplied & CLKDIV_FRAC_MASK));
    }
#if defined(_DEBUG) && (_DEBUG != 0)
    if (time_reached(nextPrint)) {
      nextPrint = delayed_by_ms(nextPrint, HEARTBEAT_PRINT_MS);
      DPRINTF("heartbeat %lu, frames %lu (%lu/s, %lu us), missed %lu, "
              "fails %lu\n",
              (unsigned long)vcsromHeartbeat, (unsigned long)vcsromFrameMarks,
              (unsigned long)vcsromFrameRate, (unsigned long)vcsromFrameUs,
              (unsigned long)vcsromFramesMissed,
              (unsigned long)vcsromFailMarks);
    }
#endif
  }
}
