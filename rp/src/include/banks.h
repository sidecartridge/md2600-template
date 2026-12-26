/**
 * File: banks.h
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Bank switching on the bus engine, schemes as data
 * (BankScheme): read hotspots, hotspots with A12 low, on-cartridge RAM,
 * slices, FE's stack trick and DPC+'s data fetchers; every scheme served is
 * in docs/schemes/README.md. Watchers (pio2) report the hotspot reads, one
 * per group of hotspots, or core 1 reads the pins itself, and core 1 gives
 * the address state machine the new bank's base (see banks.c).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/banks.h at commit fb74bc6, unchanged.
 */

#ifndef BANKS_H
#define BANKS_H

#include <stdbool.h>
#include <stdint.h>

#define BANKS_GROUPS_MAX 3  // hotspot watchers a scheme may use

typedef struct {
  const char* name;
  uint32_t banks;      // 4 KB banks, or with slices the slices
  uint32_t first;      // A0-A11 of bank 0's hotspot (banks_hotspot)
  uint32_t groupBits;  // a watcher's group: 2^groupBits hotspots, aligned
  uint32_t groups;     // watchers, one group each
  // 0: whole 4 KB banks. Otherwise the window is four 1 KB quarters and
  // each group selects the slice its quarters show: group g's quarters g *
  // quarters to (g + 1) * quarters - 1, slice n by its group's hotspot n.
  // The top of the window shows the last slice, fixed (E0: 1 KB slices, its
  // hotspots in the fixed quarter; 3F: 2 KB, the fixed half).
  uint32_t quarters;
  // From one group's first hotspot to the next's; 0: the groups one after
  // the other (2^groupBits). Bank n is hotspot n % 2^groupBits of group
  // n / 2^groupBits.
  uint32_t groupStep;
  // Whole banks: the bank at power-on, served first. Slices: each group's
  // slice at power-on, 4 bits a group (E0: 4, 5, 6 as Stella, 0x654).
  uint32_t start;
  // 1: one hotspot, `first`, and each access maps the next bank, the last
  // wrapping to bank 0 (F0); `banks` a power of two.
  uint32_t counter;
  // Nonzero: the hotspots have A12 low (outside the cartridge), and an
  // access with CE low maps bank n when its A0-A11 & lowMask equal bank n's
  // hotspot's (UA, 0840: groupBits 0, groupStep apart). No group watchers.
  uint32_t lowMask;
  // On-cartridge RAM (0: none; whole banks, with the drive mask): ramSize
  // bytes, a power of two, written at A0-A11 ramWrite + n (never driven)
  // and read at ramRead + n, in every bank; both ports aligned to ramSize.
  // The Superchip: 128 at $000 and $080; FA: 256 at $000 and $100; CV: 1 KB
  // at $400 and $000.
  uint32_t ramSize;
  uint32_t ramWrite;
  uint32_t ramRead;
  // 1: the RAM starts with the file's bytes at its read port (CV's 4 KB
  // files carry it); otherwise 0.
  uint32_t ramFromFile;
  // Nonzero: the bank or slice comes off the data bus at this A0-A11 with
  // A12 low; no hotspot watchers. Slices (3F: $03F): group 0's slice is the
  // value written there, modulo the slices (a power of two). Whole banks
  // with valueNext (FE: $1FE, the stack): after any access there, the data
  // of the next bus cycle, shifted right by valueShift and XORed with
  // valueXor, modulo the banks (a power of two), switched as that cycle
  // ends.
  uint32_t valueAddr;
  uint32_t valueNext;
  uint32_t valueShift;
  uint32_t valueXor;
  // Addresses the console writes (DPC+'s registers, with A12 high): never
  // driven, in every bank. 0: none.
  uint32_t regWrite;
  uint32_t regWriteSize;
  // 1: DPC+'s data fetchers (banks_setDisplay first): reads of $008-$00F
  // return display[counter] and advance it; DFxLOW, DFxHI, DFxWRITE and
  // DFxPUSH written at $028-$07F.
  uint32_t dpc;
} BankScheme;

#define BANKS_SC_RAM 128U  // the Superchip's
#define BANKS_SC_READ_PORT 0x80U

// The RAM's writes, read over SWD: written, and stays on a write-port
// address too short to be a write (transients, none written).
typedef struct {
  uint32_t writes;
  uint32_t rejects;
} ScStats;

extern volatile ScStats vcsromSuperchip;

// Bank `bank`'s hotspot (A0-A11).
static inline uint32_t banks_hotspot(const BankScheme* scheme, uint32_t bank) {
  if (scheme->counter != 0) return scheme->first;
  const uint32_t size = 1U << scheme->groupBits;
  const uint32_t step = scheme->groupStep != 0 ? scheme->groupStep : size;
  return scheme->first + ((bank >> scheme->groupBits) * step) +
         (bank & (size - 1U));
}

// $FFF8-$FFF9: 2 banks.
extern const BankScheme banksF8;
// $FFF6-$FFF9: 4 banks.
extern const BankScheme banksF6;
// $FFF4-$FFFB: 8 banks.
extern const BankScheme banksF4;
// F8, F6 and F4 with a Superchip.
extern const BankScheme banksF8SC;
extern const BankScheme banksF6SC;
extern const BankScheme banksF4SC;
// $FFE0-$FFEF: 16 banks.
extern const BankScheme banksEF;
// $FFC0-$FFDF: 32 banks.
extern const BankScheme banksDF;
// EF and DF with a Superchip.
extern const BankScheme banksEFSC;
extern const BankScheme banksDFSC;
// CBS RAM+ (FA): 3 banks, 256 bytes of RAM.
extern const BankScheme banksFA;
// CommaVid (CV): no banks, 1 KB of RAM.
extern const BankScheme banksCV;
// $FF80-$FFBF: 64 banks.
extern const BankScheme banksBF;
// $FFF0-$FFF1 banks 0-1, $FFF8-$FFF9 banks 2-3; starts in bank 1 (Coleco's
// Tarzan prototype).
extern const BankScheme banksJANE;
// 16 banks; each access to $FFF0 maps the next; starts in bank 15
// (Dynacom's MegaBoy).
extern const BankScheme banksF0;
// 2 banks; an access to $0220 maps bank 0, $0240 bank 1, decoded as A12 low
// and A9, A6, A5 (Stella's `address & $1260`: $02A0, $02C0 too).
extern const BankScheme banksUA;
// 2 banks; an access to $0800 maps bank 0, $0840 bank 1, decoded as A12
// low, A11 high and A6 (Stella's `address & $1840`: all of $0800-$0FFF).
extern const BankScheme banks0840;

// Parker Brothers' 8 KB (E0): eight 1 KB slices; $FFE0-$FFE7 select the
// slice in $F000-$F3FF, $FFE8-$FFEF in $F400-$F7FF, $FFF0-$FFF7 in
// $F800-$FBFF; $FC00-$FFFF is slice 7.
extern const BankScheme banksE0;
// Tigervision (3F): 2 KB slices, the last one fixed at $F800-$FFFF; a write
// of n to $003F (A12 low) shows slice n at $F000-$F7FF. Stella switches on a
// write to any of $0000-$003F, but this board cannot tell a write from a
// read, and Polaris reads the TIA's collisions at $00-$05: only $3F, which
// every 3F game tried uses (Polaris, Espial, Miner 2049er, Springer).
extern const BankScheme banks3F;
// Activision (FE): two 4 KB banks. The cartridge watches for $01FE (the
// stack, A12 low) and latches D5-D7 of the next bus cycle, inverted: a JSR
// at the top of the stack pushes its return address's low byte to $01FE,
// then fetches the target's high byte ($Fx: bank 0, $Dx: bank 1); an RTS
// pulls from $01FE, then the return address's high byte from $01FF.
extern const BankScheme banksFE;
// DPC+ (the Harmony cartridge's, without its ARM code): six 4 KB banks
// switched by reads of $FF6-$FFB, starting in bank 5, and its 8 data
// fetchers over 4 KB of display RAM (see banks.c). The ROM file is a DPC+
// image: 3 KB of ARM driver, the banks, 4 KB of display data, 1 KB of
// frequencies.
extern const BankScheme banksDPCP;
#define BANKS_DPC_DISPLAY 4096U
#define BANKS_DPC_FETCHERS 8U
// The display data's initial bytes (BANKS_DPC_DISPLAY), before banks_start.
void banks_setDisplay(const uint8_t* data);
// The display RAM as it is now (the bench's expected bytes).
const uint8_t* banks_dpcDisplay(void);

typedef struct {
  uint32_t reads;         // fetcher reads seen (each advanced its counter)
  uint32_t writes;        // register writes acted on
  uint32_t ignored;       // register writes not in the subset
  uint32_t rejects;       // stays on a register too short
  uint32_t rejectAddr;    // the last of them: its A0-A11, CE
  uint32_t rejectCycles;  // and how long core 1 saw it
} DpcStats;

extern volatile DpcStats vcsromDpc;

#define BANKS_F4_COUNT 8

// Read over SWD.
typedef struct {
  uint32_t switches;  // bank switches made
  uint32_t current;   // the bank mapped last (slices: one per 4 bits)
  uint32_t strays;    // hotspot reports outside the banks (none expected)
} BankStats;

extern volatile BankStats vcsromBanks;

// Start bank switching over `banks`, the scheme's 4 KB banks one after the
// other in SRAM, ROMEMUL_BANK_BYTES aligned, bank 0 first, the scheme's
// start bank already served. With slices `banks` holds one frame per slice
// instead: frame n shows slice n in every quarter but the last, which shows
// the last slice. Claims the scheme's watchers on pio2 and core 1 (with
// slices also the quarter state machine, romemul_quarterStart). Returns
// false when the scheme does not fit or a resource is not available.
bool banks_start(const void* banks, const BankScheme* scheme);

#if defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)
// The page work (VCSROM_PAGEWORK; the schemes switchLoop serves): a function
// of the host's that core 1 calls right after each switch to bank 0, once
// the bank's base is written (banks.c: pageWorkLoop). While it runs core 1
// switches nothing and captures nothing: the ROM reads no hotspot and sends
// nothing from its switch to bank 0 until the work is over. The function
// and all it calls run from SRAM, on core 1's stack (the SDK's,
// PICO_CORE1_STACK_SIZE: 2 KB), and never block. NULL, as at the start, is
// no work; it may be set at any time, before or after banks_start.
typedef void (*BanksPageWork)(void);
void banks_setPageWork(BanksPageWork work);

// Read over SWD.
typedef struct {
  uint32_t calls;       // runs of the work
  uint32_t maxCycles;   // the longest, in clk_sys cycles
  uint32_t lastCycles;  // the last
  uint32_t late;        // runs that ended with a hotspot report waiting
} PageWorkStats;

extern volatile PageWorkStats vcsromPageWork;
#endif

#endif  // BANKS_H
