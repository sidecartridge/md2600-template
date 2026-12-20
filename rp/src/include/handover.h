/**
 * File: handover.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The hand-over: how a firmware takes the running console from
 * the ROM it serves and gives it to another image with no power cycle. The
 * port has no reset line, so the ROM's program leaves the cartridge first:
 * the board writes the go word, the program copies a routine to its RAM and
 * runs it there, the routine reads the trigger's address once, and the 6507
 * stays in RAM for HANDOVER_WAIT_CYCLES before it jumps through the reset
 * vector of whatever ROM is served by then. The 6507's side:
 * target/atari2600/src/handover.inc; tools/dev/handover_check.py checks the
 * two agree. The page: docs/handover.md.
 *
 * This header has the contract and the two steps every firmware shares: the
 * go word's write (handover_go, inlined) and the timed watch for the trigger
 * (handover_waitTrigger, handover.c). The rest is each firmware's: when it
 * asks, what a missing trigger means, the change of image. What a firmware
 * does with them:
 *  - Calls handover_go on the bank the program checks from, once all it must
 *    do before the change is done: the trigger comes within a frame.
 *  - Then, and only then, calls handover_waitTrigger: it watches for A0-A11
 *    = HANDOVER_TRIGGER_ADDR with CE high, held HANDOVER_STAY_NS: the address
 *    lines pass through other addresses as they change (a bank-switching ROM
 *    reads its hotspots from the same page), and a read holds about 840 ns,
 *    500 of them settled.
 *  - On the trigger, changes images at once. The next ROM must be served
 *    inside the wait: 276 ms.
 * In this repository the build with VCSROM_HANDOVER does it (main.c), with
 * the hand-over test ROM, and reboots into itself.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/handover.h at commit 154da13, unchanged.
 */

#ifndef HANDOVER_H
#define HANDOVER_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"

// The go word: the served ROM's entry for $FEF4 (in the mark page), as an
// index from the bank's first entry, and the value that means "go". Any
// other value: "stay". An entry is a byte, or with the drive mask 16 bits
// whose high byte is the pins' directions (romemul.h): write the value with
// that byte kept driven, as the command channel writes its reply page.
#define HANDOVER_GO_OFFSET 0xEF4U
#define HANDOVER_GO_VALUE 0xA5U

// The trigger: A0-A11 of the routine's one cartridge read ($1FF0), with CE
// high, and how long the address must hold to be taken for it.
#define HANDOVER_TRIGGER_ADDR 0xFF0U
#define HANDOVER_STAY_NS 300U

// The 6507's cycles from the trigger's read to the reset vector's low
// byte's: 276 ms at NTSC's 1,193,182 Hz, 278 at PAL's 1,182,298.
#define HANDOVER_WAIT_CYCLES 329221U

// The routine, as the 6507 runs it from its RAM at HANDOVER_RAM_ADDR, for a
// firmware that builds its ROM in C:
//   lda $1FF0 / ldy #0 / ldx #0 / dex / bne / dey / bne / jmp ($1FFC)
#define HANDOVER_RAM_ADDR 0xE0U
#define HANDOVER_ROUTINE_BYTES 16U
#define HANDOVER_ROUTINE                           \
  {0xAD, 0xF0, 0x1F, 0xA0, 0x00, 0xA2, 0x00, 0xCA, \
   0xD0, 0xFD, 0x88, 0xD0, 0xF8, 0x6C, 0xFC, 0x1F}

// The go word as the engine serves it: the value, and with the drive mask
// its pins driven.
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
#define HANDOVER_ENTRY_DRIVEN 0xFF00U
#define HANDOVER_GO_ENTRY \
  ((RomemulEntry)(HANDOVER_ENTRY_DRIVEN | HANDOVER_GO_VALUE))
#else
#define HANDOVER_GO_ENTRY ((RomemulEntry)HANDOVER_GO_VALUE)
#endif

// Write "go" into `bank`, the served bank the program checks from (its
// first entry). Always inlined: a page work calls it from SRAM on core 1,
// where nothing may be fetched from flash. To take it back (no trigger came,
// and the firmware stays), write the entry that was there before.
static inline __attribute__((always_inline)) void handover_go(
    volatile RomemulEntry* bank) {
  bank[HANDOVER_GO_OFFSET] = HANDOVER_GO_ENTRY;
}

// Watch for the trigger: true as soon as A0-A11 = HANDOVER_TRIGGER_ADDR with
// CE high has held HANDOVER_STAY_NS, false after `waitUs` microseconds
// without it. Call it only after handover_go: at a power-on the address
// lines wander, and a ROM that starts at $FFF0 reads the trigger's address
// at every reset. It masks the calling core's interrupts while it watches
// (an interrupt between two samples would let a passing address count as
// held, or hide the read) and leaves them as they were. It runs from SRAM,
// calls nothing, and reads its time from the timer's register: a firmware
// may call it with its flash unreadable.
bool handover_waitTrigger(uint32_t waitUs);

#endif  // HANDOVER_H
