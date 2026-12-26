/**
 * File: romemul.h
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The cartridge bus engine: PIO and DMA serve a 4 KB ROM from
 * SRAM on the Atari 2600's cartridge port.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/romemul.h at commit 154da13, unchanged.
 */

#ifndef ROMEMUL_H
#define ROMEMUL_H

#include <stdbool.h>
#include <stdint.h>

#define ROMEMUL_ROM_SIZE 4096

// What the engine serves an address from: a byte, or with the drive mask
// (VCSROM_MASK, a ROM file with a scheme) a 16-bit entry: the byte in bits
// 0-7 and its pin directions in bits 8-15 ($FF driven, $00 never: a hotspot
// games write). A bank is ROMEMUL_ROM_SIZE entries, ROMEMUL_BANK_BYTES long
// and aligned to it; its SRAM address >> ROMEMUL_BASE_SHIFT is its base.
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
#define ROMEMUL_BASE_SHIFT 13
typedef uint16_t RomemulEntry;
#else
#define ROMEMUL_BASE_SHIFT 12
typedef uint8_t RomemulEntry;
#endif
#define ROMEMUL_BANK_BYTES (1U << ROMEMUL_BASE_SHIFT)
#define ROMEMUL_ENTRY_BYTE(entry) ((uint8_t)(entry))

// Start serving `rom`, a 4 KB ROM's copy in SRAM: ROMEMUL_ROM_SIZE
// RomemulEntry, aligned to ROMEMUL_BANK_BYTES. Claims two state machines
// (one on pio0, one on pio1) and two DMA channels. Returns false when a
// resource is not available or `rom` is not aligned.
bool romemul_start(const RomemulEntry* rom);

// Stop serving: D0-D7 back to inputs first, then the state machines and the
// DMA channels stopped and released.
void romemul_stop(void);

// Watch for the console reading `addr` (A0-A11): claims a state machine on
// the address PIO that pushes an event each time the bus arrives at it.
// Returns the state machine, or -1. It reads the pins only: serving is not
// affected.
int romemul_watchStart(uint32_t addr);

// How many times the bus arrived at the watched address since the last call.
uint32_t romemul_watchTake(int watchSm);

// Bank switching. The PIO the hotspot watchers run on (its GPIO base 0).
#define ROMEMUL_HOTSPOT_PIO pio2

// Watch a group of 2^bits hotspots, the A0-A11 addresses `first` to
// `first + 2^bits - 1` (`first` a multiple of 2^bits, `bits` 1 to
// ROMEMUL_HOTSPOT_BITS_MAX): claims a state machine on ROMEMUL_HOTSPOT_PIO
// that pushes the address each time the console reads one of them (its RX
// FIFO). Every group on the PIO has the width of the first one started (the
// program is loaded with it). Returns the state machine, or -1.
#define ROMEMUL_HOTSPOT_BITS_MAX 7
int romemul_hotspotGroupStart(uint32_t first, uint32_t bits);

// A group of four (romemul_hotspotGroupStart with 2 bits).
int romemul_hotspotStart(uint32_t first);

// Watch the bus with CE (A12) low, for schemes whose hotspots are outside
// the cartridge (UA, 0840): claims a state machine on ROMEMUL_HOTSPOT_PIO
// that pushes A0-A11 once per stretch of CE low, sampled ~300 ns after CE
// falls and confirmed ~40 ns later (its RX FIFO; core 1 decodes them).
// Returns the state machine, or -1.
int romemul_lowWatchStart(void);

// Bus stuffing (a build with VCSROM_STUFF: the data state machine parks
// while CE is low). After romemul_start: claims a state machine on pio1 that
// pulls D0-D7's zero bits low in a stuffed write cycle (a 6507 write to the
// TIA's mirror $40-$7F), its watcher on ROMEMUL_HOTSPOT_PIO and a DMA channel
// for the stream of bytes. Returns false when a resource is not available.
bool romemul_stuffStart(void);

// The bytes to stuff, one per stuffed write, from the next one on (the
// stream restarts). `bytes` must stay valid while it plays. Past its end
// nothing is pulled low (the TIA gets the 6507's $FF).
void romemul_stuffStream(const uint8_t* bytes, uint32_t count);

// The stuff watcher on or off (the bench turns it off while it drives the
// bus with addresses that are not stuffed writes).
void romemul_stuffWatch(bool enabled);

// The stream's bytes not yet taken by the stuff state machine's FIFO.
uint32_t romemul_stuffLeft(void);

// The stuff state machine's TX FIFO level (the stream's bytes waiting).
uint32_t romemul_stuffFifoLevel(void);

// Where to write a new bank's base: the address state machine's TX FIFO.
// Writing (bank's SRAM address >> ROMEMUL_BASE_SHIFT) there makes the engine
// look up every address from its next sample in that bank. NULL before
// romemul_start.
volatile uint32_t* romemul_baseFifo(void);

// Slices (a build with VCSROM_SLICES): the window as four 1 KB quarters
// (A10-A11), each served from its own base. `table` holds the four bases
// (an 8 KB frame's SRAM address >> ROMEMUL_BASE_SHIFT, quarter 0 first),
// 16-byte aligned. After romemul_start: claims a state machine on pio1 that
// reports each change of quarter, and two DMA channels that copy that quarter's
// base into the address state machine. Returns false when a resource is not
// available.
#define ROMEMUL_QUARTERS 4
bool romemul_quarterStart(const volatile uint32_t* table);

// After a table word changed: write romemul_quarterRefreshWord() into
// romemul_quarterRefreshFifo(), and the current quarter's base is given again
// (the console may be running from the quarter that changed). NULL before
// romemul_quarterStart.
volatile uint32_t* romemul_quarterRefreshFifo(void);
uint32_t romemul_quarterRefreshWord(void);

// Slow the engine's two state machines down: their clock is clk_sys divided
// by intPart + frac/256 (1 + 0/256 is full speed). For the margin sweep only:
// it changes live, while the console runs.
void romemul_setClkdiv(uint16_t intPart, uint8_t frac);

#endif  // ROMEMUL_H
