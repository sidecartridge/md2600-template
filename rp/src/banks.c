/**
 * File: banks.c
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Bank switching from a scheme's data (see banks.h). The
 * console's read of a hotspot reaches its group's watcher about 130 ns after
 * the address settles (its debounce); core 1, spinning on the watchers'
 * FIFOs from SRAM, writes the bank's base into the address state machine's
 * TX FIFO, which takes it before its next sample. The 6507's next bus cycle
 * comes about 840 ns after the hotspot's: tools/dev/swd.py bench measures
 * how much of that the switch uses.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/banks.c at commit fb74bc6, unchanged.
 */

#include "include/banks.h"

#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "hardware/structs/m33.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "include/romemul.h"
#include "pico/multicore.h"
#if defined(VCSROM_CHANNEL) && (VCSROM_CHANNEL != 0)
#include "include/channel.h"
#endif

// The page work (banks.h) is built in: 1 or 0.
#if defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)
#define BANKS_PAGEWORK 1
#else
#define BANKS_PAGEWORK 0
#endif

#define HOTSPOT_GROUP_BITS_F8 1  // groups of two: $FF6-7, $FF8-9
#define HOTSPOT_GROUP_BITS_F4 2  // groups of four: $FF4-7, $FF8-B
#define HOTSPOT_GROUP_BITS_E0 3  // groups of eight: $FE0-7, $FE8-F, $FF0-7
#define HOTSPOT_GROUP_BITS_EF 4  // one group of 16: $FE0-$FEF
#define HOTSPOT_GROUP_BITS_DF 5  // one group of 32: $FC0-$FDF
#define HOTSPOT_GROUP_BITS_BF 6  // one group of 64: $F80-$FBF
#define EF_BANKS 16
#define DF_BANKS 32
#define BF_BANKS 64
#define DF_START 15
#define SC_MANY_START 15  // EFSC and DFSC
#define FA_BANKS 3
#define FA_RAM 256U
#define CV_RAM 1024U
#define JANE_GROUP_STEP 8  // $FF0-1, then $FF8-9
#define F0_BANKS 16
#define UA_STEP 0x20U   // $0220, $0240
#define UA_MASK 0x260U  // A9, A6, A5 (A12 low: CE)
#define EB_STEP 0x40U   // 0840: $0800, $0840
#define EB_MASK 0x840U  // A11, A6 (A12 low: CE)
#define E0_SLICES 8
#define E0_GROUPS 3
#define E0_START 0x654U    // slices 4, 5, 6 in quarters 0-2 (Stella's)
#define TIGER_ADDR 0x03FU  // 3F: the A12-low address written

// F8 (and F8SC) start in bank 1, as Stella's getStartBank; the others in 0.
const BankScheme banksF8 = {.name = "F8",
                            .banks = 2,
                            .first = 0xFF8U,
                            .groupBits = HOTSPOT_GROUP_BITS_F8,
                            .groups = 1,
                            .start = 1};
const BankScheme banksF6 = {.name = "F6",
                            .banks = 4,
                            .first = 0xFF6U,
                            .groupBits = HOTSPOT_GROUP_BITS_F8,
                            .groups = 2};
const BankScheme banksF4 = {.name = "F4",
                            .banks = BANKS_F4_COUNT,
                            .first = 0xFF4U,
                            .groupBits = HOTSPOT_GROUP_BITS_F4,
                            .groups = 2};
// EF, DF and BF start where Stella starts them (homebrew, written against
// emulators): banks 1, 15 and 1.
const BankScheme banksF8SC = {.name = "F8SC",
                              .banks = 2,
                              .first = 0xFF8U,
                              .groupBits = HOTSPOT_GROUP_BITS_F8,
                              .groups = 1,
                              .start = 1,
                              .ramSize = BANKS_SC_RAM,
                              .ramRead = BANKS_SC_READ_PORT};
const BankScheme banksF6SC = {.name = "F6SC",
                              .banks = 4,
                              .first = 0xFF6U,
                              .groupBits = HOTSPOT_GROUP_BITS_F8,
                              .groups = 2,
                              .ramSize = BANKS_SC_RAM,
                              .ramRead = BANKS_SC_READ_PORT};
const BankScheme banksF4SC = {.name = "F4SC",
                              .banks = BANKS_F4_COUNT,
                              .first = 0xFF4U,
                              .groupBits = HOTSPOT_GROUP_BITS_F4,
                              .groups = 2,
                              .ramSize = BANKS_SC_RAM,
                              .ramRead = BANKS_SC_READ_PORT};
const BankScheme banksEF = {.name = "EF",
                            .banks = EF_BANKS,
                            .first = 0xFE0U,
                            .groupBits = HOTSPOT_GROUP_BITS_EF,
                            .groups = 1,
                            .start = 1};
const BankScheme banksDF = {.name = "DF",
                            .banks = DF_BANKS,
                            .first = 0xFC0U,
                            .groupBits = HOTSPOT_GROUP_BITS_DF,
                            .groups = 1,
                            .start = DF_START};
// EF and DF with a Superchip; both start in bank 15 (Stella's EFSC
// overrides EF's 1; DFSC keeps DF's 15).
const BankScheme banksEFSC = {.name = "EFSC",
                              .banks = EF_BANKS,
                              .first = 0xFE0U,
                              .groupBits = HOTSPOT_GROUP_BITS_EF,
                              .groups = 1,
                              .start = SC_MANY_START,
                              .ramSize = BANKS_SC_RAM,
                              .ramRead = BANKS_SC_READ_PORT};
const BankScheme banksDFSC = {.name = "DFSC",
                              .banks = DF_BANKS,
                              .first = 0xFC0U,
                              .groupBits = HOTSPOT_GROUP_BITS_DF,
                              .groups = 1,
                              .start = SC_MANY_START,
                              .ramSize = BANKS_SC_RAM,
                              .ramRead = BANKS_SC_READ_PORT};
// CBS RAM+: 3 banks at $FF8-$FFA (the group $FF8-$FFB: $FFB a stray),
// starting in bank 2 (Stella's); 256 bytes of RAM written at $000, read at
// $100. Stella's code leaves out the data-bus condition its notes give (D0
// of the access 1), so any access switches.
const BankScheme banksFA = {.name = "FA",
                            .banks = FA_BANKS,
                            .first = 0xFF8U,
                            .groupBits = HOTSPOT_GROUP_BITS_F4,
                            .groups = 1,
                            .start = FA_BANKS - 1U,
                            .ramSize = FA_RAM,
                            .ramRead = FA_RAM};
// CommaVid: 2 KB of ROM at $800-$FFF, no banks; 1 KB of RAM read at $000,
// written at $400, starting as the file's (a 4 KB file carries it).
const BankScheme banksCV = {.name = "CV",
                            .banks = 1,
                            .ramSize = CV_RAM,
                            .ramWrite = CV_RAM,
                            .ramFromFile = 1};
const BankScheme banksBF = {.name = "BF",
                            .banks = BF_BANKS,
                            .first = 0xF80U,
                            .groupBits = HOTSPOT_GROUP_BITS_BF,
                            .groups = 1,
                            .start = 1};
const BankScheme banksJANE = {.name = "JANE",
                              .banks = 4,
                              .first = 0xFF0U,
                              .groupBits = HOTSPOT_GROUP_BITS_F8,
                              .groups = 2,
                              .groupStep = JANE_GROUP_STEP,
                              .start = 1};
// The watcher's group is $FF0-$FF1 (two at least); $FF1 is a stray.
const BankScheme banksF0 = {.name = "F0",
                            .banks = F0_BANKS,
                            .first = 0xFF0U,
                            .groupBits = HOTSPOT_GROUP_BITS_F8,
                            .groups = 1,
                            .start = F0_BANKS - 1U,
                            .counter = 1};
const BankScheme banksUA = {.name = "UA",
                            .banks = 2,
                            .first = 0x220U,
                            .groupStep = UA_STEP,
                            .lowMask = UA_MASK};
const BankScheme banks0840 = {.name = "0840",
                              .banks = 2,
                              .first = 0x800U,
                              .groupStep = EB_STEP,
                              .lowMask = EB_MASK};
const BankScheme banksE0 = {.name = "E0",
                            .banks = E0_SLICES,
                            .first = 0xFE0U,
                            .groupBits = HOTSPOT_GROUP_BITS_E0,
                            .groups = E0_GROUPS,
                            .quarters = 1,
                            .start = E0_START};
// 3F: the file's 2 KB slices (the build's count), group 0 the two quarters
// of $F000-$F7FF, starting with slice 0 (Stella's).
#ifdef VCSROM_SCHEME_BANKS
#define TIGER_SLICES VCSROM_SCHEME_BANKS
#else
#define TIGER_SLICES 4
#endif
const BankScheme banks3F = {.name = "3F",
                            .banks = TIGER_SLICES,
                            .groups = 1,
                            .quarters = 2,
                            .valueAddr = TIGER_ADDR};
// FE: Activision's patent latches D5-D7 of the cycle after $01FE, inverted
// (Stella: the lowest bit picks the bank); bank 0 at power-on, as Stella.
#define FE_ADDR 0x1FEU
#define FE_SHIFT 5U
#define FE_XOR 7U
const BankScheme banksFE = {.name = "FE",
                            .banks = 2,
                            .valueAddr = FE_ADDR,
                            .valueNext = 1,
                            .valueShift = FE_SHIFT,
                            .valueXor = FE_XOR};
// DPC+: banks 0-5 at $FF6-$FFB in two watchers of four ($FF4-$FF7, of which
// $FF4-$FF5 are strays, and $FF8-$FFB); the registers written at $028-$07F.
#define DPC_BANKS 6U
#define DPC_FIRST 0xFF6U
#define DPC_START 5U
#define DPC_REG_WRITE 0x028U
#define DPC_REG_END 0x080U
const BankScheme banksDPCP = {.name = "DPCP",
                              .banks = DPC_BANKS,
                              .first = DPC_FIRST,
                              .groupBits = HOTSPOT_GROUP_BITS_F4,
                              .groups = 2,
                              .start = DPC_START,
                              .regWrite = DPC_REG_WRITE,
                              .regWriteSize = DPC_REG_END - DPC_REG_WRITE,
                              .dpc = 1};

volatile BankStats vcsromBanks;

static int groupSm[BANKS_GROUPS_MAX] = {-1, -1, -1};
// A group's report minus its base is the bank (whole banks).
static uint32_t groupBase[BANKS_GROUPS_MAX];
static uint32_t groupCount;
static uint32_t firstHotspot;
static uint32_t firstBase;
static uint32_t bankCount;
static volatile uint32_t* baseFifo;

// Slices: the base each quarter shows (romemul_quarterStart, which wants it
// 16-byte aligned), and what a group's watcher reports.
#define QUARTER_TABLE_ALIGN 16
#define QUARTER_BYTES (ROMEMUL_ROM_SIZE / ROMEMUL_QUARTERS)
static volatile uint32_t quarterBase[ROMEMUL_QUARTERS]
    __attribute__((aligned(QUARTER_TABLE_ALIGN)));
static uint32_t groupBits;
static uint32_t quartersPerGroup;
static volatile uint32_t* refreshFifo;
static uint32_t refreshWord;
#define SLICE_REPORT_BITS 4  // vcsromBanks.current: a quarter's slice

// Core 1 with slices: wait for a hotspot read, point its group's quarters at
// the slice's frame, and have the quarter state machine give the current
// quarter's base again (the console may run from a quarter that changed).
static void __no_inline_not_in_flash_func(sliceLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  uint32_t allEmpty = 0;
  for (uint32_t group = 0; group < groupCount; group++) {
    allEmpty |= 1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[group]);
  }
  const uint32_t groupMask = (1U << groupBits) - 1U;
  while (true) {
    const uint32_t ready = ~pio->fstat & allEmpty;
    if (ready == 0) continue;
    const uint watcher = (uint)__builtin_ctz(ready) - PIO_FSTAT_RXEMPTY_LSB;
    const uint32_t offset = pio->rxf[watcher] - firstHotspot;
    const uint32_t group = offset >> groupBits;
    const uint32_t slice = offset & groupMask;
    if (group >= groupCount || slice >= bankCount) {
      vcsromBanks.strays++;
      continue;
    }
    for (uint32_t quarter = group * quartersPerGroup;
         quarter < (group + 1) * quartersPerGroup; quarter++) {
      quarterBase[quarter] = firstBase + slice;
    }
    // The table word in SRAM before the refresh reaches the PIO.
    __dmb();
    *refreshFifo = refreshWord;
    const uint32_t shift = group * SLICE_REPORT_BITS;
    vcsromBanks.current =
        (vcsromBanks.current & ~(groupMask << shift)) | (slice << shift);
    vcsromBanks.switches++;
  }
}

static bool slicesStart(const BankScheme* scheme) {
  const uint32_t sliceMask = (1U << SLICE_REPORT_BITS) - 1U;
  if (scheme->quarters * scheme->groups >= ROMEMUL_QUARTERS ||
      scheme->groups > BANKS_GROUPS_MAX) {
    return false;
  }
  groupBits = scheme->groupBits;
  quartersPerGroup = scheme->quarters;
  uint32_t current = 0;
  for (uint32_t quarter = 0; quarter < ROMEMUL_QUARTERS; quarter++) {
    const uint32_t group = quarter / quartersPerGroup;
    // The fixed quarters are the same in every frame: frame 0's.
    const uint32_t slice =
        group < scheme->groups
            ? (scheme->start >> (group * SLICE_REPORT_BITS)) & sliceMask
            : 0;
    quarterBase[quarter] = firstBase + slice;
    if (group < scheme->groups) {
      current |= slice << (group * SLICE_REPORT_BITS);
    }
  }
  vcsromBanks.current = current;
  if (!romemul_quarterStart(quarterBase)) return false;
  refreshFifo = romemul_quarterRefreshFifo();
  refreshWord = romemul_quarterRefreshWord();
  return true;
}

// A watcher has a report (`fstat` shows which): map its bank. Group 0's
// report first; otherwise group 1 has one (at most two). Returns the bank
// asked for (a stray's is not below bankCount).
static __force_inline uint32_t switchOnReport(PIO pio, uint32_t fstat,
                                              uint32_t emptyGroup0) {
  const uint32_t group = (fstat & emptyGroup0) ? 1U : 0U;
  const uint32_t bank = pio->rxf[groupSm[group]] - groupBase[group];
  if (bank < bankCount) {
    *baseFifo = firstBase + bank;
    vcsromBanks.current = bank;
    vcsromBanks.switches++;
  } else {
    vcsromBanks.strays++;
  }
  return bank;
}

#if BANKS_PAGEWORK
// The page work (banks.h): core 0 sets it, core 1 calls it.
volatile PageWorkStats vcsromPageWork;
static volatile BanksPageWork pageWork;

void banks_setPageWork(BanksPageWork work) { pageWork = work; }

// After a switch to `bank`: is the host's work due? Bank 0's is its moment.
static __force_inline bool pageWorkDue(uint32_t bank) {
  return bank == 0 && pageWork != NULL;
}
#else
static __force_inline bool pageWorkDue(uint32_t bank) {
  (void)bank;
  return false;
}
#endif

// Core 1: wait for a hotspot read, switch the bank. Runs from SRAM: an XIP
// cache miss would cost more than the switch's whole budget. With the
// command channel it also captures the command page (channel.h). With
// VCSROM_PAGEWORK it returns after a switch to bank 0 when the host has a
// page work, and pageWorkLoop comes back in once the work is done: the work
// is not called from here, because a call inside the loop made the compiler
// load the loop's variables again on every report (without the channel,
// nine instructions more before the base was written).
static void __no_inline_not_in_flash_func(switchLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  uint32_t empty[BANKS_GROUPS_MAX] = {0};
  uint32_t allEmpty = 0;
  for (uint32_t group = 0; group < groupCount; group++) {
    empty[group] = 1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[group]);
    allEmpty |= empty[group];
  }
#if defined(VCSROM_CHANNEL) && (VCSROM_CHANNEL != 0)
  // With the page work pageWorkLoop has started core 1's cycle counter:
  // entered again after every run, this function stays out of the flash.
  if (!BANKS_PAGEWORK) channel_core1Init();
  while (true) {
    const uint32_t fstat = pio->fstat;
    if ((fstat & allEmpty) != allEmpty &&
        pageWorkDue(switchOnReport(pio, fstat, empty[0]))) {
      return;
    }
    channel_capture();
  }
#else
  while (true) {
    const uint32_t fstat = pio->fstat;
    if ((fstat & allEmpty) == allEmpty) continue;
    if (pageWorkDue(switchOnReport(pio, fstat, empty[0]))) return;
  }
#endif
}

#if BANKS_PAGEWORK
// Core 1 with the page work: the switching loop, and each time it comes
// back (a switch to bank 0, its base written, a work set) the host's work.
// The work's length is kept, and whether a hotspot was read before it ended
// (that report is served on the way back into the loop, late).
static void __no_inline_not_in_flash_func(pageWorkLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  uint32_t allEmpty = 0;
  for (uint32_t group = 0; group < groupCount; group++) {
    allEmpty |= 1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[group]);
  }
  // Core 1's cycle counter: the work's length, and the channel's dwell.
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  while (true) {
    switchLoop();
    const BanksPageWork work = pageWork;
    if (work == NULL) continue;  // taken away since
    const uint32_t start = m33_hw->dwt_cyccnt;
    work();
    const uint32_t took = m33_hw->dwt_cyccnt - start;
    vcsromPageWork.lastCycles = took;
    if (took > vcsromPageWork.maxCycles) vcsromPageWork.maxCycles = took;
    vcsromPageWork.calls++;
    if ((pio->fstat & allEmpty) != allEmpty) vcsromPageWork.late++;
  }
}
#endif

#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
// On-cartridge RAM (banks.h: the Superchip, FA, CV): no R/W line, so a
// write is known by its address (the write port with CE high, never driven:
// the drive mask; the Superchip's $000-$07F), and its byte is
// on D0-D7 only in the cycle's second half, until the address changes. Core
// 1 reads both buses through SIO (no SRAM access), as the UnoCart does: while
// the address holds, it samples D0-D7 then checks the address again (a data
// sample counts only when the address still matched after it), and when the
// address changes it keeps the last sample. A stay shorter than
// SC_DWELL_NS is a transient (the lines skew) and writes nothing; one longer
// than SC_PARK_NS (the bus parked: no console) writes once.
#define SC_ADDR_CE ((0xFFFU << ADDR_GPIO_BASE) | (1U << CE_GPIO))
#define SC_ADDR_BITS 0xFFFU
#define SC_DATA_MASK 0xFFU  // D0-D7: GPIO 32-39
#define SC_DRIVEN 0xFF00U   // an entry's directions: driven
#define SC_DWELL_NS 250U
#define SC_PARK_NS 4000U
#define NS_PER_S 1000000000ULL

volatile ScStats vcsromSuperchip;
static volatile RomemulEntry* scTable;  // bank 0's entries; the others follow
static uint32_t scWriteMask;   // the pins: the write port's address bits, CE
static uint32_t scWriteMatch;  //   and their value there, CE high
static uint32_t scIndexMask;   // a byte's index in the RAM
static uint32_t scReadPort;    // the read port's first A0-A11

// The byte written to RAM `index`: its read port in every bank.
static __force_inline void scWrite(uint32_t index, uint32_t byte) {
  volatile RomemulEntry* entry = scTable + scReadPort + index;
  for (uint32_t bank = 0; bank < bankCount; bank++) {
    *entry = (RomemulEntry)(SC_DRIVEN | byte);
    entry += ROMEMUL_ROM_SIZE;
  }
  vcsromSuperchip.writes++;
}

static void __no_inline_not_in_flash_func(superchipLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  uint32_t empty[BANKS_GROUPS_MAX] = {0};
  uint32_t allEmpty = 0;
  for (uint32_t group = 0; group < groupCount; group++) {
    empty[group] = 1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[group]);
    allEmpty |= empty[group];
  }
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  const uint32_t clk = clock_get_hz(clk_sys);
  const uint32_t dwell = (uint32_t)((uint64_t)SC_DWELL_NS * clk / NS_PER_S);
  const uint32_t park = (uint32_t)((uint64_t)SC_PARK_NS * clk / NS_PER_S);
  const uint32_t writeMask = scWriteMask;
  const uint32_t writeMatch = scWriteMatch;
  const uint32_t indexMask = scIndexMask;
  uint32_t parked = 0;  // a write-port address the bus stays on, CE high
  while (true) {
    const uint32_t fstat = pio->fstat;
    if ((fstat & allEmpty) != allEmpty) switchOnReport(pio, fstat, empty[0]);
    const uint32_t pins = sio_hw->gpio_in;
    if ((pins & writeMask) != writeMatch) {
      parked = 0;
      continue;
    }
    uint32_t held = pins & SC_ADDR_CE;
    if (held == parked) continue;
    uint32_t start = m33_hw->dwt_cyccnt;
    uint32_t last = start;
    uint32_t data = 0;
    bool sampled = false;
    // A long stay that moved straight to another write-port address: the
    // address settling into a write (dropped when a long stay follows), or
    // the write itself (written when only a short one follows: the change
    // at its end passing through a write-port pattern).
    uint32_t pendingHeld = 0;
    uint32_t pendingData = 0;
    while (true) {
      const uint32_t sample = sio_hw->gpio_hi_in;
      const uint32_t now = m33_hw->dwt_cyccnt;
      const uint32_t current = sio_hw->gpio_in & SC_ADDR_CE;
      if (current != held) {
        if ((current & writeMask) != writeMatch) break;
        // Straight to another write-port address: follow it, timed from
        // now, without leaving the loop (core 1 would see it late).
        if (sampled && last - start >= dwell) {
          pendingHeld = held;
          pendingData = data;
        } else {
          vcsromSuperchip.rejects++;
        }
        held = current;
        start = now;
        last = now;
        sampled = false;
        continue;
      }
      data = sample;
      last = now;
      sampled = true;
      if (now - start > park) {
        parked = held;
        break;
      }
    }
    if (sampled && last - start >= dwell) {
      if (pendingHeld != 0) vcsromSuperchip.rejects++;  // it was settling
      scWrite((held >> ADDR_GPIO_BASE) & indexMask, data & SC_DATA_MASK);
    } else if (pendingHeld != 0) {
      vcsromSuperchip.rejects++;  // the short one, at the write's end
      scWrite((pendingHeld >> ADDR_GPIO_BASE) & indexMask,
              pendingData & SC_DATA_MASK);
    } else {
      vcsromSuperchip.rejects++;
    }
  }
}

// Core 1 with a value written (3F): while CE is low on `valueAddr` (the
// 6507 writing it), the sampled byte, once the stay has passed the dwell,
// picks group 0's slice; the table follows each change of it during the
// stay (CE is low: nothing is looked up), so the last sample, the byte the
// 6507 drives at the cycle's end, is in place before CE rises. A stay too
// short (the lines passing through the address) is a stray.
static uint32_t valueMatch;  // the pins: A0-A11 = valueAddr, CE low

// 3F: `slice` into the switched quarters' table words; with `refresh`, the
// current quarter's base given again (the console runs in a switched one).
static __force_inline void showSlice(uint32_t slice, bool refresh) {
  for (uint32_t quarter = 0; quarter < quartersPerGroup; quarter++) {
    quarterBase[quarter] = firstBase + slice;
  }
  if (refresh) {
    __dmb();  // the table word in SRAM before the refresh reaches the PIO
    *refreshFifo = refreshWord;
  }
}

static void __no_inline_not_in_flash_func(valueLoop)(void) {
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  const uint32_t clk = clock_get_hz(clk_sys);
  const uint32_t dwell = (uint32_t)((uint64_t)SC_DWELL_NS * clk / NS_PER_S);
  const uint32_t match = valueMatch;
  const uint32_t sliceMask = bankCount - 1U;
  const uint32_t ceHigh = 1U << CE_GPIO;
  // The first switched quarter past the last: its address's lowest pins.
  const uint32_t switchedEnd = (quartersPerGroup * QUARTER_BYTES)
                               << ADDR_GPIO_BASE;
  const uint32_t addrPins = SC_ADDR_BITS << ADDR_GPIO_BASE;
  uint32_t shown = vcsromBanks.current;
  uint32_t fetch = 0;  // the pins of the last address seen with CE high
  while (true) {
    const uint32_t pins = sio_hw->gpio_in;
    if ((pins & SC_ADDR_CE) != match) {
      if ((pins & ceHigh) != 0) fetch = pins;
      continue;
    }
    // A refresh only when the code switching runs in the switched half (the
    // quarter state machine shows a switched quarter, the last with CE
    // high). From the fixed half, the next address in the switched half is
    // a new quarter: the quarter state machine gives the table's new word
    // then, and a refresh queued with CE low would only make it wait.
    const bool refresh = (fetch & addrPins) < switchedEnd;
    const uint32_t start = m33_hw->dwt_cyccnt;
    bool longEnough = false;
    uint32_t slice = shown;  // the last sample taken with the address held
    while (true) {
      const uint32_t sample = sio_hw->gpio_hi_in;
      const uint32_t now = m33_hw->dwt_cyccnt;
      if ((sio_hw->gpio_in & SC_ADDR_CE) != match) break;
      if (now - start < dwell) continue;
      longEnough = true;
      slice = sample & sliceMask;
      // Code in the fixed half: only sampled here (a table write in the
      // loop would leave no sample of a byte settling just after it); the
      // table is written once the stay ends, a fetch in the fixed half
      // before the switched half is reached. Code in the switched half:
      // written and refreshed now, the base queued before the next fetch.
      if (!refresh || slice == shown) continue;
      showSlice(slice, true);
      shown = slice;
    }
    // Every write counts, the slice changed or not (a test ROM's writes a
    // frame can then be counted exactly).
    if (longEnough) {
      if (slice != shown) {  // the last sample, not yet in the table
        showSlice(slice, refresh);
        shown = slice;
      }
      vcsromBanks.current = shown;
      vcsromBanks.switches++;
    } else {
      vcsromBanks.strays++;
    }
  }
}

// Core 1 with a latch on the next cycle (FE): after a stay on valueAddr
// with CE low (any access: a JSR's push, an RTS's pull), the next bus
// cycle's data picks the bank, which is switched as that cycle ends (the
// patent's one-cycle delay): a JSR's target, or the opcode after an RTS's
// dummy read, is fetched from it. Two accesses in a row on valueAddr (one
// stay of two cycles) decide from the second's data instead, as Stella. A
// cycle is a stay over SC_DWELL_NS; a shorter one is the lines passing
// through as they settle. Every decision
// counts in vcsromBanks.switches (a test ROM's can be counted exactly); the
// base goes to the engine only when the bank changes.
static uint32_t valueShift;
static uint32_t valueXor;
// A stay on valueAddr this long is two bus cycles or more (one lasts at
// most ~846 ns, PAL's).
#define NEXT_TWO_CYCLES_NS 1200U

static void __no_inline_not_in_flash_func(nextLoop)(void) {
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  const uint32_t clk = clock_get_hz(clk_sys);
  const uint32_t dwell = (uint32_t)((uint64_t)SC_DWELL_NS * clk / NS_PER_S);
  const uint32_t match = valueMatch;
  const uint32_t bankMask = bankCount - 1U;
  const uint32_t shift = valueShift;
  const uint32_t flip = valueXor;
  const uint32_t twoCycles =
      (uint32_t)((uint64_t)NEXT_TWO_CYCLES_NS * clk / NS_PER_S);
  uint32_t current = vcsromBanks.current;
  while (true) {
    if ((sio_hw->gpio_in & SC_ADDR_CE) != match) continue;
    // The access to valueAddr, and its last data sample.
    uint32_t start = m33_hw->dwt_cyccnt;
    uint32_t now = start;
    uint32_t data = 0;
    while (true) {
      const uint32_t sample = sio_hw->gpio_hi_in;
      const uint32_t time = m33_hw->dwt_cyccnt;
      if ((sio_hw->gpio_in & SC_ADDR_CE) != match) break;
      data = sample;
      now = time;
    }
    if (now - start < dwell) {
      vcsromBanks.strays++;
      continue;
    }
    // Two accesses in a row there (a JSR with the stack at $FE: a dummy
    // read of $01FE, then its high byte pushed there): the second's data,
    // as Stella latches it, and not the cycle after.
    if (now - start >= twoCycles) {
      const uint32_t bank = ((data >> shift) ^ flip) & bankMask;
      if (bank != current) {
        *baseFifo = firstBase + bank;
        current = bank;
      }
      vcsromBanks.current = bank;
      vcsromBanks.switches++;
      continue;
    }
    // The next cycle: the first stay over the dwell, its last data sample
    // taken while the address held.
    uint32_t held = sio_hw->gpio_in & SC_ADDR_CE;
    while (true) {
      start = m33_hw->dwt_cyccnt;
      uint32_t last = start;
      while (true) {
        const uint32_t sample = sio_hw->gpio_hi_in;
        const uint32_t time = m33_hw->dwt_cyccnt;
        const uint32_t pins = sio_hw->gpio_in & SC_ADDR_CE;
        if (pins != held) {
          held = pins;
          break;
        }
        data = sample;
        last = time;
      }
      if (last - start >= dwell) break;  // that cycle has just ended
    }
    const uint32_t bank = ((data >> shift) ^ flip) & bankMask;
    if (bank != current) {
      *baseFifo = firstBase + bank;
      current = bank;
    }
    vcsromBanks.current = bank;
    vcsromBanks.switches++;
  }
}

// DPC+'s data fetchers (Stella's CartDPCPlus.cxx). Each fetcher's entry at
// $008-$00F holds display[its counter] in every bank, so a read of it is an
// ordinary lookup; two watchers on pio2 ($008-$00B, $00C-$00F, the bank
// watchers' width) report the read, and core 1 advances the 12-bit counter
// and stores the next byte into the entry (the same fetcher is read again 4
// cycles later at the soonest). Writes of $028-$07F with CE high (never
// driven) are captured as the Superchip's (the last sample before the
// address changes, SC_DWELL_NS): DFxLOW and DFxHI set a counter, DFxWRITE
// writes display RAM at it and advances it, DFxPUSH steps it back and
// writes; the rest of DPC+'s registers are not served.
#define DPC_DATA 0x008U   // DF0DATA's A0-A11
#define DPC_LOW 0x050U    // DF0LOW
#define DPC_PUSH 0x060U   // DF0PUSH
#define DPC_HI 0x068U     // DF0HI
#define DPC_WRITE 0x078U  // DF0WRITE
#define DPC_COUNTER_MASK 0xFFFU
#define DPC_HI_MASK 0x0FU
#define DPC_LOW_MASK 0xFFU
#define DPC_HI_SHIFT 8U
#define DPC_REG_BITS 0xF80U  // A7-A11: zero in $000-$07F
volatile DpcStats vcsromDpc;
static uint8_t dpcDisplay[BANKS_DPC_DISPLAY];
static uint32_t dpcCounter[BANKS_DPC_FETCHERS];
static int dpcSm[2];  // the fetchers' watchers

void banks_setDisplay(const uint8_t* data) {
  for (uint32_t i = 0; i < BANKS_DPC_DISPLAY; i++) dpcDisplay[i] = data[i];
}

const uint8_t* banks_dpcDisplay(void) { return dpcDisplay; }

// A trace of core 1's DPC+ events from the start (built with
// VCSROM_DPC_TRACE, for a console run read over SWD: tools/dev/dpctrace.py
// replays what the DPC+ test ROM should cause): each word the event << 28 |
// A0-A11 << 16 | a value.
#if defined(VCSROM_DPC_TRACE) && (VCSROM_DPC_TRACE != 0)
#define DPC_TRACE_LEN 4096U
#define DPC_EVENT_SHIFT 28U
#define DPC_EVENT_ADDR_SHIFT 16U
#define DPC_EVENT_VALUE_MASK 0xFFFFU
volatile uint32_t vcsromDpcTrace[DPC_TRACE_LEN];
volatile uint32_t vcsromDpcTraceCount;
static __force_inline void dpcTrace(uint32_t event, uint32_t addr,
                                    uint32_t value) {
  const uint32_t at = vcsromDpcTraceCount;
  if (at < DPC_TRACE_LEN) {
    vcsromDpcTrace[at] = (event << DPC_EVENT_SHIFT) |
                         ((addr & SC_ADDR_BITS) << DPC_EVENT_ADDR_SHIFT) |
                         (value & DPC_EVENT_VALUE_MASK);
    vcsromDpcTraceCount = at + 1U;
  }
}
#else
static __force_inline void dpcTrace(uint32_t event, uint32_t addr,
                                    uint32_t value) {
  (void)event;
  (void)addr;
  (void)value;
}
#endif
#define DPC_EVENT_READ 1U     // a fetcher read: its number, the new counter
#define DPC_EVENT_WRITE 2U    // a register written: its address, the byte
#define DPC_EVENT_IGNORED 3U  // a register not served: its address, the byte
#define DPC_EVENT_REJECT 4U   // a stay too short: its address, the cycles
#define DPC_EVENT_SWITCH 5U   // a bank switch: the bank

// Fetcher `fetcher`'s next byte into its entry, in every bank.
static __force_inline void dpcRefill(uint32_t fetcher) {
  const RomemulEntry entry =
      (RomemulEntry)(SC_DRIVEN | dpcDisplay[dpcCounter[fetcher]]);
  volatile RomemulEntry* slot = scTable + DPC_DATA + fetcher;
  for (uint32_t bank = 0; bank < bankCount; bank++) {
    *slot = entry;
    slot += ROMEMUL_ROM_SIZE;
  }
}

static __force_inline void dpcWrite(uint32_t addr, uint32_t byte) {
  const uint32_t fetcher = addr & (BANKS_DPC_FETCHERS - 1U);
  const uint32_t reg = addr & ~(BANKS_DPC_FETCHERS - 1U);
  uint32_t* counter = &dpcCounter[fetcher];
  if (reg == DPC_LOW) {
    *counter = (*counter & ~DPC_LOW_MASK) | byte;
  } else if (reg == DPC_HI) {
    *counter =
        ((byte & DPC_HI_MASK) << DPC_HI_SHIFT) | (*counter & DPC_LOW_MASK);
  } else if (reg == DPC_WRITE || reg == DPC_PUSH) {
    if (reg == DPC_PUSH) *counter = (*counter - 1U) & DPC_COUNTER_MASK;
    const uint32_t written = *counter;
    dpcDisplay[written] = (uint8_t)byte;
    if (reg == DPC_WRITE) *counter = (written + 1U) & DPC_COUNTER_MASK;
    // Any fetcher pointing there shows the new byte.
    for (uint32_t other = 0; other < BANKS_DPC_FETCHERS; other++) {
      if (dpcCounter[other] == written) dpcRefill(other);
    }
  } else {
    vcsromDpc.ignored++;
    dpcTrace(DPC_EVENT_IGNORED, addr, byte);
    return;
  }
  dpcRefill(fetcher);
  vcsromDpc.writes++;
  dpcTrace(DPC_EVENT_WRITE, addr, byte);
}

// A stay on a register too short to be a write (the lines passing through
// it), counted with the last one's pins and length.
static __force_inline void dpcReject(uint32_t held, uint32_t length) {
  vcsromDpc.rejects++;
  vcsromDpc.rejectAddr = held;
  vcsromDpc.rejectCycles = length;
  dpcTrace(DPC_EVENT_REJECT, held >> ADDR_GPIO_BASE, length);
}

static void __no_inline_not_in_flash_func(dpcLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  const uint32_t bankEmpty =
      (1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[0])) |
      (1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[1]));
  const uint32_t emptyGroup0 = 1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)groupSm[0]);
  const uint32_t fetchEmpty[2] = {
      1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)dpcSm[0]),
      1U << (PIO_FSTAT_RXEMPTY_LSB + (uint)dpcSm[1])};
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  const uint32_t clk = clock_get_hz(clk_sys);
  const uint32_t dwell = (uint32_t)((uint64_t)SC_DWELL_NS * clk / NS_PER_S);
  const uint32_t park = (uint32_t)((uint64_t)SC_PARK_NS * clk / NS_PER_S);
  const uint32_t regMask = (DPC_REG_BITS << ADDR_GPIO_BASE) | (1U << CE_GPIO);
  const uint32_t regMatch = 1U << CE_GPIO;  // $000-$07F, CE high
  const uint32_t firstWrite = DPC_REG_WRITE << ADDR_GPIO_BASE;
  const uint32_t fetcherPins = (DPC_DATA << ADDR_GPIO_BASE) | (1U << CE_GPIO);
  uint32_t parked = 0;
  uint32_t pending = 0;  // fetchers read, refilled once the read is over
  while (true) {
    const uint32_t fstat = pio->fstat;
    if ((fstat & bankEmpty) != bankEmpty) {
      switchOnReport(pio, fstat, emptyGroup0);
      dpcTrace(DPC_EVENT_SWITCH, 0, vcsromBanks.current);
    }
    for (uint32_t watcher = 0; watcher < 2U; watcher++) {
      if ((fstat & fetchEmpty[watcher]) != 0) continue;
      const uint32_t fetcher =
          (pio->rxf[dpcSm[watcher]] - DPC_DATA) & (BANKS_DPC_FETCHERS - 1U);
      dpcCounter[fetcher] = (dpcCounter[fetcher] + 1U) & DPC_COUNTER_MASK;
      pending |= 1U << fetcher;
      vcsromDpc.reads++;
      dpcTrace(DPC_EVENT_READ, fetcher, dpcCounter[fetcher]);
    }
    const uint32_t pins = sio_hw->gpio_in;
    // The refill waits until the address has left the fetcher read: the
    // lookup then has its entry whatever core 1's speed, and the next read
    // of it is a cycle away at the soonest.
    for (uint32_t left = pending; left != 0; left &= left - 1U) {
      const uint32_t fetcher = (uint32_t)__builtin_ctz(left);
      if ((pins & SC_ADDR_CE) != fetcherPins + (fetcher << ADDR_GPIO_BASE)) {
        dpcRefill(fetcher);
        pending &= ~(1U << fetcher);
      }
    }
    if ((pins & regMask) != regMatch ||
        (pins & (SC_ADDR_BITS << ADDR_GPIO_BASE)) < firstWrite) {
      parked = 0;
      continue;  // not a register written (the fetchers are read below)
    }
    uint32_t held = pins & SC_ADDR_CE;
    if (held == parked) continue;
    uint32_t start = m33_hw->dwt_cyccnt;
    uint32_t last = start;
    uint32_t data = 0;
    bool sampled = false;
    // As the Superchip's capture: a long stay that moved straight to
    // another register, pending (dropped when a long stay follows: the
    // address settling into the write; written when only a short one does:
    // the change at its end passing through a register's pattern).
    uint32_t pendingHeld = 0;
    uint32_t pendingData = 0;
    while (true) {
      const uint32_t sample = sio_hw->gpio_hi_in;
      const uint32_t now = m33_hw->dwt_cyccnt;
      const uint32_t current = sio_hw->gpio_in & SC_ADDR_CE;
      if (current != held) {
        if ((current & regMask) != regMatch ||
            (current & (SC_ADDR_BITS << ADDR_GPIO_BASE)) < firstWrite) {
          break;
        }
        // Straight to another register: followed, timed from now, without
        // leaving the loop (core 1 would come back to it late).
        if (sampled && last - start >= dwell) {
          pendingHeld = held;
          pendingData = data;
        } else {
          dpcReject(held, sampled ? last - start : 0U);
        }
        held = current;
        start = now;
        last = now;
        sampled = false;
        continue;
      }
      data = sample;
      last = now;
      sampled = true;
      if (now - start > park) {
        parked = held;
        break;
      }
    }
    if (sampled && last - start >= dwell) {
      if (pendingHeld != 0) dpcReject(pendingHeld, 0U);  // it was settling
      dpcWrite((held >> ADDR_GPIO_BASE) & SC_ADDR_BITS, data & SC_DATA_MASK);
    } else if (pendingHeld != 0) {
      dpcReject(held, sampled ? last - start : 0U);  // the short one, after
      dpcWrite((pendingHeld >> ADDR_GPIO_BASE) & SC_ADDR_BITS,
               pendingData & SC_DATA_MASK);
    } else {
      dpcReject(held, sampled ? last - start : 0U);
    }
  }
}
#endif

// Core 1 with a counter (F0): each report of the hotspot maps the next
// bank. From SRAM, as switchLoop.
static void __no_inline_not_in_flash_func(counterLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  const uint watcher = (uint)groupSm[0];
  const uint32_t empty = 1U << (PIO_FSTAT_RXEMPTY_LSB + watcher);
  const uint32_t last = bankCount - 1U;
  uint32_t bank = vcsromBanks.current;
  while (true) {
    if (pio->fstat & empty) continue;
    if (pio->rxf[watcher] != firstHotspot) {
      vcsromBanks.strays++;
      continue;
    }
    bank = (bank + 1U) & last;
    *baseFifo = firstBase + bank;
    vcsromBanks.current = bank;
    vcsromBanks.switches++;
  }
}

// Core 1 with the hotspots below the cartridge (UA, 0840): the low watcher
// pushes every stretch of CE low; those whose masked address is a bank's
// hotspot map it. From SRAM, as switchLoop.
static int lowSm = -1;
static uint32_t lowMask;
static uint32_t lowHotspot[2];  // banks 0 and 1, masked

static void __no_inline_not_in_flash_func(lowLoop)(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  const uint watcher = (uint)lowSm;
  const uint32_t empty = 1U << (PIO_FSTAT_RXEMPTY_LSB + watcher);
  while (true) {
    if (pio->fstat & empty) continue;
    const uint32_t masked = pio->rxf[watcher] & lowMask;
    uint32_t bank = 0;
    if (masked == lowHotspot[1]) {
      bank = 1;
    } else if (masked != lowHotspot[0]) {
      continue;  // a TIA or RIOT access
    }
    *baseFifo = firstBase + bank;
    vcsromBanks.current = bank;
    vcsromBanks.switches++;
  }
}

static bool lowStart(const BankScheme* scheme) {
  if (scheme->banks != count_of(lowHotspot)) return false;
  lowMask = scheme->lowMask;
  for (uint32_t bank = 0; bank < count_of(lowHotspot); bank++) {
    lowHotspot[bank] = banks_hotspot(scheme, bank) & lowMask;
  }
  lowSm = romemul_lowWatchStart();
  return lowSm >= 0;
}

bool banks_start(const void* banks, const BankScheme* scheme) {
  baseFifo = romemul_baseFifo();
  if (baseFifo == NULL || scheme == NULL || scheme->banks == 0 ||
      scheme->groups > BANKS_GROUPS_MAX ||
      (scheme->groups == 0 && scheme->lowMask == 0 && scheme->ramSize == 0 &&
       scheme->valueAddr == 0) ||
      (scheme->groups != 0 && scheme->lowMask != 0)) {
    // No groups only for A12-low hotspots, RAM alone (CV), or a value
    // latched off the data bus (FE).
    return false;
  }
  firstBase = (uint32_t)(uintptr_t)banks >> ROMEMUL_BASE_SHIFT;
  bankCount = scheme->banks;
  firstHotspot = scheme->first;
  groupCount = scheme->groups;
  vcsromBanks.current = scheme->start;
  if (scheme->lowMask != 0) {
    if (!lowStart(scheme)) return false;
    multicore_launch_core1(lowLoop);
    return true;
  }
  const uint32_t groupSize = 1U << scheme->groupBits;
  // Whole banks: two groups at most (switchLoop).
  if (scheme->quarters == 0 && groupCount > 2) return false;
  // The hotspot watchers (none when a written value switches: 3F).
  for (uint32_t group = 0; scheme->valueAddr == 0 && group < groupCount;
       group++) {
    const uint32_t firstBank = group << scheme->groupBits;
    const uint32_t hotspot = banks_hotspot(scheme, firstBank);
    groupBase[group] = hotspot - firstBank;
    groupSm[group] = romemul_hotspotGroupStart(hotspot & ~(groupSize - 1U),
                                               scheme->groupBits);
    if (groupSm[group] < 0) return false;
  }
  if (scheme->quarters != 0) {
    if (!slicesStart(scheme)) return false;
    if (scheme->valueAddr != 0) {
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
      if ((bankCount & (bankCount - 1U)) != 0) return false;
      valueMatch = scheme->valueAddr << ADDR_GPIO_BASE;  // CE low
      multicore_launch_core1(valueLoop);
#else
      return false;
#endif
    } else {
      multicore_launch_core1(sliceLoop);
    }
  } else if (scheme->valueAddr != 0) {
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
    // Whole banks off the next cycle's data (FE): a power of two of them.
    if ((bankCount & (bankCount - 1U)) != 0 || scheme->valueNext == 0) {
      return false;
    }
    valueMatch = scheme->valueAddr << ADDR_GPIO_BASE;  // CE low
    valueShift = scheme->valueShift;
    valueXor = scheme->valueXor;
    multicore_launch_core1(nextLoop);
#else
    return false;
#endif
  } else if (scheme->dpc != 0) {
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
    // DPC+: the fetchers' two watchers (the bank watchers' width), their
    // entries filled from display[0], then core 1.
    scTable = (volatile RomemulEntry*)banks;
    for (uint32_t watcher = 0; watcher < 2U; watcher++) {
      dpcSm[watcher] = romemul_hotspotGroupStart(
          DPC_DATA + (watcher << scheme->groupBits), scheme->groupBits);
      if (dpcSm[watcher] < 0) return false;
    }
    for (uint32_t fetcher = 0; fetcher < BANKS_DPC_FETCHERS; fetcher++) {
      dpcCounter[fetcher] = 0;
      dpcRefill(fetcher);
    }
    multicore_launch_core1(dpcLoop);
#else
    return false;
#endif
  } else if (scheme->ramSize != 0) {
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
    const uint32_t ramAddrBits = SC_ADDR_BITS & ~(scheme->ramSize - 1U);
    scTable = (volatile RomemulEntry*)banks;
    scWriteMask = (ramAddrBits << ADDR_GPIO_BASE) | (1U << CE_GPIO);
    scWriteMatch = (scheme->ramWrite << ADDR_GPIO_BASE) | (1U << CE_GPIO);
    scIndexMask = scheme->ramSize - 1U;
    scReadPort = scheme->ramRead;
    multicore_launch_core1(superchipLoop);
#else
    return false;  // the write port would be driven
#endif
  } else if (scheme->counter != 0) {
    // A power of two of banks, one watcher.
    if ((bankCount & (bankCount - 1U)) != 0 || groupCount != 1) return false;
    multicore_launch_core1(counterLoop);
  } else {
#if BANKS_PAGEWORK
    multicore_launch_core1(pageWorkLoop);
#else
    multicore_launch_core1(switchLoop);
#endif
  }
  return true;
}
