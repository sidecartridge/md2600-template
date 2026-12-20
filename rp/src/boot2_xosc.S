/**
 * A boot stage 2 that starts the crystal at the image's entry and, on any
 * later call, restores the flash's XIP mode.
 *
 * From vcs-rom-emulator rp/src/boot2_xosc.S at 6d4eadd (Diego Parrilla
 * Santamaria, GOODDATA LABS SL), which only starts the crystal. Added here:
 * the XIP restore, and VCSROM_BOOT_TRACE renamed BRINGUP_BOOT_TRACE.
 *
 * On the RP2350 the SDK's crt0, built with PICO_EMBED_XIP_SETUP=1, copies a
 * boot stage 2 onto the stack and calls it as a function before it copies
 * .data and zeroes .bss; it also copies it to the base of boot RAM, which the
 * SDK's flash functions (hardware_flash) call again after every erase or
 * program to set XIP up. That copy overwrites what the boot ROM left there:
 * its own XIP set-up, a call to its flash_select_xip_read_mode() with the
 * mode and clock divider it found (EBh quad, divider 3 on this board). So
 * this stage 2 does both jobs, told apart by the crystal:
 *
 * - First call, at the image's entry: the crystal is off (it is, after a
 *   power-on and after a watchdog-style reset alike), so it is enabled with
 *   the board header's startup count, and XIP is left as the boot ROM set
 *   it. The crystal is silent for ~3.3-3.7 ms after it is enabled on a
 *   power-on: enabling it here, ~1 ms before the SDK's clock set-up would,
 *   lets crt0 and the runtime's first steps run while it starts. The SDK's
 *   xosc_init writes the same count later and waits for STABLE as usual.
 * - Any later call (the crystal enabled): the flash functions asking for
 *   XIP again, or the crt0 of an image entered by a jump from another one.
 *   XIP is set up the way the boot ROM's saved set-up did: EBh quad at
 *   clock divider 3. Both are constants, as in the boot ROM's own saved
 *   set-up: QMI's M0 window cannot be read for them here, because the boot
 *   ROM's flash routines leave its divider at a safe 12 (measured: reads
 *   three times slower after a write when it was taken from there).
 *
 * In a boot trace build (BRINGUP_BOOT_TRACE) the first call also writes
 * TIMER0, when the boot ROM has taken it out of reset, into WATCHDOG
 * SCRATCH0: the image's entry on the trace's time line (boottrace.c). In a
 * stand-in build (BRINGUP_ENTRY_STAMP, image.c) both calls write it: an
 * image entered by a jump from another comes through the later call, with
 * TIMER0 still counting on the other image's time line.
 *
 * Position-independent (the literals are PC-relative), under 256 bytes,
 * returns normally.
 *
 * Taken from rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
 * bringup/src/boot2_xosc.S at commit 582bf54, unchanged.
 */

#include "pico/asm_helper.S"
#include "hardware/platform_defs.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/resets.h"
#include "hardware/regs/timer.h"
#include "hardware/regs/watchdog.h"
#include "hardware/regs/xosc.h"
#include "boot/bootrom_constants.h"
#include "boot_stage2/config.h"

#ifndef PICO_XOSC_STARTUP_DELAY_MULTIPLIER
#error "the board header sets the crystal's startup count"
#endif

// As the SDK's xosc_init computes it.
#define STARTUP_DELAY \
    ((((XOSC_HZ / 1000) + 128) / 256) * PICO_XOSC_STARTUP_DELAY_MULTIPLIER)
#define CTRL_ENABLED \
    ((XOSC_CTRL_ENABLE_VALUE_ENABLE << XOSC_CTRL_ENABLE_LSB) | \
     XOSC_CTRL_FREQ_RANGE_VALUE_1_15MHZ)

// bootrom_xip_mode_t's BOOTROM_XIP_MODE_EBH_QUAD (an enum, not visible to
// the assembler) and the clock divider: what the boot ROM finds on this
// board on its first try at every boot, and saves as its XIP set-up (read
// on the board: QMI M0 RCMD 0xEB, TIMING's CLKDIV 3, and the saved set-up's
// two words, 3 and 3). 80 MHz at the board's 240 MHz.
#define XIP_MODE_EBH_QUAD 3
#ifndef BRINGUP_XIP_CLKDIV
#define BRINGUP_XIP_CLKDIV 3
#endif

#if (defined(BRINGUP_BOOT_TRACE) && BRINGUP_BOOT_TRACE) || \
    (defined(BRINGUP_ENTRY_STAMP) && BRINGUP_ENTRY_STAMP)
#define STAMP_FIRST_CALL 1
#endif

// TIMER0 into WATCHDOG SCRATCH0 when TIMER0 is out of reset; r0, r1, r3.
.macro stamp_entry
    ldr r3, =RESETS_BASE
    ldr r0, [r3, #RESETS_RESET_DONE_OFFSET]
    ldr r1, =RESETS_RESET_DONE_TIMER0_BITS
    tst r0, r1
    beq 1f                      // TIMER0 still in reset: nothing to read
    ldr r3, =TIMER0_BASE
    ldr r0, [r3, #TIMER_TIMERAWL_OFFSET]
    ldr r3, =WATCHDOG_BASE
    str r0, [r3, #WATCHDOG_SCRATCH0_OFFSET]
1:
.endm

pico_default_asm_setup

.section .text

regular_func _stage2_boot
    // Already enabled (CTRL's ENABLE field: STATUS.ENABLED was seen still 0
    // ~40 us after enabling): a later call.
    ldr r3, =XOSC_BASE
    ldr r0, [r3, #XOSC_CTRL_OFFSET]
    ldr r1, =XOSC_CTRL_ENABLE_BITS
    ands r0, r1
    ldr r1, =(XOSC_CTRL_ENABLE_VALUE_ENABLE << XOSC_CTRL_ENABLE_LSB)
    cmp r0, r1
    beq restore_xip
#ifdef STAMP_FIRST_CALL
    stamp_entry
    ldr r3, =XOSC_BASE
#endif
    ldr r0, =STARTUP_DELAY
    str r0, [r3, #XOSC_STARTUP_OFFSET]
    ldr r0, =CTRL_ENABLED
    str r0, [r3, #XOSC_CTRL_OFFSET]
    bx lr

restore_xip:
#if defined(BRINGUP_ENTRY_STAMP) && BRINGUP_ENTRY_STAMP
    stamp_entry
#endif
    push {lr}
    // r0 = rom_table_lookup(ROM_FUNC_FLASH_SELECT_XIP_READ_MODE,
    //                       RT_FLAG_FUNC_ARM_SEC), as rom_func_lookup_inline
    movs r3, #BOOTROM_TABLE_LOOKUP_OFFSET
    ldrh r3, [r3]
    ldr r0, =ROM_FUNC_FLASH_SELECT_XIP_READ_MODE
    movs r1, #RT_FLAG_FUNC_ARM_SEC
    blx r3
    mov r12, r0
    // flash_select_xip_read_mode(EBh quad, the boot ROM's clock divider)
    movs r1, #BRINGUP_XIP_CLKDIV
    movs r0, #XIP_MODE_EBH_QUAD
    blx r12
    pop {pc}

.global literals
literals:
.ltorg

.end
