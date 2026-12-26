/**
 * File: benchtest.c
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A loopback test of the bus engine on the bench (see
 * benchtest.h). The pads read back their own driven level, so with A0-A11
 * and CE driven by SIO the address state machine sees them, and D0-D7,
 * driven by the data state machine, can be read with gpio_get.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/benchtest.c at commit 37474bc, unchanged.
 */

#include "include/benchtest.h"

#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/structs/io_bank0.h"
#include "hardware/structs/m33.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "include/romemul.h"
#include "pico/stdlib.h"
#if defined(VCSROM_CHANNEL) && (VCSROM_CHANNEL != 0)
#include <string.h>

#include "build_id.h"
#include "include/channel.h"
#if defined(VCSROM_INPUT) && (VCSROM_INPUT != 0)
#include "include/input.h"
#endif
#endif
#if (defined(VCSROM_SLICES) && (VCSROM_SLICES != 0)) ||                     \
    (defined(VCSROM_SCHEME_SUPERCHIP) && (VCSROM_SCHEME_SUPERCHIP != 0)) || \
    (defined(VCSROM_SCHEME_NEXT) && (VCSROM_SCHEME_NEXT != 0)) ||           \
    (defined(VCSROM_SCHEME_DPC) && (VCSROM_SCHEME_DPC != 0))
#include "include/banks.h"
#endif
#if (defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)) || \
    (defined(VCSROM_HANDOVER) && (VCSROM_HANDOVER != 0))
#include "hardware/pwm.h"
#endif
#if defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)
#include "include/banks.h"
#endif
#if defined(VCSROM_HANDOVER) && (VCSROM_HANDOVER != 0)
#include "include/handover.h"
#endif

// E0's slices (the slice phases below); 3F's (a value written) have their
// own phase.
#if defined(VCSROM_SLICES) && (VCSROM_SLICES != 0) && \
    !(defined(VCSROM_SCHEME_VALUE) && (VCSROM_SCHEME_VALUE != 0))
#define SLICES_E0 1
#else
#define SLICES_E0 0
#endif

#define TIMEOUT_CYCLES 20000U  // a byte later than this counts as wrong
#define HIGH_BANK_FIRST 32     // the first GPIO of SIO's high bank
#define ADDR_MASK (((1U << ADDR_PIN_COUNT) - 1) << ADDR_GPIO_BASE)
#define CE_MASK (1U << CE_GPIO)
#define DATA_MASK ((1U << DATA_PIN_COUNT) - 1)
#define ROM_OFFSET_MASK (ROMEMUL_ROM_SIZE - 1U)
// Knuth's multiplicative hash: spreads consecutive steps over the ROM.
#define SCATTER 2654435761U

volatile uint32_t vcsromBenchRequest = 0;
volatile BenchResults vcsromBench;

// Bank switching (bench_setBanks): the hotspots, BANK_HOTSPOT + bank. A
// constant, the build's scheme's (VCSROM_SCHEME_FIRST, else F4's, the bank
// test ROMs'): as a variable it took a register from the timed walk, whose
// pin write then cost two more instructions inside the timing (+18 ns).
#ifdef VCSROM_SCHEME_FIRST
#define BANK_HOTSPOT VCSROM_SCHEME_FIRST
#else
#define BANK_HOTSPOT 0xFF4U
#endif
// Bank `bank`'s hotspot: BANK_HOTSPOT + bank, or with the groups apart
// (JANE) banks_hotspot's layout, from the build's constants.
// With a counter (F0) the hotspot maps the next bank, whichever is wanted:
// the sweep and the mask phase always go to the next one.
#if defined(VCSROM_SCHEME_COUNTER) && (VCSROM_SCHEME_COUNTER != 0)
#define BANK_COUNTER 1
#define BANK_HOTSPOT_OF(bank) BANK_HOTSPOT
#elif defined(VCSROM_SCHEME_GROUP_STEP)
#define BANK_COUNTER 0
#define BANK_GROUP_SIZE (1U << VCSROM_SCHEME_GROUP_BITS)
#define BANK_HOTSPOT_OF(bank)              \
  (BANK_HOTSPOT + (bank) +                 \
   (((bank) >> VCSROM_SCHEME_GROUP_BITS) * \
    (VCSROM_SCHEME_GROUP_STEP - BANK_GROUP_SIZE)))
#else
#define BANK_COUNTER 0
#define BANK_HOTSPOT_OF(bank) (BANK_HOTSPOT + (bank))
#endif
// Hotspots with A12 low (UA, 0840): put out with CE low, the next address
// with CE high; two banks.
#ifdef VCSROM_SCHEME_LOW_MASK
#define BANK_LOW 1
#else
#define BANK_LOW 0
#endif
// The bank latched off the cycle after $01FE (FE): no hotspots, its own
// sync and phase (fePhase).
#if defined(VCSROM_SCHEME_NEXT) && (VCSROM_SCHEME_NEXT != 0)
#define BANK_NEXT 1
#else
#define BANK_NEXT 0
#endif
#define BANK_SIZE ROMEMUL_ROM_SIZE
// On-cartridge RAM (the build's: the Superchip's 128 bytes written at $000
// and read at $080 unless said; FA, CV): its ports, at the bottom of the
// window, are left to scPhase by the walk and the switches (a write-port
// address held with CE high is a write; the read port shows the RAM).
#if defined(VCSROM_SCHEME_SUPERCHIP) && (VCSROM_SCHEME_SUPERCHIP != 0)
#ifdef VCSROM_SCHEME_RAM_SIZE
#define SC_RAM VCSROM_SCHEME_RAM_SIZE
#define SC_WRITE_PORT VCSROM_SCHEME_RAM_WRITE
#define SC_READ_PORT VCSROM_SCHEME_RAM_READ
#else
#define SC_RAM 128U
#define SC_WRITE_PORT 0x000U
#define SC_READ_PORT 0x080U
#endif
#define SC_PORTS_END (2U * SC_RAM)
#elif defined(VCSROM_SCHEME_DPC) && (VCSROM_SCHEME_DPC != 0)
// DPC+: its registers at $000-$07F (fetchers read, the rest written), left
// to dpcPhase the same way.
#define SC_PORTS_END 0x080U
#else
#define SC_PORTS_END 0U
#endif
#define BANK_TRIALS 256
#define SYNC_GAP_NS 5000U  // a gap long enough for any switch
#define NS_PER_S 1000000000ULL
// The gaps, hotspot -> next address, longest first; the 6507's is a bus
// cycle, ~838 ns on NTSC (the shorter; ~846 on PAL).
static const uint32_t bankGapNs[BENCH_BANK_GAPS] = {
    838, 700, 600, 500, 450, 400, 350, 300, 250, 200, 150, 100};
static uint32_t bankCount = 0;

void bench_setBanks(uint32_t count) { bankCount = count; }

// Bus stuffing (bench_setStuffing): writes to GRP0's mirror ($05B) are
// stuffed, to GRP0 itself ($01B) not.
#define STUFFED_WRITE_ADDR 0x05BU
#define PLAIN_WRITE_ADDR 0x01BU
#define STUFF_TRIALS 1024
#define BYTE_MASK 0xFFU
#define WRITE_CYCLE_NS 600U     // a write cycle's CE-low time, about
#define SETTLE_NS 2000U         // the pull-ups' slow rise, before the check
#define TOP_BYTE_SHIFT 24       // the hash's top byte: the best mixed
#define STALE_NS 100U           // CE low -> the write's address on the lines
#define STALE_ADDR_MASK 0xF3FU  // A6 and A7 low: not a TIA mirror address
#define TRACE_STEP_CYCLES 30    // between trace samples (125 ns at 240 MHz)
#define TRACE_TIME_SHIFT 16
static bool stuffing = false;
static uint8_t stuffBytes[STUFF_TRIALS];
#define TRANSIENT_TRIALS 64
static uint8_t zeroStream[TRANSIENT_TRIALS];  // all zeros: a stuff drives all

void bench_setStuffing(bool enabled) { stuffing = enabled; }

static bool channelOn = false;
void bench_setChannel(bool enabled) { channelOn = enabled; }

// The timed paths run from SRAM, so every helper they call is forced inline
// and reaches SIO directly: at -Os the compiler had put dataPins, drivenPins
// and the SDK's gpio_put_masked out of line, in flash, and their first call
// after a boot missed the XIP cache for about 1 us inside a timed sequence
// (the step-0 lookup of ~570 ns; a stuffed write's address 929 ns late, which
// shifted the stuff stream by one for a whole run).
static __force_inline void putPins(uint32_t mask, uint32_t value) {
  sio_hw->gpio_togl = (sio_hw->gpio_out ^ value) & mask;
}

static __force_inline uint32_t cycles(void) { return m33_hw->dwt_cyccnt; }

static __force_inline uint8_t dataPins(void) {
  // D0-D7 are GPIO 32-39: bits 0-7 of the high bank.
  return (uint8_t)((sio_hw->gpio_hi_in >> (DATA_GPIO_BASE - HIGH_BANK_FIRST)) &
                   DATA_MASK);
}

static __force_inline bool dataDriven(void) {
  for (uint pin = DATA_GPIO_BASE; pin < DATA_GPIO_BASE + DATA_PIN_COUNT;
       pin++) {
    if (io_bank0_hw->io[pin].status & IO_BANK0_GPIO0_STATUS_OETOPAD_BITS) {
      return true;
    }
  }
  return false;
}

// Wait for `want` on D0-D7; the cycles it took, or TIMEOUT_CYCLES. Only the
// data pins are polled, so each turn is a few cycles; that they are driven
// (not a floating bus reading `want`) is checked once the byte is there.
static uint32_t __no_inline_not_in_flash_func(waitByte)(uint8_t want,
                                                        uint32_t start) {
  uint32_t elapsed = 0;
  while ((elapsed = cycles() - start) < TIMEOUT_CYCLES) {
    if (dataPins() == want) {
      return dataDriven() ? elapsed : TIMEOUT_CYCLES;
    }
  }
  return TIMEOUT_CYCLES;
}

static uint32_t __no_inline_not_in_flash_func(waitReleased)(uint32_t start) {
  uint32_t elapsed = 0;
  while ((elapsed = cycles() - start) < TIMEOUT_CYCLES) {
    if (!dataDriven()) return elapsed;
  }
  return TIMEOUT_CYCLES;
}

static void record(uint32_t addr, uint32_t took, uint8_t want) {
  vcsromBench.checked++;
  if (took < TIMEOUT_CYCLES) return;
  if (vcsromBench.mismatches++ == 0) {
    vcsromBench.firstBadAddr = addr;
    vcsromBench.firstBadGot = dataPins();
    vcsromBench.firstBadWant = want;
  }
}

static __force_inline void putAddr(uint32_t addr) {
  putPins(ADDR_MASK, addr << ADDR_GPIO_BASE);
}

static __force_inline void putBus(uint32_t addr, bool ceHigh) {
  putPins(ADDR_MASK | CE_MASK,
          (addr << ADDR_GPIO_BASE) | (ceHigh ? CE_MASK : 0));
}

static __force_inline void waitCycles(uint32_t start, uint32_t count) {
  while (cycles() - start < count) tight_loop_contents();
}

// A0-A11 (below the hotspots) whose byte differs between banks `from` and
// `to`, near `seed`.
static uint32_t differingAddr(const RomemulEntry* rom, uint32_t from,
                              uint32_t target, uint32_t seed) {
  const uint32_t span = BANK_HOTSPOT - SC_PORTS_END;
  uint32_t offset = (seed * SCATTER) % span;
  // To the bank already mapped (a resync with two banks): any address.
  if (from == target) return SC_PORTS_END + offset;
  while (
      ROMEMUL_ENTRY_BYTE(rom[(from * BANK_SIZE) + SC_PORTS_END + offset]) ==
      ROMEMUL_ENTRY_BYTE(rom[(target * BANK_SIZE) + SC_PORTS_END + offset])) {
    offset = (offset + 1) % span;
  }
  return SC_PORTS_END + offset;
}

// One switch: the hotspot of `target`, `gap` cycles, then an address whose
// byte tells the banks apart. The cycles from that address to the new bank's
// byte, or TIMEOUT_CYCLES when it never came (a base taken late still
// lands: the address state machine then asks for the address again).
static uint32_t __no_inline_not_in_flash_func(switchTo)(const RomemulEntry* rom,
                                                        uint32_t from,
                                                        uint32_t target,
                                                        uint32_t gap,
                                                        uint32_t seed) {
  const uint32_t addr = differingAddr(rom, from, target, seed);
  const uint8_t want = ROMEMUL_ENTRY_BYTE(rom[(target * BANK_SIZE) + addr]);
  const uint32_t hotspot = BANK_HOTSPOT_OF(target);
  const uint32_t start = cycles();
#if BANK_LOW
  putBus(hotspot, false);
  waitCycles(start, gap);
  const uint32_t next = cycles();
  putBus(addr, true);
#else
  putAddr(hotspot);
  waitCycles(start, gap);
  const uint32_t next = cycles();
  putAddr(addr);
#endif
  return waitByte(want, next);
}

static __force_inline bool switched(const RomemulEntry* rom, uint32_t from,
                                    uint32_t target, uint32_t gap,
                                    uint32_t seed) {
  return switchTo(rom, from, target, gap, seed) < TIMEOUT_CYCLES;
}

static __force_inline bool isBankHotspot(uint32_t addr) {
#if BANK_LOW
  // With CE low the walk's addresses must not decode as a hotspot either
  // (the selects hold CE low on them).
  const uint32_t masked = addr & VCSROM_SCHEME_LOW_MASK;
  return bankCount > 1 &&
         (masked == (BANK_HOTSPOT_OF(0U) & VCSROM_SCHEME_LOW_MASK) ||
          masked == (BANK_HOTSPOT_OF(1U) & VCSROM_SCHEME_LOW_MASK));
#elif BANK_COUNTER
  return bankCount > 1 && addr == BANK_HOTSPOT;
#elif defined(VCSROM_SCHEME_GROUP_STEP)
  const uint32_t offset = addr - BANK_HOTSPOT;
  const uint32_t within = offset % VCSROM_SCHEME_GROUP_STEP;
  return bankCount > 1 && within < BANK_GROUP_SIZE &&
         ((offset / VCSROM_SCHEME_GROUP_STEP) * BANK_GROUP_SIZE) + within <
             bankCount;
#else
  return bankCount > 1 && addr - BANK_HOTSPOT < bankCount;
#endif
}

// Bank 0 mapped, whichever bank was: its hotspot with a long gap.
static void __no_inline_not_in_flash_func(syncToBank0)(
    const RomemulEntry* rom) {
  const uint32_t syncGap =
      (uint32_t)((uint64_t)SYNC_GAP_NS * vcsromBench.clkSysHz / NS_PER_S);
#if BANK_COUNTER
  // Each hotspot one bank on: at most a round of them, and one more.
  for (uint32_t step = 0; step <= bankCount; step++) {
    if (switched(rom, bankCount - 1U, 0, syncGap, 0)) return;
  }
#else
  for (uint32_t from = 1; from < bankCount; from++) {
    if (switched(rom, from, 0, syncGap, 0)) return;
  }
#endif
  vcsromBench.bankSyncFails++;
}

#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
// The drive mask: games write their hotspots, so with CE high on a hotspot
// D0-D7 must let go (the previous address's byte stays out until the
// hotspot's entry arrives) and stay released. Each trial goes from an
// ordinary address, its byte driven, to a hotspot held MASK_HOLD_NS; it
// fails when the pins are released later than MASK_LATE_NS (the 6507 drives
// a write's data in the cycle's second half), or are driven again.
#define MASK_TRIALS 256
#define MASK_HOLD_NS 1000U
#define MASK_LATE_NS 300U
static void __no_inline_not_in_flash_func(maskPhase)(const RomemulEntry* rom) {
  const uint32_t clk = vcsromBench.clkSysHz;
  const uint32_t hold = (uint32_t)((uint64_t)MASK_HOLD_NS * clk / NS_PER_S);
  const uint32_t late = (uint32_t)((uint64_t)MASK_LATE_NS * clk / NS_PER_S);
  uint32_t current = 0;
  vcsromBench.maskChecked = 0;
  vcsromBench.maskDriven = 0;
  vcsromBench.maskReleaseMaxCycles = 0;
  for (uint32_t trial = 0; trial < MASK_TRIALS; trial++) {
    const uint32_t target =
        BANK_COUNTER ? (current + 1U) % bankCount : trial % bankCount;
    const uint32_t plain =
        SC_PORTS_END + ((trial * SCATTER) % (BANK_HOTSPOT - SC_PORTS_END));
    putAddr(plain);
    (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[(current * BANK_SIZE) + plain]),
                   cycles());
    const uint32_t hotspot = BANK_HOTSPOT_OF(target);
    const uint32_t start = cycles();
    putAddr(hotspot);
    uint32_t released = TIMEOUT_CYCLES;
    bool redriven = false;
    uint32_t elapsed = 0;
    while ((elapsed = cycles() - start) < hold) {
      const bool driven = dataDriven();
      if (!driven && released == TIMEOUT_CYCLES) {
        released = elapsed;
      } else if (driven && released != TIMEOUT_CYCLES) {
        redriven = true;
      }
    }
    vcsromBench.maskChecked++;
    if (released > late || redriven) vcsromBench.maskDriven++;
    if (released != TIMEOUT_CYCLES &&
        released > vcsromBench.maskReleaseMaxCycles) {
      vcsromBench.maskReleaseMaxCycles = released;
    }
    current = target;
  }
  // Off the hotspots first: a watcher counts one read per stay in its
  // group, so going straight to bank 0's hotspot (the same group, in F8)
  // would not switch. The 6507 always fetches an ordinary address between.
  putAddr(0);
  waitCycles(cycles(), hold);
  syncToBank0(rom);
}
#endif

// The sweep: for each gap, BANK_TRIALS switches to another bank each time; a
// switch whose byte comes later than BANK_LATE_NS after the next address, or
// never, is late. After one that never came the bank is unknown: switch
// again with a long gap.
#define BANK_LATE_NS 400U
static void __no_inline_not_in_flash_func(bankSweep)(const RomemulEntry* rom) {
  const uint32_t clk = vcsromBench.clkSysHz;
  const uint32_t syncGap = (uint32_t)((uint64_t)SYNC_GAP_NS * clk / NS_PER_S);
  const uint32_t lateCycles =
      (uint32_t)((uint64_t)BANK_LATE_NS * clk / NS_PER_S);
  uint32_t current = 0;
  syncToBank0(rom);
  for (uint32_t gapIndex = 0; gapIndex < BENCH_BANK_GAPS; gapIndex++) {
    const uint32_t gap =
        (uint32_t)((uint64_t)bankGapNs[gapIndex] * clk / NS_PER_S);
    vcsromBench.bankGapNs[gapIndex] = bankGapNs[gapIndex];
    vcsromBench.bankFails[gapIndex] = 0;
    for (uint32_t trial = 0; trial < BANK_TRIALS; trial++) {
      const uint32_t wanted =
          (current + 1 + (BANK_COUNTER ? 0 : trial % (bankCount - 1))) %
          bankCount;
      const uint32_t took = switchTo(rom, current, wanted, gap, trial);
      if (took < TIMEOUT_CYCLES) {
        if (took > lateCycles) vcsromBench.bankFails[gapIndex]++;
        current = wanted;
        continue;
      }
      // Never came: the bank is `wanted` or still `current`.
      vcsromBench.bankFails[gapIndex]++;
      const uint32_t resync = (wanted + 1) % bankCount;
      const uint32_t late = wanted;
      if (!switched(rom, late, resync, syncGap, trial) &&
          !switched(rom, current, resync, syncGap, trial)) {
        vcsromBench.bankSyncFails++;
      }
      current = resync;
    }
  }
  vcsromBench.bankTrials = BANK_TRIALS;
  vcsromBench.bankGaps = BENCH_BANK_GAPS;
}

volatile BenchSlices vcsromBenchSlices;
static bool slicesOn = false;

void bench_setSlices(bool enabled) { slicesOn = enabled; }

#if SLICES_E0
// Slices: E0's layout (banks.h). The ROM given is the frames, one per slice:
// frame n shows slice n in quarters 0-2 and the last slice in quarter 3, the
// same in every frame. A switch is a hotspot read from the fixed quarter, as
// games do.
#define SLICE_FIRST VCSROM_SCHEME_FIRST
#define SLICE_COUNT VCSROM_SCHEME_BANKS
#define SLICE_GROUP_BITS 3U
#define SLICE_GROUPS 3U
#define SLICE_HOTSPOTS (SLICE_GROUPS << SLICE_GROUP_BITS)
#define QUARTER_SIZE (ROMEMUL_ROM_SIZE / ROMEMUL_QUARTERS)
#define FIXED_QUARTER (ROMEMUL_QUARTERS - 1U)
#define FIXED_FIRST (FIXED_QUARTER * QUARTER_SIZE)
#define SLICE_TRIALS 256
#define CROSS_TRIALS 1024
// The bench's limit for a byte: the console ran with the data 480-620 ns
// after the address, and stopped at 600 (the margin sweep).
#define SLICE_LATE_NS 400U
// The slice each quarter shows, as the bench selected it (quarter 3: frame
// 0's, the same in every frame).
static uint32_t shown[ROMEMUL_QUARTERS];

static __force_inline uint8_t frameByte(const RomemulEntry* rom, uint32_t frame,
                                        uint32_t addr) {
  return ROMEMUL_ENTRY_BYTE(rom[(frame * ROMEMUL_ROM_SIZE) + addr]);
}

static __force_inline uint8_t shownByte(const RomemulEntry* rom,
                                        uint32_t addr) {
  return frameByte(rom, shown[addr / QUARTER_SIZE], addr);
}

// A plain address in the fixed quarter, below the hotspots.
static __force_inline uint32_t fixedAddr(uint32_t seed) {
  return FIXED_FIRST + ((seed * SCATTER) % (SLICE_FIRST - FIXED_FIRST));
}

static __force_inline uint32_t nsCycles(uint32_t nanoseconds) {
  return (uint32_t)((uint64_t)nanoseconds * vcsromBench.clkSysHz / NS_PER_S);
}

// Group `group`'s quarter to slice `slice`, with long gaps, from the fixed
// quarter and back to it; then checked on the quarter's first address whose
// byte tells the slice from the one shown before.
static void __no_inline_not_in_flash_func(sliceSelect)(const RomemulEntry* rom,
                                                       uint32_t group,
                                                       uint32_t slice) {
  const uint32_t syncGap = nsCycles(SYNC_GAP_NS);
  putAddr(fixedAddr(group));
  waitCycles(cycles(), syncGap);
  putAddr(SLICE_FIRST + (group << SLICE_GROUP_BITS) + slice);
  waitCycles(cycles(), syncGap);
  putAddr(fixedAddr(group + 1));
  waitCycles(cycles(), syncGap);
  shown[group] = slice;
  const uint32_t first = group * QUARTER_SIZE;
  for (uint32_t addr = first; addr < first + QUARTER_SIZE; addr++) {
    const uint8_t want = frameByte(rom, slice, addr);
    if (want == dataPins()) continue;
    putAddr(addr);
    if (waitByte(want, cycles()) >= TIMEOUT_CYCLES) {
      vcsromBenchSlices.syncFails++;
    }
    return;
  }
}

static void slicesSync(const RomemulEntry* rom) {
  for (uint32_t group = 0; group < SLICE_GROUPS; group++) {
    sliceSelect(rom, group, 0);
  }
}

static __force_inline bool isSliceHotspot(uint32_t addr) {
  return slicesOn && addr - SLICE_FIRST < SLICE_HOTSPOTS;
}

// Crossings: quarters 0-2 show slices 1-3, and the address moves to another
// quarter each step; into quarters 0-2 only where the old quarter's slice
// has another byte there (the lookup with the old base is wrong).
static void __no_inline_not_in_flash_func(crossPhase)(const RomemulEntry* rom) {
  volatile BenchSlices* res = &vcsromBenchSlices;
  const uint32_t late = nsCycles(SLICE_LATE_NS);
  for (uint32_t group = 0; group < SLICE_GROUPS; group++) {
    sliceSelect(rom, group, group + 1);
  }
  uint32_t current = fixedAddr(0);
  putAddr(current);
  (void)waitByte(shownByte(rom, current), cycles());
  for (uint32_t trial = 0; trial < CROSS_TRIALS; trial++) {
    const uint32_t from = current / QUARTER_SIZE;
    const uint32_t quarter =
        (from + 1 + (trial % FIXED_QUARTER)) % ROMEMUL_QUARTERS;
    uint32_t addr = 0;
    uint8_t want = 0;
    bool found = false;
    for (uint32_t step = 0; step < QUARTER_SIZE && !found; step++) {
      addr = quarter == FIXED_QUARTER
                 ? fixedAddr(trial + step)
                 : (quarter * QUARTER_SIZE) +
                       (((trial * SCATTER) + step) % QUARTER_SIZE);
      want = shownByte(rom, addr);
      const uint8_t stale = frameByte(rom, shown[from], addr);
      found = want != dataPins() && (quarter == FIXED_QUARTER || want != stale);
    }
    if (!found) continue;
    const uint32_t start = cycles();
    putAddr(addr);
    const uint32_t took = waitByte(want, start);
    res->crossChecked++;
    if (took >= late) res->crossLate++;
    if (took < TIMEOUT_CYCLES) {
      res->crossSumCycles += took;
      if (took > res->crossMaxCycles) res->crossMaxCycles = took;
    }
    current = addr;
  }
}

// Switches: for each gap, SLICE_TRIALS switches of a quarter to another
// slice, then an address in it whose byte differs from both the old slice's
// and slice 0's (the fixed quarter's base, where the switch comes from).
static void __no_inline_not_in_flash_func(sweepPhase)(const RomemulEntry* rom) {
  volatile BenchSlices* res = &vcsromBenchSlices;
  const uint32_t late = nsCycles(SLICE_LATE_NS);
  for (uint32_t gapIndex = 0; gapIndex < BENCH_BANK_GAPS; gapIndex++) {
    const uint32_t gap = nsCycles(bankGapNs[gapIndex]);
    res->gapNs[gapIndex] = bankGapNs[gapIndex];
    res->gapLate[gapIndex] = 0;
    res->gapMaxCycles[gapIndex] = 0;
    for (uint32_t trial = 0; trial < SLICE_TRIALS; trial++) {
      const uint32_t group = trial % SLICE_GROUPS;
      const uint32_t slice =
          (shown[group] + 1 + ((trial / SLICE_GROUPS) % (SLICE_COUNT - 1))) %
          SLICE_COUNT;
      // The hotspot is not driven: D0-D7 keep the plain address's byte.
      const uint32_t plain = fixedAddr(trial);
      const uint8_t plainByte = frameByte(rom, 0, plain);
      const uint32_t first = group * QUARTER_SIZE;
      uint32_t addr = first + ((trial * SCATTER) % QUARTER_SIZE);
      // Slice 0 is the fixed quarter's frame: the lookup made with that base
      // is already right, and only the old slice's byte must differ.
      for (uint32_t step = 0; step < QUARTER_SIZE; step++) {
        const uint8_t byte = frameByte(rom, slice, addr);
        if (byte != frameByte(rom, shown[group], addr) &&
            (slice == 0 || byte != frameByte(rom, 0, addr)) &&
            byte != plainByte) {
          break;
        }
        addr = first + ((addr + 1 - first) % QUARTER_SIZE);
      }
      const uint8_t want = frameByte(rom, slice, addr);
      putAddr(plain);
      (void)waitByte(plainByte, cycles());
      const uint32_t start = cycles();
      putAddr(SLICE_FIRST + (group << SLICE_GROUP_BITS) + slice);
      waitCycles(start, gap);
      const uint32_t next = cycles();
      putAddr(addr);
      const uint32_t took = waitByte(want, next);
      if (took >= late) res->gapLate[gapIndex]++;
      if (took < TIMEOUT_CYCLES) {
        if (took > res->gapMaxCycles[gapIndex]) {
          res->gapMaxCycles[gapIndex] = took;
        }
        shown[group] = slice;
      } else {
        if (res->failCount++ == 0) {
          res->failGroup = group;
          res->failSlice = slice;
          res->failAddr = addr;
          res->failWant = want;
          res->failGot = dataPins();
          res->failCurrent = vcsromBanks.current;
        }
        // Missed: select it with a long gap.
        sliceSelect(rom, group, slice);
      }
    }
  }
  res->trials = SLICE_TRIALS;
  res->gaps = BENCH_BANK_GAPS;
}

// The drive mask: each hotspot held with CE high, from a plain address in
// the fixed quarter, must let go of D0-D7 and stay released (as maskPhase).
#define SLICE_MASK_TRIALS 240  // each of the 24 hotspots 10 times
#define SLICE_MASK_HOLD_NS 1000U
#define SLICE_MASK_LATE_NS 300U
static void __no_inline_not_in_flash_func(sliceMaskPhase)(
    const RomemulEntry* rom) {
  volatile BenchSlices* res = &vcsromBenchSlices;
  const uint32_t hold = nsCycles(SLICE_MASK_HOLD_NS);
  const uint32_t late = nsCycles(SLICE_MASK_LATE_NS);
  for (uint32_t trial = 0; trial < SLICE_MASK_TRIALS; trial++) {
    const uint32_t hotspot = SLICE_FIRST + (trial % SLICE_HOTSPOTS);
    const uint32_t plain = fixedAddr(trial);
    putAddr(plain);
    (void)waitByte(frameByte(rom, 0, plain), cycles());
    const uint32_t start = cycles();
    putAddr(hotspot);
    uint32_t released = TIMEOUT_CYCLES;
    bool redriven = false;
    uint32_t elapsed = 0;
    while ((elapsed = cycles() - start) < hold) {
      const bool driven = dataDriven();
      if (!driven && released == TIMEOUT_CYCLES) {
        released = elapsed;
      } else if (driven && released != TIMEOUT_CYCLES) {
        redriven = true;
      }
    }
    res->maskChecked++;
    if (released > late || redriven) res->maskDriven++;
    if (released != TIMEOUT_CYCLES && released > res->maskReleaseMaxCycles) {
      res->maskReleaseMaxCycles = released;
    }
    const uint32_t offset = hotspot - SLICE_FIRST;
    shown[offset >> SLICE_GROUP_BITS] =
        offset & ((1U << SLICE_GROUP_BITS) - 1U);
  }
}

static void slicePhase(const RomemulEntry* rom) {
  volatile BenchSlices* res = &vcsromBenchSlices;
  res->crossChecked = res->crossLate = 0;
  res->crossMaxCycles = res->crossSumCycles = 0;
  res->syncFails = 0;
  res->failCount = 0;
  res->maskChecked = res->maskDriven = res->maskReleaseMaxCycles = 0;
  crossPhase(rom);
  sweepPhase(rom);
  sliceMaskPhase(rom);
  putAddr(fixedAddr(0));
  slicesSync(rom);
  res->runs++;
}
#elif defined(VCSROM_SCHEME_VALUE) && (VCSROM_SCHEME_VALUE != 0)
// 3F: the address written to switch (with CE low in the selects).
static __force_inline bool isSliceHotspot(uint32_t addr) {
  return addr == BANK_HOTSPOT;
}
#else
static __force_inline bool isSliceHotspot(uint32_t addr) {
  (void)addr;
  return false;
}
#endif

// An address the walk and the selects skip: it would switch.
static __force_inline bool isHotspot(uint32_t addr) {
  return isBankHotspot(addr) || isSliceHotspot(addr) || addr < SC_PORTS_END;
}

volatile BenchSuperchip vcsromBenchSuperchip;

#if (defined(VCSROM_SCHEME_SUPERCHIP) && (VCSROM_SCHEME_SUPERCHIP != 0)) || \
    (defined(VCSROM_SCHEME_VALUE) && (VCSROM_SCHEME_VALUE != 0)) ||         \
    (defined(VCSROM_SCHEME_NEXT) && (VCSROM_SCHEME_NEXT != 0)) ||           \
    (defined(VCSROM_SCHEME_DPC) && (VCSROM_SCHEME_DPC != 0))
// Played writes (the RAM's, 3F's switch): D0-D7 go to SIO for the writes
// (the data state machine cannot drive them meanwhile) and back to PIO1 for
// the read-back.
#define SC_CYCLE_NS 838U  // the 6507's bus cycle on NTSC (the shorter)
#define SC_HOLD_NS 20U    // the data held after the address changes
#define SC_SETTLE_NS 2000U

static __force_inline uint32_t scCycles(uint32_t nanoseconds) {
  return (uint32_t)((uint64_t)nanoseconds * vcsromBench.clkSysHz / NS_PER_S);
}

static void scDataPins(enum gpio_function_rp2350 function) {
  for (uint pin = DATA_GPIO_BASE; pin < DATA_GPIO_BASE + DATA_PIN_COUNT;
       pin++) {
    gpio_set_function(pin, function);
  }
}
#endif

#if defined(VCSROM_SCHEME_SUPERCHIP) && (VCSROM_SCHEME_SUPERCHIP != 0)
// The RAM: the bench plays the 6507's writes, then reads the bytes back
// through the read port.
#define SC_PLAIN 0x800U  // ordinary addresses around the writes
#define SC_TRANSIENT_TRIALS 64U
#define SC_MASK_HOLD_NS 1000U
#define SC_MASK_LATE_NS 300U
#define SC_VALUE_STEP 37U
#define SC_GAP_STEP 91U
static const uint32_t scDataNs[BENCH_SC_DATA] = {400, 300, 200, 150, 100, 60};
static const uint32_t scTransientNs[BENCH_SC_TRANSIENTS] = {100, 200, 250, 300,
                                                            350};
// The 6507's lines settle within ~300 ns: no longer skew is possible.
static const uint32_t scSkewNs[BENCH_SC_SKEWS] = {100, 200, 300};
#define SC_LONG_DATA_NS 400U        // writes whose result is not in question
#define SC_SKEW_DATA_NS 200U        // the 6507's byte: the cycle's last ~200 ns
#define SC_SKEW_PAIR (SC_RAM / 2U)  // a write to byte i skewed through i + half

// One write: the write-port address, D0-D7 driven with `value` for the
// cycle's last `dataCycles`, then the next address; the data held a moment.
// With `skewCycles`, the address is `skewed` that long first (the lines
// settling at different instants), the write's for the rest of the cycle.
static void __no_inline_not_in_flash_func(scPlayWrite)(uint32_t index,
                                                       uint32_t value,
                                                       uint32_t dataCycles,
                                                       uint32_t skewed,
                                                       uint32_t skewCycles) {
  const uint32_t cycle = scCycles(SC_CYCLE_NS);
  const uint32_t hold = scCycles(SC_HOLD_NS);
  sio_hw->gpio_hi_clr = DATA_MASK;
  sio_hw->gpio_hi_set = value;
  const uint32_t start = cycles();
  if (skewCycles != 0) {
    putBus(SC_WRITE_PORT + skewed, true);
    waitCycles(start, skewCycles);
  }
  putBus(SC_WRITE_PORT + index, true);
  waitCycles(start, cycle - dataCycles);
  sio_hw->gpio_hi_oe_set = DATA_MASK;
  waitCycles(start, cycle);
  const uint32_t next = cycles();
  putBus(SC_PLAIN + index, true);
  waitCycles(next, hold);
  sio_hw->gpio_hi_oe_clr = DATA_MASK;
}

static __force_inline uint32_t scValue(uint32_t index, uint32_t gap) {
  return ((index * SC_VALUE_STEP) + (gap * SC_GAP_STEP) + 1U) & DATA_MASK;
}

static void __no_inline_not_in_flash_func(scPhase)(const RomemulEntry* rom) {
  volatile BenchSuperchip* results = &vcsromBenchSuperchip;
  const uint32_t settle = scCycles(SC_SETTLE_NS);
  results->dataGaps = BENCH_SC_DATA;
  results->trials = SC_RAM;
  for (uint32_t gap = 0; gap < BENCH_SC_DATA; gap++) {
    results->dataNs[gap] = scDataNs[gap];
    results->dataWrong[gap] = 0;
    // Every RAM byte written, a value the byte did not hold.
    sio_hw->gpio_hi_oe_clr = DATA_MASK;
    scDataPins(GPIO_FUNC_SIO);
    for (uint32_t index = 0; index < SC_RAM; index++) {
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      scPlayWrite(index, scValue(index, gap), scCycles(scDataNs[gap]), 0, 0);
    }
    scDataPins(GPIO_FUNC_PIO1);
    for (uint32_t index = 0; index < SC_RAM; index++) {
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      const uint32_t start = cycles();
      putBus(SC_READ_PORT + index, true);
      if (waitByte((uint8_t)scValue(index, gap), start) >= TIMEOUT_CYCLES) {
        results->dataWrong[gap]++;
      }
    }
  }
  // Skewed writes: bytes 0-63 written through bytes 64-127 first. Before
  // each step bytes 64-127 get fresh values with long writes; they must
  // keep them.
  results->skews = BENCH_SC_SKEWS;
  results->skewTrials = SC_SKEW_PAIR;
  for (uint32_t step = 0; step < BENCH_SC_SKEWS; step++) {
    results->skewNs[step] = scSkewNs[step];
    results->skewWrong[step] = results->skewCorrupt[step] = 0;
    const uint32_t gap = BENCH_SC_DATA + step;      // values none held yet
    const uint32_t heldGap = gap + BENCH_SC_SKEWS;  // bytes 64-127's values
    sio_hw->gpio_hi_oe_clr = DATA_MASK;
    scDataPins(GPIO_FUNC_SIO);
    for (uint32_t index = SC_SKEW_PAIR; index < SC_RAM; index++) {
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      scPlayWrite(index, scValue(index, heldGap), scCycles(SC_LONG_DATA_NS), 0,
                  0);
    }
    for (uint32_t index = 0; index < SC_SKEW_PAIR; index++) {
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      scPlayWrite(index, scValue(index, gap), scCycles(SC_SKEW_DATA_NS),
                  index + SC_SKEW_PAIR, scCycles(scSkewNs[step]));
    }
    scDataPins(GPIO_FUNC_PIO1);
    for (uint32_t index = 0; index < SC_SKEW_PAIR; index++) {
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      uint32_t start = cycles();
      putBus(SC_READ_PORT + index, true);
      if (waitByte((uint8_t)scValue(index, gap), start) >= TIMEOUT_CYCLES) {
        results->skewWrong[step]++;
      }
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      const uint32_t other = index + SC_SKEW_PAIR;
      start = cycles();
      putBus(SC_READ_PORT + other, true);
      if (waitByte((uint8_t)scValue(other, heldGap), start) >= TIMEOUT_CYCLES) {
        results->skewCorrupt[step]++;
      }
    }
  }
  // Transients: nothing driven, the write-port address only passed through.
  results->transients = BENCH_SC_TRANSIENTS;
  results->transientTrials = SC_TRANSIENT_TRIALS;
  for (uint32_t step = 0; step < BENCH_SC_TRANSIENTS; step++) {
    results->transientNs[step] = scTransientNs[step];
    const uint32_t length = scCycles(scTransientNs[step]);
    const uint32_t before = vcsromSuperchip.writes;
    for (uint32_t trial = 0; trial < SC_TRANSIENT_TRIALS; trial++) {
      putBus(SC_PLAIN, true);
      waitCycles(cycles(), settle);
      const uint32_t start = cycles();
      putBus(SC_WRITE_PORT + (trial % SC_RAM), true);
      waitCycles(start, length);
      putBus(SC_PLAIN + 1U, true);
    }
    putBus(SC_PLAIN, true);
    waitCycles(cycles(), settle);
    results->transientWrites[step] = vcsromSuperchip.writes - before;
  }
  // The write port never driven: from a driven address to each write-port
  // address, held; released in time and never driven again.
  const uint32_t hold = scCycles(SC_MASK_HOLD_NS);
  const uint32_t late = scCycles(SC_MASK_LATE_NS);
  results->maskChecked = results->maskDriven = results->maskReleaseMaxCycles =
      0;
  for (uint32_t index = 0; index < SC_RAM; index++) {
    putBus(SC_PLAIN, true);
    (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[SC_PLAIN]), cycles());
    const uint32_t start = cycles();
    putBus(SC_WRITE_PORT + index, true);
    uint32_t released = TIMEOUT_CYCLES;
    bool redriven = false;
    uint32_t elapsed = 0;
    while ((elapsed = cycles() - start) < hold) {
      const bool driven = dataDriven();
      if (!driven && released == TIMEOUT_CYCLES) {
        released = elapsed;
      } else if (driven && released != TIMEOUT_CYCLES) {
        redriven = true;
      }
    }
    results->maskChecked++;
    if (released > late || redriven) results->maskDriven++;
    if (released != TIMEOUT_CYCLES &&
        released > results->maskReleaseMaxCycles) {
      results->maskReleaseMaxCycles = released;
    }
  }
  putBus(SC_PLAIN, true);
  results->writes = vcsromSuperchip.writes;
  results->rejects = vcsromSuperchip.rejects;
  results->runs++;
}
#endif

volatile BenchTiger vcsromBenchTiger;
volatile BenchFe vcsromBenchFe;
volatile BenchDpc vcsromBenchDpc;

#if (defined(VCSROM_SCHEME_VALUE) && (VCSROM_SCHEME_VALUE != 0)) || \
    (defined(VCSROM_SCHEME_NEXT) && (VCSROM_SCHEME_NEXT != 0))
// Data the console drives with CE low (3F's write, the RIOT's byte in FE's
// RTS) forced through the pads' overrides (the data state machine has let
// go), on the pins core 1 reads only (core 1 masks the rest) and with plain
// stores, so the release is a few cycles (a read-modify-write of all 8 pads
// took ~500 ns, which a switch straight after the write then showed).
#define PAD_FORCED_LOW                      \
  ((IO_BANK0_GPIO0_CTRL_OUTOVER_VALUE_LOW   \
    << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB) |   \
   (IO_BANK0_GPIO0_CTRL_OEOVER_VALUE_ENABLE \
    << IO_BANK0_GPIO0_CTRL_OEOVER_LSB))
#define PAD_FORCED_HIGH                     \
  ((IO_BANK0_GPIO0_CTRL_OUTOVER_VALUE_HIGH  \
    << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB) |   \
   (IO_BANK0_GPIO0_CTRL_OEOVER_VALUE_ENABLE \
    << IO_BANK0_GPIO0_CTRL_OEOVER_LSB))
#define PAD_OVERRIDES \
  (IO_BANK0_GPIO0_CTRL_OUTOVER_BITS | IO_BANK0_GPIO0_CTRL_OEOVER_BITS)
static uint32_t padCtrl[DATA_PIN_COUNT];  // the pads' ctrl, not forced
static uint32_t forceLead;  // the forcing's time to the pins, measured

// D0-D7's pins first to first + count - 1 forced to `value`'s bits, or
// (`force` false) back to the data state machine.
static __force_inline void forcePins(uint first, uint count, uint32_t value,
                                     bool force) {
  for (uint pin = first; pin < first + count; pin++) {
    const uint32_t over = !force                            ? 0U
                          : ((value >> (pin - first)) & 1U) ? PAD_FORCED_HIGH
                                                            : PAD_FORCED_LOW;
    io_bank0_hw->io[DATA_GPIO_BASE + pin].ctrl = padCtrl[pin] | over;
  }
}

// The pads' ctrl saved, and how long the forcing takes to show on the pins
// (CE low on `idle`: nothing else drives them): forceLead, returned.
static uint32_t forceSetup(uint first, uint count, uint32_t idle) {
  for (uint pin = 0; pin < DATA_PIN_COUNT; pin++) {
    padCtrl[pin] = io_bank0_hw->io[DATA_GPIO_BASE + pin].ctrl & ~PAD_OVERRIDES;
  }
  putBus(idle, false);
  const uint32_t values = 1U << count;
  const uint32_t mask = (values - 1U) << first;
  uint32_t most = 0;
  for (uint32_t value = 0; value < 2U * values; value++) {
    const uint32_t want = (value % values) << first;
    const uint32_t from = cycles();
    forcePins(first, count, value, true);
    while ((sio_hw->gpio_hi_in & mask) != want &&
           cycles() - from < TIMEOUT_CYCLES) {
    }
    const uint32_t took = cycles() - from;
    if (took > most) most = took;
  }
  forcePins(first, count, 0, false);
  forceLead = most;
  return most;
}
#endif

#if defined(VCSROM_SCHEME_VALUE) && (VCSROM_SCHEME_VALUE != 0)
// 3F: frame k is slice k at $000-$7FF (quarters 0-1), the last slice above.
// The slice number forced on D0-D1 (4 slices) for the write.
#define TIGER_TRIALS 256U
#define TIGER_SLICES VCSROM_SCHEME_BANKS
#define TIGER_VALUE_PINS ((uint)__builtin_ctz(TIGER_SLICES))
#define TIGER_HALF 0x800U   // the switched half: $000-$7FF
#define TIGER_FIXED 0xC00U  // a fetch in the fixed half
#define TIGER_LATE_NS 400U
#define TIGER_SCATTER 0x2A7U
#define TIGER_PREVIOUS 0x080U  // the write's address before it settles
#define TIGER_SETTLE_NS 300U   // the 6507's lines settle within ~300 ns
// The cases. Code in the fixed half (the games) reaches the switched half
// one fetch after the write at the soonest (a 6507 fetches the next opcode
// at PC+2 after a store; reaching the other half takes two cycles more);
// code in the switched half switching it fetches there straight after.
static const uint32_t tigerGapNs[BENCH_TIGER_CASES] = {SC_CYCLE_NS, SC_CYCLE_NS,
                                                       0, 0};
// The 6507 drives its write data for the cycle's last ~218 ns; 100 ns is a
// margin, reported, not required. The bench forces the pins one store each,
// landing up to ~16 cycles apart: core 1 then sees a mix of the two numbers
// first (the 6507's lines settle within a few ns). In the switched half
// core 1 writes the table for each value (~30 cycles), so with 100 ns the
// address can move before it samples the target again: 0-32 of 256 wrong,
// by build (the code's layout).
static const uint32_t tigerDataNs[BENCH_TIGER_CASES] = {200, 100, 200, 100};
static const uint32_t tigerFromSwitched[BENCH_TIGER_CASES] = {0, 0, 1, 1};
// The timed sequence's cycle counts, computed once (no division inside it).
static uint32_t tigerCycle;
static uint32_t tigerAddrSettle;
static uint32_t tigerSettle;
#define TIGER_TRACED 5U  // the trial of each case traced
#define TIGER_TRACE_CYCLES 300U
#define TIGER_NO_BYTE 0x100U
static volatile uint32_t* tigerTrace;  // NULL: not traced
static bool tigerLanded;  // the target's number on the pins at the end

// The pins core 1 reads forced to `value`, or (`force` false) back to the
// data state machine.
static __force_inline void tigerForce(uint32_t value, bool force) {
  forcePins(0, TIGER_VALUE_PINS, value, force);
}

// An address in the switched half whose byte differs between the slices.
static uint32_t tigerAddr(const RomemulEntry* rom, uint32_t from,
                          uint32_t target, uint32_t seed) {
  uint32_t addr = (seed * TIGER_SCATTER) % TIGER_HALF;
  if (from == target) return addr;
  for (uint32_t step = 0; step < TIGER_HALF; step++) {
    if (ROMEMUL_ENTRY_BYTE(rom[(from * BANK_SIZE) + addr]) !=
            ROMEMUL_ENTRY_BYTE(rom[(target * BANK_SIZE) + addr]) &&
        addr != BANK_HOTSPOT) {
      break;
    }
    addr = (addr + 1U) % TIGER_HALF;
  }
  return addr;
}

// One switch to slice `target`: a fetch at `before` (CE high)
// with time to settle, then the 6507's write cycle (CE low):
// TIGER_PREVIOUS while the lines settle, then $03F with another slice's
// number, `target` only for the last `data` cycles. Then, `gap` nonzero, a
// fetch in the fixed half and `gap` later `addr`, in the switched half;
// `gap` 0, `addr` straight away. The cycles from `addr` to the new slice's
// byte, or TIMEOUT_CYCLES.
static uint32_t __no_inline_not_in_flash_func(tigerSwitch)(
    const RomemulEntry* rom, uint32_t before, uint32_t addr, uint32_t target,
    uint32_t gap, uint32_t data) {
  const uint8_t want = ROMEMUL_ENTRY_BYTE(rom[(target * BANK_SIZE) + addr]);
  const uint32_t cycle = tigerCycle;
  putBus(before, true);
  waitCycles(cycles(), tigerSettle);
  const uint32_t start = cycles();
  putBus(TIGER_PREVIOUS, false);
  tigerForce((target + 1U) % TIGER_SLICES, true);
  waitCycles(start, tigerAddrSettle);
  putBus(BANK_HOTSPOT, false);
  // The target's number on the pins `data` before the cycle's end at least
  // (the forcing lands within tigerForceLead).
  waitCycles(start, cycle - data - forceLead);
  tigerForce(target, true);
  if (gap == 0) {
    // Released in the cycle's last forceLead, keeping their level (CE is
    // low: nothing else drives them), so the release is over when the
    // address moves: its stores overlapping the address change held the
    // engine's new byte back by ~170 ns.
    waitCycles(start, cycle - forceLead);
    tigerForce(0, false);
  }
  waitCycles(start, cycle);
  tigerLanded = (sio_hw->gpio_hi_in & (TIGER_SLICES - 1U)) == target;
  uint32_t next = cycles();
  if (gap != 0) {
    putBus(TIGER_FIXED, true);
    tigerForce(0, false);  // during the fetch in the fixed half
    waitCycles(next, gap);
    next = cycles();
  }
  putBus(addr, true);
  if (tigerTrace == NULL) return waitByte(want, next);
  // Traced: every change of D0-D7 for TIGER_TRACE_CYCLES.
  uint32_t took = TIMEOUT_CYCLES;
  uint32_t last = TIGER_NO_BYTE;
  uint32_t count = 0;
  uint32_t elapsed = 0;
  while ((elapsed = cycles() - next) < TIGER_TRACE_CYCLES) {
    const uint32_t byte = dataPins();
    if (byte == last) continue;
    last = byte;
    if (count < BENCH_TRACE_SAMPLES) tigerTrace[count++] = elapsed << 8 | byte;
    if (byte == want && took == TIMEOUT_CYCLES) took = elapsed;
  }
  return took;
}

static void __no_inline_not_in_flash_func(tigerPhase)(const RomemulEntry* rom) {
  volatile BenchTiger* results = &vcsromBenchTiger;
  const uint32_t late = scCycles(TIGER_LATE_NS);
  const uint32_t settle = scCycles(SC_SETTLE_NS);
  const uint32_t wholeData = scCycles(SC_CYCLE_NS - TIGER_SETTLE_NS);
  results->forceMaxCycles = forceSetup(0, TIGER_VALUE_PINS, TIGER_PREVIOUS);
  tigerCycle = scCycles(SC_CYCLE_NS);
  tigerAddrSettle = scCycles(TIGER_SETTLE_NS);
  tigerSettle = settle;
  uint32_t current = 0;
  // Slice 0 first, with time to spare (the slice shown is not known).
  (void)tigerSwitch(rom, TIGER_FIXED, 0, 0, settle, wholeData);
  results->trials = TIGER_TRIALS;
  for (uint32_t index = 0; index < BENCH_TIGER_CASES; index++) {
    results->gapNs[index] = tigerGapNs[index];
    results->dataNs[index] = tigerDataNs[index];
    results->fromSwitched[index] = tigerFromSwitched[index];
    results->late[index] = results->maxCycles[index] = 0;
    results->failStale[index] = results->failMixed[index] = 0;
    results->notLanded[index] = results->failNotLanded[index] = 0;
    const uint32_t gap = scCycles(tigerGapNs[index]);
    const uint32_t data = scCycles(tigerDataNs[index]);
    for (uint32_t trial = 0; trial < TIGER_TRIALS; trial++) {
      const uint32_t target =
          (current + 1U + (trial % (TIGER_SLICES - 1U))) % TIGER_SLICES;
      const uint32_t addr = tigerAddr(rom, current, target, trial);
      // Code in the switched half: the fetch before, next to `addr`.
      const uint32_t before =
          tigerFromSwitched[index] ? addr ^ 1U : TIGER_FIXED;
      if (trial == TIGER_TRACED) {
        for (uint32_t i = 0; i < BENCH_TRACE_SAMPLES; i++) {
          results->trace[index][i] = 0;
        }
        results->traceOld[index] =
            ROMEMUL_ENTRY_BYTE(rom[(current * BANK_SIZE) + addr]);
        results->traceWant[index] =
            ROMEMUL_ENTRY_BYTE(rom[(target * BANK_SIZE) + addr]);
        tigerTrace = results->trace[index];
      }
      const uint32_t took = tigerSwitch(rom, before, addr, target, gap, data);
      tigerTrace = NULL;
      if (took >= TIMEOUT_CYCLES || took > late) results->late[index]++;
      if (took < TIMEOUT_CYCLES && took > results->maxCycles[index]) {
        results->maxCycles[index] = took;
      }
      if (!tigerLanded) results->notLanded[index]++;
      if (took >= TIMEOUT_CYCLES) {
        if (!tigerLanded) results->failNotLanded[index]++;
        if (vcsromBanks.current == (target + 1U) % TIGER_SLICES) {
          results->failStale[index]++;
        } else {
          results->failMixed[index]++;
        }
        // Not shown: show it with time to spare.
        (void)tigerSwitch(rom, TIGER_FIXED, addr, target, settle, wholeData);
      }
      current = target;
    }
  }
  (void)tigerSwitch(rom, TIGER_FIXED, 0, 0, settle, wholeData);  // slice 0
  putBus(TIGER_FIXED, true);
  results->switches = vcsromBanks.switches;
  results->strays = vcsromBanks.strays;
  results->runs++;
}
#endif

#if BANK_NEXT
// FE: two banks, the bank the cycle after $01FE latches ((D5-D7 ^ 7) & 1:
// D5 set, bank 0). The 6507's cycles are played whole, each SC_CYCLE_NS.
#define FE_TRIALS 256U
#define FE_STACK_LOW 0x1FEU   // the switch's address (BANK_HOTSPOT)
#define FE_STACK_HIGH 0x1FFU  // the other byte of the address pushed
#define FE_D5 5U
#define FE_XOR_ALL 7U     // D5-D7 inverted
#define FE_IDLE 0x080U    // CE low elsewhere (RIOT RAM)
#define FE_BEFORE 0x800U  // the fetch before (the JSR or RTS opcode)
#define FE_RIOT_NS 200U   // the RIOT's byte on D0-D7, the cycle's last
#define FE_LATE_NS 400U
static uint32_t feCycle;
static uint32_t feSettle;
static uint32_t feRiot;

static __force_inline uint32_t feBankOf(uint32_t byte) {
  return ((byte >> FE_D5) ^ FE_XOR_ALL) & 1U;
}

// An address whose byte picks bank `target` in both banks (a JSR's target
// high byte, whichever bank is mapped), near `seed`, and not `avoid` (the
// address fetched next: core 1 ends the deciding cycle when the address
// changes; a 6507's JSR target is never its own operand's address).
static uint32_t feOperand(const RomemulEntry* rom, uint32_t target,
                          uint32_t seed, uint32_t avoid) {
  uint32_t addr = (seed * SCATTER) % BANK_SIZE;
  for (uint32_t step = 0; step < BANK_SIZE; step++) {
    if (addr != avoid && feBankOf(ROMEMUL_ENTRY_BYTE(rom[addr])) == target &&
        feBankOf(ROMEMUL_ENTRY_BYTE(rom[BANK_SIZE + addr])) == target) {
      break;
    }
    addr = (addr + 1U) % BANK_SIZE;
  }
  return addr;
}

static void feInit(void) {
  feCycle = scCycles(SC_CYCLE_NS);
  feSettle = scCycles(SC_SETTLE_NS);
  feRiot = scCycles(FE_RIOT_NS);
}

// D5 forced on the bus as the 6507 or the RIOT drives it: `bit` in the
// cycle starting at `start`, its last `data` cycles at least, released in
// its last forceLead (the pins keep their level: CE is low).
static __force_inline void feDrive(uint32_t start, uint32_t data,
                                   uint32_t bit) {
  waitCycles(start, feCycle - data - forceLead);
  forcePins(FE_D5, 1, bit, true);
  waitCycles(start, feCycle - forceLead);
  forcePins(FE_D5, 1, 0, false);
  waitCycles(start, feCycle);
}

#define FE_JSR 0U
#define FE_RTS 1U
#define FE_JSR_AT_FE 2U

// One JSR, RTS or JSR with the stack at $FE (`kind`) switching from bank
// `from` to `target`; the cycles from the address after the deciding cycle
// to the new bank's byte, or TIMEOUT_CYCLES.
static uint32_t __no_inline_not_in_flash_func(feSwitch)(const RomemulEntry* rom,
                                                        uint32_t from,
                                                        uint32_t target,
                                                        uint32_t kind,
                                                        uint32_t seed) {
  const uint32_t addr = differingAddr(rom, from, target, seed);
  const uint8_t want = ROMEMUL_ENTRY_BYTE(rom[(target * BANK_SIZE) + addr]);
  const uint32_t operand = feOperand(rom, target, seed, addr);
  const uint32_t cycle = feCycle;
  const uint32_t picks = target == 0 ? 1U : 0U;  // D5 that picks `target`
  putBus(FE_BEFORE, true);
  waitCycles(cycles(), feSettle);
  const uint32_t start = cycles();
  if (kind == FE_JSR_AT_FE) {
    putBus(FE_STACK_LOW, false);  // the dummy read, D5 the other bank
    feDrive(start, cycle - forceLead, picks ^ 1U);
    feDrive(start + cycle, feRiot, picks);  // PCH pushed there
    putBus(FE_STACK_LOW - 1U, false);       // PCL pushed to $01FD
    feDrive(start + (2U * cycle), feRiot, picks ^ 1U);
  } else if (kind == FE_JSR) {
    putBus(FE_STACK_HIGH, false);  // PCH pushed
    waitCycles(start, cycle);
    putBus(FE_STACK_LOW, false);  // PCL pushed
    waitCycles(start, 2U * cycle);
    putBus(operand, true);  // the target's high byte, the engine's
    waitCycles(start, 3U * cycle);
  } else {
    putBus(FE_STACK_LOW, false);  // PCL pulled
    waitCycles(start, cycle);
    putBus(FE_STACK_HIGH, false);  // PCH pulled: the RIOT's byte, D5
    feDrive(start + cycle, feRiot, picks);
  }
  const uint32_t next = cycles();
  putBus(addr, true);
  return waitByte(want, next);
}

// Bank 0 mapped, whichever bank was: a JSR to it.
static void feSync(const RomemulEntry* rom) {
  feInit();
  (void)feSwitch(rom, 1U, 0, FE_JSR, 0);
  putBus(FE_BEFORE, true);
}

static void __no_inline_not_in_flash_func(fePhase)(const RomemulEntry* rom) {
  volatile BenchFe* results = &vcsromBenchFe;
  feInit();
  results->forceMaxCycles = forceSetup(FE_D5, 1, FE_IDLE);
  const uint32_t late = scCycles(FE_LATE_NS);
  uint32_t current = 0;
  (void)feSwitch(rom, 1U, 0, FE_JSR, 0);
  results->trials = FE_TRIALS;
  for (uint32_t index = 0; index < BENCH_FE_CASES; index++) {
    results->late[index] = results->never[index] = 0;
    results->maxCycles[index] = results->sumCycles[index] = 0;
    for (uint32_t trial = 0; trial < FE_TRIALS; trial++) {
      const uint32_t target = current ^ 1U;
      const uint32_t took = feSwitch(rom, current, target, index, trial);
      if (took >= TIMEOUT_CYCLES) {
        results->never[index]++;
        (void)feSwitch(rom, current, target, FE_JSR, trial);  // resync
      } else {
        results->sumCycles[index] += took;
        if (took > results->maxCycles[index]) {
          results->maxCycles[index] = took;
        }
      }
      if (took >= TIMEOUT_CYCLES || took > late) results->late[index]++;
      current = target;
    }
  }
  if (current != 0) (void)feSwitch(rom, current, 0, FE_JSR, 0);
  putBus(FE_BEFORE, true);
  results->switches = vcsromBanks.switches;
  results->strays = vcsromBanks.strays;
  results->runs++;
}
#endif

#if defined(VCSROM_SCHEME_DPC) && (VCSROM_SCHEME_DPC != 0)
// DPC+'s data fetchers. D0-D7 on SIO for the pointer writes (CE high: the
// registers' entries are never driven), back on PIO1 for the reads.
#define DPC_TRIALS 64U       // pointer sets a case
#define DPC_BENCH_READS 16U  // reads after each
#define DPC_FETCHERS 8U
#define DPC_DATA_ADDR 0x008U  // DF0DATA
#define DPC_LOW_ADDR 0x050U   // DF0LOW
#define DPC_HI_ADDR 0x068U    // DF0HI
#define DPC_OTHER 0x800U      // the instructions' other fetches
#define DPC_COUNTER_MASK 0xFFFU
// The first wrong read: the fetcher, the counter and the byte seen, packed.
#define DPC_WRONG_FETCHER_SHIFT 24U
#define DPC_WRONG_COUNTER_SHIFT 8U
#define DPC_COUNTER_STEP 0x93U
#define DPC_FETCHER_STEP 0x1C0U
#define DPC_DATA_NS 200U  // the 6507's byte, the cycle's last
#define DPC_HOLD_NS 20U
#define DPC_LATE_NS 300U
// Cycles from DFxLOW's write to DFxHI's: at least the next `sta`'s three
// fetches.
#define DPC_BETWEEN_WRITES 3U
#define DPC_WRITE_ADDR 0x078U  // DF0WRITE
#define DPC_PUSH_ADDR 0x060U   // DF0PUSH
#define DPC_WRITE_AREA 0xF00U  // the test ROM's write area
#define DPC_WRITE_SPAN 0x0F8U
#define DPC_WRITE_TRIALS 32U
#define DPC_WRITES 4U
#define DPC_PUSHES 2U
#define DPC_VALUE_STEP 37U
#define DPC_GAP_STEP 91U
#define DPC_FLIP 0x55U
#define DPC_PUSH_FLIP 0xA5U
#define DPC_READ_PACE 4U  // cycles from one read back to the next
#define DPC_SKEW_TRIALS 32U
#define DPC_SKEW_READS 4U
#define DPC_VICTIM_STEP 3U       // the fetcher whose DFxWRITE is skewed through
#define DPC_VICTIM_OFFSET 0x80U  // its byte, away from the reads
// The 6507's lines settle within ~300 ns.
static const uint32_t dpcSkewNs[BENCH_DPC_SKEWS] = {100, 200, 300};
// Bus cycles from one read of a fetcher to the next: `lda DFxDATA` (its
// three fetches between), a fast fetch's `lda #` (one).
static const uint32_t dpcPace[BENCH_DPC_CASES] = {4, 2};

// One write cycle of `value` to register `addr`, the 6507's byte the
// cycle's last `data` cycles; then DPC_OTHER. The cycles at its end.
static uint32_t __no_inline_not_in_flash_func(dpcPlayWrite)(uint32_t addr,
                                                            uint32_t value,
                                                            uint32_t cycle,
                                                            uint32_t data,
                                                            uint32_t hold) {
  sio_hw->gpio_hi_clr = DATA_MASK;
  sio_hw->gpio_hi_set = value;
  const uint32_t start = cycles();
  putBus(addr, true);
  waitCycles(start, cycle - data);
  sio_hw->gpio_hi_oe_set = DATA_MASK;
  waitCycles(start, cycle);
  const uint32_t next = cycles();
  putBus(DPC_OTHER, true);
  waitCycles(next, hold);
  sio_hw->gpio_hi_oe_clr = DATA_MASK;
  return next;
}

// A write cycle as dpcPlayWrite's, its address `skewed` for its first
// `skew` cycles (the 6507's lines settling through another register).
static uint32_t __no_inline_not_in_flash_func(dpcPlaySkewed)(
    uint32_t addr, uint32_t skewed, uint32_t skew, uint32_t value,
    uint32_t cycle, uint32_t data, uint32_t hold) {
  sio_hw->gpio_hi_clr = DATA_MASK;
  sio_hw->gpio_hi_set = value;
  const uint32_t start = cycles();
  putBus(skewed, true);
  waitCycles(start, skew);
  putBus(addr, true);
  waitCycles(start, cycle - data);
  sio_hw->gpio_hi_oe_set = DATA_MASK;
  waitCycles(start, cycle);
  const uint32_t next = cycles();
  putBus(DPC_OTHER, true);
  waitCycles(next, hold);
  sio_hw->gpio_hi_oe_clr = DATA_MASK;
  return next;
}

// Fetcher `fetcher` pointed at `counter` (DFxLOW, then DFxHI), D0-D7 left
// on SIO; every write DPC_BETWEEN_WRITES cycles after the last, as the
// 6507's are. The cycles at the DFxHI write's end.
static uint32_t dpcPoint(uint32_t fetcher, uint32_t counter, uint32_t cycle,
                         uint32_t data, uint32_t hold) {
  const uint32_t lowEnd = dpcPlayWrite(DPC_LOW_ADDR + fetcher,
                                       counter & DATA_MASK, cycle, data, hold);
  waitCycles(lowEnd, DPC_BETWEEN_WRITES * cycle);
  const uint32_t hiEnd =
      dpcPlayWrite(DPC_HI_ADDR + fetcher, counter >> 8, cycle, data, hold);
  waitCycles(hiEnd, DPC_BETWEEN_WRITES * cycle);
  return hiEnd;
}

// `count` reads of fetcher `fetcher`, each against `expect`'s bytes in
// order: the bytes wrong (D0-D7 on PIO1).
static uint32_t dpcReadBack(uint32_t fetcher, const uint8_t* expect,
                            uint32_t count, uint32_t cycle) {
  uint32_t wrong = 0;
  for (uint32_t read = 0; read < count; read++) {
    const uint32_t start = cycles();
    putBus(DPC_DATA_ADDR + fetcher, true);
    if (waitByte(expect[read], start) >= TIMEOUT_CYCLES) wrong++;
    waitCycles(start, cycle);
    putBus(DPC_OTHER, true);
    waitCycles(start, DPC_READ_PACE * cycle);
  }
  return wrong;
}

// DFxWRITE and DFxPUSH (the display RAM's write area): fetcher A writes
// DPC_WRITES bytes where B already points (B's entry refilled from A's
// write), B reads them back; A pushes DPC_PUSHES below its counter, C
// reads those.
static void dpcWritePhase(const uint8_t* display, uint32_t cycle, uint32_t data,
                          uint32_t hold, uint32_t settle) {
  volatile BenchDpc* results = &vcsromBenchDpc;
  results->writeTrials = DPC_WRITE_TRIALS;
  results->writeWrong = 0;
  for (uint32_t trial = 0; trial < DPC_WRITE_TRIALS; trial++) {
    const uint32_t writer = trial % DPC_FETCHERS;
    const uint32_t reader = (writer + 1U) % DPC_FETCHERS;
    const uint32_t pusher = (writer + 2U) % DPC_FETCHERS;
    const uint32_t place =
        DPC_WRITE_AREA + ((trial * DPC_WRITES * 2U) % DPC_WRITE_SPAN);
    uint8_t written[DPC_WRITES];
    for (uint32_t i = 0; i < DPC_WRITES; i++) {
      written[i] =
          (uint8_t)((trial * DPC_VALUE_STEP) + (i * DPC_GAP_STEP) + 1U);
      if (written[i] == display[place + i]) written[i] ^= DPC_FLIP;
    }
    putBus(DPC_OTHER, true);
    sio_hw->gpio_hi_oe_clr = DATA_MASK;
    scDataPins(GPIO_FUNC_SIO);
    waitCycles(cycles(), settle);
    (void)dpcPoint(writer, place, cycle, data, hold);
    (void)dpcPoint(reader, place, cycle, data, hold);
    for (uint32_t i = 0; i < DPC_WRITES; i++) {
      const uint32_t end =
          dpcPlayWrite(DPC_WRITE_ADDR + writer, written[i], cycle, data, hold);
      waitCycles(end, DPC_BETWEEN_WRITES * cycle);
    }
    // The writer's counter is past them: two pushes below it.
    uint8_t pushed[DPC_PUSHES];
    for (uint32_t i = 0; i < DPC_PUSHES; i++) {
      pushed[i] = (uint8_t)(written[i] ^ DPC_PUSH_FLIP);
      const uint32_t end =
          dpcPlayWrite(DPC_PUSH_ADDR + writer, pushed[i], cycle, data, hold);
      waitCycles(end, DPC_BETWEEN_WRITES * cycle);
    }
    (void)dpcPoint(pusher, place + DPC_WRITES - DPC_PUSHES, cycle, data, hold);
    scDataPins(GPIO_FUNC_PIO1);
    waitCycles(cycles(), settle);
    // B saw the first DPC_WRITES - DPC_PUSHES as written, then the pushes
    // (the last pushed lowest); C the pushes.
    uint8_t seen[DPC_WRITES];
    for (uint32_t i = 0; i < DPC_WRITES - DPC_PUSHES; i++) seen[i] = written[i];
    for (uint32_t i = 0; i < DPC_PUSHES; i++) {
      seen[DPC_WRITES - 1U - i] = pushed[i];
    }
    results->writeWrong += dpcReadBack(reader, seen, DPC_WRITES, cycle);
    results->writeWrong +=
        dpcReadBack(pusher, seen + DPC_WRITES - DPC_PUSHES, DPC_PUSHES, cycle);
  }
}

// Skewed pointer writes: fetcher `victim` pointed at a known byte first;
// then fetcher `fetcher`'s DFxLOW and DFxHI each through `victim`'s
// DFxWRITE for the skew; `fetcher` read back, `victim`'s byte checked.
static void dpcSkewPhase(const uint8_t* display, uint32_t cycle, uint32_t data,
                         uint32_t hold, uint32_t settle) {
  volatile BenchDpc* results = &vcsromBenchDpc;
  results->skewTrials = DPC_SKEW_TRIALS;
  for (uint32_t index = 0; index < BENCH_DPC_SKEWS; index++) {
    results->skewNs[index] = dpcSkewNs[index];
    results->skewWrong[index] = results->skewCorrupt[index] = 0;
    const uint32_t skew = scCycles(dpcSkewNs[index]);
    for (uint32_t trial = 0; trial < DPC_SKEW_TRIALS; trial++) {
      const uint32_t fetcher = trial % DPC_FETCHERS;
      const uint32_t victim = (fetcher + DPC_VICTIM_STEP) % DPC_FETCHERS;
      const uint32_t counter =
          ((trial * DPC_COUNTER_STEP) + (index * DPC_FETCHER_STEP)) &
          DPC_COUNTER_MASK;
      const uint32_t place = (counter + DPC_VICTIM_OFFSET) & DPC_COUNTER_MASK;
      const uint8_t kept = display[place];
      putBus(DPC_OTHER, true);
      sio_hw->gpio_hi_oe_clr = DATA_MASK;
      scDataPins(GPIO_FUNC_SIO);
      waitCycles(cycles(), settle);
      (void)dpcPoint(victim, place, cycle, data, hold);
      const uint32_t lowEnd =
          dpcPlaySkewed(DPC_LOW_ADDR + fetcher, DPC_WRITE_ADDR + victim, skew,
                        counter & DATA_MASK, cycle, data, hold);
      waitCycles(lowEnd, DPC_BETWEEN_WRITES * cycle);
      const uint32_t hiEnd =
          dpcPlaySkewed(DPC_HI_ADDR + fetcher, DPC_WRITE_ADDR + victim, skew,
                        counter >> 8, cycle, data, hold);
      waitCycles(hiEnd, DPC_BETWEEN_WRITES * cycle);
      scDataPins(GPIO_FUNC_PIO1);
      waitCycles(cycles(), settle);
      uint8_t expect[DPC_SKEW_READS];
      for (uint32_t i = 0; i < DPC_SKEW_READS; i++) {
        expect[i] = display[(counter + i) & DPC_COUNTER_MASK];
      }
      if (dpcReadBack(fetcher, expect, DPC_SKEW_READS, cycle) != 0) {
        results->skewWrong[index]++;
      }
      if (display[place] != kept) results->skewCorrupt[index]++;
    }
  }
}

static void __no_inline_not_in_flash_func(dpcPhase)(const RomemulEntry* rom) {
  volatile BenchDpc* results = &vcsromBenchDpc;
  const uint8_t* display = banks_dpcDisplay();
  const uint32_t cycle = scCycles(SC_CYCLE_NS);
  const uint32_t data = scCycles(DPC_DATA_NS);
  const uint32_t hold = scCycles(DPC_HOLD_NS);
  const uint32_t late = scCycles(DPC_LATE_NS);
  const uint32_t settle = scCycles(SC_SETTLE_NS);
  results->trials = DPC_TRIALS;
  results->firstWrong = 0;
  results->refillMaxCycles = 0;
  results->refillEarliestCycles = TIMEOUT_CYCLES;
  results->raceMarginCycles = INT32_MAX;
  for (uint32_t index = 0; index < BENCH_DPC_CASES; index++) {
    results->reads[index] = results->wrong[index] = results->late[index] = 0;
    results->maxCycles[index] = results->sumCycles[index] = 0;
    for (uint32_t trial = 0; trial < DPC_TRIALS; trial++) {
      const uint32_t fetcher = trial % DPC_FETCHERS;
      const uint32_t counter =
          ((trial * DPC_COUNTER_STEP) + (fetcher * DPC_FETCHER_STEP)) &
          DPC_COUNTER_MASK;
      // The pointer: DFxLOW, then DFxHI.
      putBus(DPC_OTHER, true);
      sio_hw->gpio_hi_oe_clr = DATA_MASK;
      scDataPins(GPIO_FUNC_SIO);
      waitCycles(cycles(), settle);
      const uint32_t lowEnd = dpcPlayWrite(
          DPC_LOW_ADDR + fetcher, counter & DATA_MASK, cycle, data, hold);
      waitCycles(lowEnd, DPC_BETWEEN_WRITES * cycle);
      const uint32_t end =
          dpcPlayWrite(DPC_HI_ADDR + fetcher, counter >> 8, cycle, data, hold);
      // Core 1's refill, seen in SRAM (the entry's byte; core 1 writes it).
      const uint8_t first = display[counter];
      const volatile RomemulEntry* entry =
          (const volatile RomemulEntry*)rom + DPC_DATA_ADDR + fetcher;
      while (ROMEMUL_ENTRY_BYTE(*entry) != first &&
             cycles() - end < TIMEOUT_CYCLES) {
      }
      const uint32_t refill = cycles() - end;
      if (refill > results->refillMaxCycles) results->refillMaxCycles = refill;
      scDataPins(GPIO_FUNC_PIO1);
      waitCycles(cycles(), settle);
      // The reads, at the case's pace.
      for (uint32_t read = 0; read < DPC_BENCH_READS; read++) {
        const uint8_t want = display[(counter + read) & DPC_COUNTER_MASK];
        const uint32_t start = cycles();
        putBus(DPC_DATA_ADDR + fetcher, true);
        uint32_t took = TIMEOUT_CYCLES;
        if (index == 0) {
          // The byte on the pins, and core 1's refill of the entry with the
          // next byte, both timed within the read's cycle.
          uint32_t changed = TIMEOUT_CYCLES;
          uint32_t elapsed = 0;
          while ((elapsed = cycles() - start) < cycle) {
            if (took == TIMEOUT_CYCLES && dataPins() == want) took = elapsed;
            if (changed == TIMEOUT_CYCLES &&
                ROMEMUL_ENTRY_BYTE(*entry) != want) {
              changed = elapsed;
            }
          }
          if (changed < results->refillEarliestCycles) {
            results->refillEarliestCycles = changed;
          }
          if (took != TIMEOUT_CYCLES && changed != TIMEOUT_CYCLES &&
              (int32_t)(changed - took) < results->raceMarginCycles) {
            results->raceMarginCycles = (int32_t)(changed - took);
          }
        } else {
          took = waitByte(want, start);
        }
        results->reads[index]++;
        if (took >= TIMEOUT_CYCLES) {
          if (results->wrong[index]++ == 0 && results->firstWrong == 0) {
            results->firstWrong = (fetcher << DPC_WRONG_FETCHER_SHIFT) |
                                  (((counter + read) & DPC_COUNTER_MASK)
                                   << DPC_WRONG_COUNTER_SHIFT) |
                                  dataPins();
          }
        } else {
          results->sumCycles[index] += took;
          if (took > results->maxCycles[index]) {
            results->maxCycles[index] = took;
          }
          if (took > late) results->late[index]++;
        }
        waitCycles(start, cycle);
        for (uint32_t other = 1; other < dpcPace[index]; other++) {
          putBus(DPC_OTHER + other, true);
          waitCycles(start, (other + 1U) * cycle);
        }
      }
    }
  }
  dpcWritePhase(display, cycle, data, hold, settle);
  dpcSkewPhase(display, cycle, data, hold, settle);
  putBus(DPC_OTHER, true);
  results->coreReads = vcsromDpc.reads;
  results->coreWrites = vcsromDpc.writes;
  results->coreIgnored = vcsromDpc.ignored;
  results->coreRejects = vcsromDpc.rejects;
  results->coreRejectAddr = vcsromDpc.rejectAddr;
  results->coreRejectCycles = vcsromDpc.rejectCycles;
  results->runs++;
}
#endif

// Which of D0-D7 are driven (output enabled at the pad), as a byte.
static __force_inline uint8_t drivenPins(void) {
  uint8_t mask = 0;
  for (uint pin = 0; pin < DATA_PIN_COUNT; pin++) {
    if (io_bank0_hw->io[DATA_GPIO_BASE + pin].status &
        IO_BANK0_GPIO0_STATUS_OETOPAD_BITS) {
      mask |= (uint8_t)(1U << pin);
    }
  }
  return mask;
}

static void recordStuffWrong(uint8_t want) {
  if (vcsromBench.stuffWrong++ == 0) {
    vcsromBench.stuffFirstWant = want;
    // D0-D7 read in the low byte, which of them were driven above it.
    vcsromBench.stuffFirstGot =
        dataPins() | ((uint32_t)drivenPins() << DATA_PIN_COUNT);
  }
}

// Each trial: a fetch with CE high, a stuffed write cycle (CE low on $05B),
// the next fetch; then the same with a plain write ($01B), which must drive
// nothing. D0-D7 pulled up stand in for the 6507's highs: they rise slowly,
// so the timing is taken on the zero bits, the whole byte after SETTLE_NS.
static void __no_inline_not_in_flash_func(stuffPhase)(const RomemulEntry* rom) {
  const uint32_t clk = vcsromBench.clkSysHz;
  const uint32_t writeCycle =
      (uint32_t)((uint64_t)WRITE_CYCLE_NS * clk / NS_PER_S);
  const uint32_t settle = (uint32_t)((uint64_t)SETTLE_NS * clk / NS_PER_S);
  const uint32_t stale = (uint32_t)((uint64_t)STALE_NS * clk / NS_PER_S);
  for (uint32_t i = 0; i < STUFF_TRIALS; i++) {
    stuffBytes[i] = (uint8_t)((i * SCATTER) >> TOP_BYTE_SHIFT);  // mixed
  }
  for (uint pin = DATA_GPIO_BASE; pin < DATA_GPIO_BASE + DATA_PIN_COUNT;
       pin++) {
    gpio_pull_up(pin);
  }
  romemul_stuffStream(stuffBytes, STUFF_TRIALS);
  waitCycles(cycles(), settle / 2);  // ~1 us for the DMA to fill the FIFO
  vcsromBench.stuffFifoAtStart = romemul_stuffFifoLevel();
  romemul_stuffWatch(true);
  for (uint32_t i = 0; i < STUFF_TRIALS; i++) {
    const uint8_t want = stuffBytes[i];
    const uint32_t fetch = ((i * SCATTER) & ROM_OFFSET_MASK);
    putBus(fetch, true);
    (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[fetch]), cycles());

    // The stuffed write: the zero bits low, the one bits never driven.
    uint32_t start = cycles();
    // As on the console: CE falls first with the previous address still on
    // the lines (here one with A6 and A7 low), the write's address follows.
    putBus(fetch & STALE_ADDR_MASK, false);
    waitCycles(start, stale);
    putBus(STUFFED_WRITE_ADDR, false);
    const uint32_t mirrorAt = cycles() - start;
    if (mirrorAt > vcsromBench.stuffMirrorMaxCycles) {
      vcsromBench.stuffMirrorMaxCycles = mirrorAt;
      vcsromBench.stuffMirrorMaxTrial = i;
    }
    if (i == 0 || i == BENCH_TRACE_LATER) {
      const int trace = i == 0 ? 0 : 1;
      vcsromBench.stuffTraceWant[trace] = want;
      for (int sample = 0; sample < BENCH_TRACE_SAMPLES; sample++) {
        waitCycles(start, (uint32_t)(sample + 1) * TRACE_STEP_CYCLES);
        vcsromBench.stuffTrace[trace][sample] =
            ((cycles() - start) << TRACE_TIME_SHIFT) |
            ((uint32_t)drivenPins() << DATA_PIN_COUNT) | dataPins();
      }
    }
    uint32_t took = 0;
    while ((took = cycles() - start) < TIMEOUT_CYCLES &&
           (dataPins() & (uint8_t)~want) != 0) {
    }
    waitCycles(start, settle);
    vcsromBench.stuffChecked++;
    if (took >= TIMEOUT_CYCLES || dataPins() != want ||
        drivenPins() != (uint8_t)(~want & BYTE_MASK)) {
      recordStuffWrong(want);
    } else if (i != 0 && i != BENCH_TRACE_LATER) {
      // The traced writes are slowed by the trace: not timed.
      vcsromBench.stuffLowSumCycles += took;
      if (took > vcsromBench.stuffLowMaxCycles) {
        vcsromBench.stuffLowMaxCycles = took;
      }
    }

    // The next fetch ends the stuff: its byte, driven.
    const uint32_t next = (fetch + 1) & ROM_OFFSET_MASK;
    start = cycles();
    putBus(next, true);
    took = waitByte(ROMEMUL_ENTRY_BYTE(rom[next]), start);
    if (took >= TIMEOUT_CYCLES) {
      recordStuffWrong(ROMEMUL_ENTRY_BYTE(rom[next]));
    } else if (took > vcsromBench.stuffEndMaxCycles) {
      vcsromBench.stuffEndMaxCycles = took;
    }

    // A plain write: nothing driven.
    start = cycles();
    putBus(PLAIN_WRITE_ADDR, false);
    waitCycles(start, writeCycle);
    if (drivenPins() != 0) vcsromBench.stuffPlainDriven++;
  }
  vcsromBench.stuffDmaLeft = romemul_stuffLeft();

  // The address first: the write's address with CE still high, CE falling
  // STALE_NS later (the other order of the skew above). Every byte stuffed.
  vcsromBench.stuffAddrFirstChecked = vcsromBench.stuffAddrFirstWrong = 0;
  romemul_stuffStream(stuffBytes, STUFF_TRIALS);
  for (uint32_t i = 0; i < STUFF_TRIALS; i++) {
    const uint8_t want = stuffBytes[i];
    const uint32_t fetch = ((i * SCATTER) & ROM_OFFSET_MASK);
    putBus(fetch, true);
    (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[fetch]), cycles());
    uint32_t start = cycles();
    putBus(STUFFED_WRITE_ADDR, true);
    waitCycles(start, stale);
    start = cycles();
    putBus(STUFFED_WRITE_ADDR, false);
    waitCycles(start, settle);
    vcsromBench.stuffAddrFirstChecked++;
    if (dataPins() != want || drivenPins() != (uint8_t)(~want & BYTE_MASK)) {
      vcsromBench.stuffAddrFirstWrong++;
    }
    const uint32_t next = (fetch + 1) & ROM_OFFSET_MASK;
    putBus(next, true);
    (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[next]), cycles());
  }

  // A transient: CE falls on the mirror address, which settles on the plain
  // write's address after T; the stream is all zeros, so a stuff would drive
  // every line. None may be stuffed while T is short of the watcher's first
  // sample (~300 ns): the sweep shows where that margin ends.
  static const uint32_t transientNs[BENCH_TRANSIENTS] = {50,  100, 150, 200,
                                                         250, 300, 350, 400};
  for (int step = 0; step < BENCH_TRANSIENTS; step++) {
    const uint32_t hold =
        (uint32_t)((uint64_t)transientNs[step] * clk / NS_PER_S);
    vcsromBench.transientNs[step] = transientNs[step];
    vcsromBench.transientFalse[step] = 0;
    romemul_stuffStream(zeroStream, TRANSIENT_TRIALS);
    for (uint32_t i = 0; i < TRANSIENT_TRIALS; i++) {
      const uint32_t fetch = ((i * SCATTER) & ROM_OFFSET_MASK);
      putBus(fetch, true);
      (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[fetch]), cycles());
      const uint32_t start = cycles();
      putBus(STUFFED_WRITE_ADDR, false);
      waitCycles(start, hold);
      putBus(PLAIN_WRITE_ADDR, false);
      waitCycles(start, settle);
      if (drivenPins() != 0) vcsromBench.transientFalse[step]++;
      const uint32_t next = (fetch + 1) & ROM_OFFSET_MASK;
      putBus(next, true);
      (void)waitByte(ROMEMUL_ENTRY_BYTE(rom[next]), cycles());
    }
  }
  vcsromBench.transientTrials = TRANSIENT_TRIALS;

  for (uint pin = DATA_GPIO_BASE; pin < DATA_GPIO_BASE + DATA_PIN_COUNT;
       pin++) {
    gpio_disable_pulls(pin);
  }
}

#if defined(VCSROM_CHANNEL) && (VCSROM_CHANNEL != 0)
// The command channel (benchtest.h: BenchChannel).
volatile BenchChannel vcsromBenchChannel;

#define CHAN_PAGE VCSROM_CHANNEL_COMMAND_PAGE
#define CHAN_REPLY VCSROM_CHANNEL_REPLY_PAGE
#define CHAN_COMMANDS 256U  // a case: every payload size, 0-255, once
#define CHAN_SIZE_STEP 37U  // coprime with 256: command n's size, n * 37
#define CHAN_BYTE_STEP 31U  // the payloads' bytes: every value
#define CHAN_INDEX_STEP 7U
#define CHAN_CONSTANT_EVERY 4U  // every 4th payload one value repeated
#define CHAN_CYCLE_NS 838U      // the 6507's bus cycle (NTSC, the shorter)
#define CHAN_FETCHES 3U         // `lda $FDxx`'s fetches between two reads
#define CHAN_READ_NS 400U       // a reply byte read: its address held so long
#define CHAN_ANSWER_US 2000U    // no answer within this: none came
#define CHAN_QUIET_US 200U      // a frame that must not be answered: polled
#define CHAN_GAP_US 60000U      // longer than the channel's gap (50 ms)
#define CHAN_GAP_SENT 3U        // payload bytes sent before the gap
#define CHAN_TRANSIENT_TRIALS 64U
#define CHAN_CODE_FIRST 0x400U  // the bench's "code": outside both pages
#define CHAN_CODE_SPAN 0x400U
#define CHAN_LOG_BYTES 32U
#define CHAN_UNKNOWN_COMMAND 0x55U
#define CHAN_NONE 0xFFFFFFFFU
#define CHAN_NO_ANSWER 0xFFU  // firstWrongOffset: no answer came
#define US_PER_S 1000000ULL

typedef struct {
  uint32_t cycle;   // a bus cycle
  uint32_t stay;    // the page's address held, from the cycle's start
  uint32_t skew;    // of it, another byte of the page first (0: none)
  uint32_t read;    // a reply byte read: its address held
  uint32_t answer;  // the wait for an answer
  uint32_t quiet;   // the wait for an answer that must not come
} ChanTiming;

typedef struct {
  uint32_t offset;  // the reply's first wrong byte, or CHAN_NO_ANSWER
  uint8_t got;
  uint8_t want;
  uint32_t took;  // the checksum's read -> the token on the pins
} ChanResult;

static uint32_t chanCode;  // the bench's next "code" address

static uint32_t nsCycles(uint32_t nanos) {
  return (uint32_t)((uint64_t)nanos * vcsromBench.clkSysHz / NS_PER_S);
}

static uint32_t usCycles(uint32_t micros) {
  return (uint32_t)((uint64_t)micros * vcsromBench.clkSysHz / US_PER_S);
}

static __force_inline uint32_t chanNextCode(void) {
  chanCode = (chanCode + 1U) % CHAN_CODE_SPAN;
  return CHAN_CODE_FIRST + chanCode;
}

// One read of the command page sending `byte` (after another byte of the
// page for timing->skew, when given), then the next read's three fetches, a bus
// cycle each; the first takes the rest of the read's cycle. The channel is
// polled during the first fetch, as the main loop would (a poll that takes
// longer makes that fetch longer). Returns when the read began.
static uint32_t __no_inline_not_in_flash_func(chanByte)(
    uint8_t byte, const ChanTiming* timing) {
  const uint32_t start = cycles();
  if (timing->skew != 0) {
    putAddr(CHAN_PAGE | (uint8_t)~byte);
    waitCycles(start, timing->skew);
  }
  putAddr(CHAN_PAGE | byte);
  waitCycles(start, timing->stay);
  putAddr(chanNextCode());
  channel_poll();
  for (uint32_t fetch = 1; fetch <= CHAN_FETCHES; fetch++) {
    if (fetch > 1) putAddr(chanNextCode());
    waitCycles(start, (fetch + 1U) * timing->cycle);
  }
  return start;
}

// A reply byte through the bus: an address elsewhere first (the engine
// looks an address up when it changes), then the reply page's.
static uint8_t __no_inline_not_in_flash_func(chanRead)(
    uint32_t offset, const ChanTiming* timing) {
  uint32_t start = cycles();
  putAddr(chanNextCode());
  waitCycles(start, timing->read);
  start = cycles();
  putAddr(CHAN_REPLY + offset);
  waitCycles(start, timing->read);
  return dataPins();
}

// A frame (the checksum off by `sumDelta`); returns when its checksum's read
// began.
static uint32_t chanFrame(uint8_t token, uint8_t command,
                          const uint8_t* payload, uint32_t size,
                          uint8_t sumDelta, const ChanTiming* timing) {
  uint8_t sum = (uint8_t)(token + command + size);
  (void)chanByte(CHANCORE_HEADER_FIRST, timing);
  (void)chanByte(CHANCORE_HEADER_SECOND, timing);
  (void)chanByte(token, timing);
  (void)chanByte(command, timing);
  (void)chanByte((uint8_t)size, timing);
  for (uint32_t i = 0; i < size; i++) {
    (void)chanByte(payload[i], timing);
    sum = (uint8_t)(sum + payload[i]);
  }
  return chanByte((uint8_t)(sum + sumDelta), timing);
}

// Poll the channel and re-read the token until it is `token`, for `limit`
// cycles: the cycles since `start`, or CHAN_NONE.
static uint32_t chanAwait(uint8_t token, uint32_t start, uint32_t limit,
                          const ChanTiming* timing) {
  while (cycles() - start < limit) {
    channel_poll();
    if (chanRead(CHANCORE_REPLY_TOKEN, timing) == token) {
      return cycles() - start;
    }
  }
  return CHAN_NONE;
}

static bool chanCheck(uint32_t offset, uint8_t want, const ChanTiming* timing,
                      ChanResult* result) {
  const uint8_t got = chanRead(offset, timing);
  if (got == want) return true;
  result->offset = offset;
  result->got = got;
  result->want = want;
  return false;
}

// A command as the host sends it: the seed read off the page as its token,
// the frame, the token awaited, then the seed moved, the size and every
// byte of the reply read back against `want`.
static bool chanCommand(uint8_t command, const uint8_t* payload, uint32_t size,
                        const uint8_t* want, uint32_t wantSize,
                        const ChanTiming* timing, ChanResult* result) {
  const uint8_t token = chanRead(CHANCORE_REPLY_SEED, timing);
  const uint32_t last = chanFrame(token, command, payload, size, 0, timing);
  result->took = chanAwait(token, last, timing->answer, timing);
  if (result->took == CHAN_NONE) {
    result->offset = CHAN_NO_ANSWER;
    result->got = result->want = 0;
    return false;
  }
  if (!chanCheck(CHANCORE_REPLY_SEED, (uint8_t)(token + 1U), timing, result) ||
      !chanCheck(CHANCORE_REPLY_SIZE, (uint8_t)wantSize, timing, result)) {
    return false;
  }
  for (uint32_t i = 0; i < wantSize; i++) {
    if (!chanCheck(CHANCORE_REPLY_DATA + i, want[i], timing, result)) {
      return false;
    }
  }
  return true;
}

// Command n's payload: its size n * 37 mod 256 (every size once in 256
// commands), every 4th one value repeated, the others stepping through
// every value.
static uint32_t chanPayload(uint32_t n, uint8_t* payload) {
  const uint32_t size = (n * CHAN_SIZE_STEP) % (CHANCORE_PAYLOAD_MAX + 1U);
  for (uint32_t i = 0; i < size; i++) {
    payload[i] = (n % CHAN_CONSTANT_EVERY) == 0
                     ? (uint8_t)n
                     : (uint8_t)((n * CHAN_BYTE_STEP) + (i * CHAN_INDEX_STEP));
  }
  return size;
}

static void chanWrong(uint32_t caseIndex, uint32_t command,
                      const ChanResult* result) {
  volatile BenchChannel* bench = &vcsromBenchChannel;
  if (bench->firstWrongCase != CHAN_NONE) return;
  bench->firstWrongCase = caseIndex;
  bench->firstWrongCommand = command;
  bench->firstWrongOffset = result->offset;
  bench->firstWrongGot = result->got;
  bench->firstWrongWant = result->want;
}

// CHAN_COMMANDS echoes: those not answered right. After one, the parser is
// resynchronised (on the console the gap does it before a retry).
static uint32_t chanEchoes(const ChanTiming* timing, uint32_t caseIndex,
                           bool timed) {
  static uint8_t payload[CHANCORE_PAYLOAD_MAX];
  volatile BenchChannel* bench = &vcsromBenchChannel;
  uint32_t wrong = 0;
  for (uint32_t command = 0; command < CHAN_COMMANDS; command++) {
    const uint32_t size = chanPayload(command, payload);
    const uint32_t want = size < CHANCORE_REPLY_MAX ? size : CHANCORE_REPLY_MAX;
    ChanResult result;
    if (!chanCommand(CHANNEL_ECHO, payload, size, payload, want, timing,
                     &result)) {
      wrong++;
      chanWrong(caseIndex, command, &result);
      channel_reset();
    } else if (timed) {
      bench->answerCount++;
      bench->answerSumCycles += result.took;
      if (result.took > bench->answerMaxCycles) {
        bench->answerMaxCycles = result.took;
      }
    }
  }
  return wrong;
}

// The page untouched for timing->quiet while the channel is polled: no answer.
static bool chanQuiet(uint8_t seed, const ChanTiming* timing) {
  const uint32_t start = cycles();
  while (cycles() - start < timing->quiet) channel_poll();
  return chanRead(CHANCORE_REPLY_SEED, timing) == seed &&
         chanRead(CHANCORE_REPLY_TOKEN, timing) != seed;
}

// The protocol's other paths: HELLO, a one-way LOG, a bad checksum, a gap,
// an unknown command. Returns the BENCH_CHAN_CHECK_* that passed.
static uint32_t chanChecks(const ChanTiming* timing) {
  static uint8_t bytes[CHAN_LOG_BYTES];
  uint32_t passed = 0;
  ChanResult result;
  const uint32_t idLength = (uint32_t)strlen(RELEASE_BUILD_ID);
  if (chanCommand(CHANNEL_HELLO, NULL, 0, (const uint8_t*)RELEASE_BUILD_ID,
                  idLength < CHANCORE_REPLY_MAX ? idLength : CHANCORE_REPLY_MAX,
                  timing, &result)) {
    passed |= BENCH_CHAN_CHECK_HELLO;
  }

  for (uint32_t i = 0; i < CHAN_LOG_BYTES; i++) {
    bytes[i] = (uint8_t)((i * CHAN_BYTE_STEP) + 1U);
  }
  uint8_t seed = chanRead(CHANCORE_REPLY_SEED, timing);
  const uint32_t logged = vcsromChannelLogCount;
  (void)chanFrame(seed, CHANNEL_LOG, bytes, CHAN_LOG_BYTES, 0, timing);
  bool logRight = chanQuiet(seed, timing) &&
                  vcsromChannelLogCount == logged + CHAN_LOG_BYTES;
  for (uint32_t i = 0; logRight && i < CHAN_LOG_BYTES; i++) {
    logRight = vcsromChannelLog[(logged + i) % CHANNEL_LOG_SIZE] == bytes[i];
  }
  if (logRight) passed |= BENCH_CHAN_CHECK_LOG;

  seed = chanRead(CHANCORE_REPLY_SEED, timing);
  const uint32_t sums = vcsromChannel.stats.checksum;
  (void)chanFrame(seed, CHANNEL_ECHO, bytes, CHAN_LOG_BYTES, 1, timing);
  if (chanQuiet(seed, timing) && vcsromChannel.stats.checksum == sums + 1U &&
      chanCommand(CHANNEL_ECHO, bytes, CHAN_LOG_BYTES, bytes, CHAN_LOG_BYTES,
                  timing, &result)) {
    passed |= BENCH_CHAN_CHECK_SUM;
  }

  // Half a frame, polled (its bytes taken now), a gap, then a whole one.
  seed = chanRead(CHANCORE_REPLY_SEED, timing);
  const uint32_t gaps = vcsromChannel.stats.gaps;
  (void)chanByte(CHANCORE_HEADER_FIRST, timing);
  (void)chanByte(CHANCORE_HEADER_SECOND, timing);
  (void)chanByte(seed, timing);
  (void)chanByte(CHANNEL_ECHO, timing);
  (void)chanByte(CHAN_LOG_BYTES, timing);
  for (uint32_t i = 0; i < CHAN_GAP_SENT; i++) (void)chanByte(bytes[i], timing);
  const bool halfQuiet = chanQuiet(seed, timing);
  const uint32_t start = cycles();
  waitCycles(start, usCycles(CHAN_GAP_US));
  if (halfQuiet &&
      chanCommand(CHANNEL_ECHO, bytes, CHAN_LOG_BYTES, bytes, CHAN_LOG_BYTES,
                  timing, &result) &&
      vcsromChannel.stats.gaps == gaps + 1U) {
    passed |= BENCH_CHAN_CHECK_GAP;
  }

  const uint32_t unknown = vcsromChannel.stats.unknown;
  if (chanCommand(CHAN_UNKNOWN_COMMAND, bytes, 1, NULL, 0, timing, &result) &&
      vcsromChannel.stats.unknown == unknown + 1U) {
    passed |= BENCH_CHAN_CHECK_UNKNOWN;
  }
  return passed;
}

// Passes through the page between two addresses outside it, held `hold`:
// how many were captured.
static uint32_t __no_inline_not_in_flash_func(chanTransients)(
    uint32_t hold, const ChanTiming* timing) {
  channel_reset();
  const uint32_t before = vcsromChannel.stats.bytes;
  for (uint32_t i = 0; i < CHAN_TRANSIENT_TRIALS; i++) {
    uint32_t start = cycles();
    putAddr(chanNextCode());
    waitCycles(start, timing->cycle);
    start = cycles();
    putAddr(CHAN_PAGE | (uint8_t)(i * CHAN_BYTE_STEP));
    waitCycles(start, hold);
    putAddr(chanNextCode());
    waitCycles(start, hold + timing->cycle);
  }
  channel_poll();
  const uint32_t taken = vcsromChannel.stats.bytes - before;
  channel_reset();
  return taken;
}

static void chanPhase(void) {
  static const uint32_t stayNs[BENCH_CHAN_STAYS] = {838, 600, 500, 400, 300};
  static const uint32_t skewNs[BENCH_CHAN_SKEWS] = {100, 200, 300, 400};
  static const uint32_t transientNs[BENCH_CHAN_TRANSIENTS] = {
      50, 100, 150, 200, 250, 300, 350, 400};
  volatile BenchChannel* bench = &vcsromBenchChannel;
  ChanTiming timing = {
      .cycle = nsCycles(CHAN_CYCLE_NS),
      .stay = 0,
      .skew = 0,
      .read = nsCycles(CHAN_READ_NS),
      .answer = usCycles(CHAN_ANSWER_US),
      .quiet = usCycles(CHAN_QUIET_US),
  };
  // The walk and the selects read the command page: not commands.
  channel_reset();
  bench->commands = CHAN_COMMANDS;
  bench->firstWrongCase = CHAN_NONE;
  bench->answerMaxCycles = bench->answerSumCycles = bench->answerCount = 0;
  for (uint32_t i = 0; i < BENCH_CHAN_STAYS; i++) {
    timing.stay = nsCycles(stayNs[i]);
    bench->stayNs[i] = stayNs[i];
    bench->stayWrong[i] = chanEchoes(&timing, i, i == 0);
  }
  timing.stay = timing.cycle;
  for (uint32_t i = 0; i < BENCH_CHAN_SKEWS; i++) {
    timing.skew = nsCycles(skewNs[i]);
    bench->skewNs[i] = skewNs[i];
    bench->skewWrong[i] = chanEchoes(&timing, BENCH_CHAN_STAYS + i, false);
  }
  timing.skew = 0;
  bench->transientTrials = CHAN_TRANSIENT_TRIALS;
  for (uint32_t i = 0; i < BENCH_CHAN_TRANSIENTS; i++) {
    bench->transientNs[i] = transientNs[i];
    bench->transientTaken[i] =
        chanTransients(nsCycles(transientNs[i]), &timing);
  }
  bench->checksPassed = chanChecks(&timing);
  bench->core = vcsromChannel.stats;
  channel_reset();
  bench->runs++;
}

#if defined(VCSROM_INPUT) && (VCSROM_INPUT != 0)
// The input windows (benchtest.h: BenchInput).
volatile BenchInput vcsromBenchInput;

#define INPUT_FRAMES 256U     // a run: every SWCHA and SWCHB value
#define INPUT_FIRE_SHIFT 6U   // the fire pair: bits 7-6
#define INPUT_FIRE_PAIRS 3U   // its values 0-3, frame by frame
#define INPUT_SWCHB_STEP 37U  // coprime with 256: every SWCHB value
#define INPUT_PAGE_SHIFT 8U
#define INPUT_FIRE_AT 8U  // the packed set's bytes
#define INPUT_SWCHB_AT 16U
#define INPUT_FRAME_AT 24U

// One read of input window `page` sending `value`, then the next read's
// three fetches, as chanByte; the channel polled during the first fetch.
static void __no_inline_not_in_flash_func(inputRead)(uint32_t page,
                                                     uint8_t value,
                                                     const ChanTiming* timing) {
  const uint32_t start = cycles();
  putAddr((page << INPUT_PAGE_SHIFT) | value);
  waitCycles(start, timing->stay);
  putAddr(chanNextCode());
  channel_poll();
  for (uint32_t fetch = 1; fetch <= CHAN_FETCHES; fetch++) {
    if (fetch > 1) putAddr(chanNextCode());
    waitCycles(start, (fetch + 1U) * timing->cycle);
  }
}

static uint32_t inputPacked(uint8_t swcha, uint8_t fire, uint8_t swchb,
                            uint8_t frame) {
  return swcha | ((uint32_t)fire << INPUT_FIRE_AT) |
         ((uint32_t)swchb << INPUT_SWCHB_AT) |
         ((uint32_t)frame << INPUT_FRAME_AT);
}

static void inputPhase(void) {
  volatile BenchInput* bench = &vcsromBenchInput;
  const ChanTiming timing = {
      .cycle = nsCycles(CHAN_CYCLE_NS),
      .stay = nsCycles(CHAN_CYCLE_NS),
      .skew = 0,
      .read = 0,
      .answer = 0,
      .quiet = 0,
  };
  channel_reset();
  const uint32_t sets = vcsromInput.sets;
  const uint32_t partial = vcsromInput.partial;
  const uint32_t missed = vcsromInput.missedFrames;
  uint32_t reads[BENCH_INPUT_WINDOWS];
  for (uint32_t i = 0; i < BENCH_INPUT_WINDOWS; i++) {
    reads[i] = vcsromInput.reads[i];
  }
  bench->frames = INPUT_FRAMES;
  bench->wrong = 0;
  bench->firstWrongFrame = CHAN_NONE;
  for (uint32_t frame = 0; frame < INPUT_FRAMES; frame++) {
    const uint8_t swcha = (uint8_t)frame;
    const uint8_t fire =
        (uint8_t)((frame & INPUT_FIRE_PAIRS) << INPUT_FIRE_SHIFT);
    const uint8_t swchb = (uint8_t)(frame * INPUT_SWCHB_STEP);
    const uint32_t setsBefore = vcsromInput.sets;
    inputRead(WINDOW_SWCHA_PAGE, swcha, &timing);
    inputRead(WINDOW_FIRE_PAGE, fire, &timing);
    inputRead(WINDOW_SWCHB_PAGE, swchb, &timing);
    inputRead(WINDOW_FRAME_PAGE, (uint8_t)frame, &timing);
    channel_poll();
    InputSet got = {0};
    const bool any = input_get(&got);
    const uint32_t want = inputPacked(swcha, fire, swchb, (uint8_t)frame);
    const uint32_t seen =
        inputPacked(got.swcha, got.fire, got.swchb, got.frame);
    if (!any || seen != want || vcsromInput.sets != setsBefore + 1U) {
      if (bench->wrong++ == 0) {
        bench->firstWrongFrame = frame;
        bench->firstWrongGot = seen;
        bench->firstWrongWant = want;
      }
    }
  }
  bench->sets = vcsromInput.sets - sets;
  bench->partial = vcsromInput.partial - partial;
  bench->missedFrames = vcsromInput.missedFrames - missed;
  for (uint32_t i = 0; i < BENCH_INPUT_WINDOWS; i++) {
    bench->reads[i] = vcsromInput.reads[i] - reads[i];
  }
  channel_reset();
  bench->runs++;
}
#endif
#endif

// The DMA load (request 2): a channel copying one SRAM word into a 4 KB
// ring, one every LOAD_PACE cycles, for as long as the walk and the selects
// run: hundreds of times the stuff stream's traffic (a byte per stuffed
// write, every few microseconds), against the lookup channel.
#define REQUEST_WITH_DMA_LOAD 2U
#define LOAD_RING_BITS 12  // the ring: 4 KB
static uint32_t loadBuffer[(1U << LOAD_RING_BITS) / sizeof(uint32_t)]
    __attribute__((aligned(1U << LOAD_RING_BITS)));
#define LOAD_PATTERN 0xA5A5A5A5U
static uint32_t loadSource = LOAD_PATTERN;
static int loadChannel = -1;
static int loadTimer = -1;
#define LOAD_PACE 4  // cycles per transfer: 60 M words a second at 240 MHz

static void dmaLoadStart(void) {
  loadChannel = dma_claim_unused_channel(false);
  if (loadChannel < 0) return;
  dma_channel_config cfg = dma_channel_get_default_config(loadChannel);
  channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);
  channel_config_set_read_increment(&cfg, false);
  channel_config_set_write_increment(&cfg, true);
  channel_config_set_ring(&cfg, true, LOAD_RING_BITS);
  // Paced by a DMA timer, one transfer every LOAD_PACE cycles: unpaced, the
  // DMA's priority on the bus fabric (romemul_start) starves the CPU, and
  // the bench, and the debugger, stall behind it.
  loadTimer = dma_claim_unused_timer(false);
  if (loadTimer < 0) {
    dma_channel_unclaim(loadChannel);
    loadChannel = -1;
    return;
  }
  dma_timer_set_fraction((uint)loadTimer, 1, LOAD_PACE);
  channel_config_set_dreq(&cfg, dma_get_timer_dreq((uint)loadTimer));
  // Endless: it copies until it is aborted, whatever the bench's length.
  dma_channel_configure(loadChannel, &cfg, loadBuffer, &loadSource,
                        dma_encode_endless_transfer_count(), true);
  vcsromBench.dmaLoadRawStart = dma_hw->ch[loadChannel].write_addr;
}

static void dmaLoadStop(void) {
  if (loadChannel < 0) return;
  vcsromBench.dmaLoadRawStop = dma_hw->ch[loadChannel].write_addr;
  const uint32_t ctrl = dma_hw->ch[loadChannel].ctrl_trig;
  vcsromBench.dmaLoadCtrlStop = ctrl;
  // Busy at the stop and no bus error: it ran through the walk and the
  // selects.
  vcsromBench.dmaLoadWords = ((ctrl & DMA_CH0_CTRL_TRIG_BUSY_BITS) != 0 &&
                              (ctrl & DMA_CH0_CTRL_TRIG_AHB_ERROR_BITS) == 0)
                                 ? 1U
                                 : 0U;
  dma_channel_abort(loadChannel);
  dma_channel_unclaim(loadChannel);
  dma_timer_unclaim((uint)loadTimer);
  loadChannel = -1;
  loadTimer = -1;
}

static void __no_inline_not_in_flash_func(run)(const RomemulEntry* rom,
                                               bool dmaLoad) {
  vcsromBench.checked = vcsromBench.mismatches = 0;
  vcsromBench.walkMaxCycles = vcsromBench.walkSumCycles = 0;
  vcsromBench.walkTimed = vcsromBench.selectTimed = 0;
  vcsromBench.selectMaxCycles = vcsromBench.selectSumCycles = 0;
  vcsromBench.releaseMaxCycles = vcsromBench.releaseFailures = 0;
  vcsromBench.bankSyncFails = 0;
  vcsromBench.stuffChecked = vcsromBench.stuffWrong = 0;
  vcsromBench.stuffLowMaxCycles = vcsromBench.stuffLowSumCycles = 0;
  vcsromBench.stuffEndMaxCycles = vcsromBench.stuffPlainDriven = 0;
  vcsromBench.stuffMirrorMaxCycles = vcsromBench.stuffMirrorMaxTrial = 0;
  // The walk and the selects drive addresses that are not stuffed writes.
  if (stuffing) romemul_stuffWatch(false);
  vcsromBench.clkSysHz = clock_get_hz(clk_sys);
  vcsromBench.idleDriven = dataDriven() ? 1 : 0;

  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;

  // Take A0-A11 and CE as outputs, CE low.
  putPins(ADDR_MASK | CE_MASK, 0);
  gpio_set_dir_out_masked(ADDR_MASK | CE_MASK);

  vcsromBench.dmaLoadWords = 0;
  if (dmaLoad) dmaLoadStart();

  // Walk: CE stays high and only the address changes, as when the 6507 runs
  // from the cartridge. Every address, then every address against its
  // complement, so each step flips all of A0-A11. With banks: in bank 0,
  // and the hotspots skipped (they would switch it).
  putPins(CE_MASK, CE_MASK);
  if (bankCount > 1) {
#if BANK_NEXT
    feSync(rom);
#endif
    if (!BANK_NEXT) syncToBank0(rom);
  }
#if SLICES_E0
  // Every quarter on frame 0: the ROM as given.
  if (slicesOn) slicesSync(rom);
#endif
  for (uint32_t i = 0; i < 2 * ROMEMUL_ROM_SIZE; i++) {
    // 0, 1, ... 4095; then 0, ~0, 1, ~1, ... 2047, ~2047.
    uint32_t pair = i - ROMEMUL_ROM_SIZE;
    uint32_t addr =
        i < ROMEMUL_ROM_SIZE
            ? i
            : ((pair & 1) ? ~(pair >> 1) : (pair >> 1)) & ROM_OFFSET_MASK;
    if (isHotspot(addr)) continue;
    // A byte the pins already show takes no time: only changes are timed.
    const bool changes = dataPins() != ROMEMUL_ENTRY_BYTE(rom[addr]);
    uint32_t start = cycles();
    putPins(ADDR_MASK, addr << ADDR_GPIO_BASE);
    uint32_t took = waitByte(ROMEMUL_ENTRY_BYTE(rom[addr]), start);
    record(addr, took, ROMEMUL_ENTRY_BYTE(rom[addr]));
    if (took < TIMEOUT_CYCLES && changes) {
      vcsromBench.walkTimed++;
      vcsromBench.walkSumCycles += took;
      if (took > vcsromBench.walkMaxCycles) {
        vcsromBench.walkMaxCycles = took;
        vcsromBench.walkMaxAddr = addr;
        vcsromBench.walkMaxStep = i;
      }
    }
  }

  // Select: CE low, a new address, CE high; and the release when CE falls.
  for (uint32_t addr = 0; addr < ROMEMUL_ROM_SIZE; addr++) {
    uint32_t start = cycles();
    putPins(CE_MASK, 0);
    uint32_t released = waitReleased(start);
    if (released >= TIMEOUT_CYCLES) {
      vcsromBench.releaseFailures++;
    } else if (released > vcsromBench.releaseMaxCycles) {
      vcsromBench.releaseMaxCycles = released;
    }
    uint32_t sel = (addr * SCATTER) & ROM_OFFSET_MASK;
    if (isHotspot(sel)) continue;
    putPins(ADDR_MASK, sel << ADDR_GPIO_BASE);
    // Released, the pins keep their last level: only changes are timed.
    const bool changes = dataPins() != ROMEMUL_ENTRY_BYTE(rom[sel]);
    start = cycles();
    putPins(CE_MASK, CE_MASK);
    uint32_t took = waitByte(ROMEMUL_ENTRY_BYTE(rom[sel]), start);
    record(sel, took, ROMEMUL_ENTRY_BYTE(rom[sel]));
    if (took < TIMEOUT_CYCLES && changes) {
      vcsromBench.selectTimed++;
      vcsromBench.selectSumCycles += took;
      if (took > vcsromBench.selectMaxCycles) {
        vcsromBench.selectMaxCycles = took;
      }
    }
  }

  if (dmaLoad) dmaLoadStop();

  // Bank switching, with CE high as when the 6507 runs from the cartridge.
  vcsromBench.bankGaps = 0;
  if (bankCount > 1) {
    putPins(CE_MASK, CE_MASK);
#if BANK_NEXT
    fePhase(rom);
#endif
    if (!BANK_NEXT) bankSweep(rom);
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
    if (!BANK_NEXT) maskPhase(rom);
#endif
  }
#if defined(VCSROM_SCHEME_DPC) && (VCSROM_SCHEME_DPC != 0)
  // The data fetchers (their entries are the same in every bank), under the
  // DMA load too when asked (the race between the lookup and core 1).
  putPins(CE_MASK, CE_MASK);
  if (dmaLoad) dmaLoadStart();
  dpcPhase(rom);
  if (dmaLoad) dmaLoadStop();
#endif
#if defined(VCSROM_SCHEME_SUPERCHIP) && (VCSROM_SCHEME_SUPERCHIP != 0)
  // The RAM, banks or not (CV has one).
  putPins(CE_MASK, CE_MASK);
  scPhase(rom);
#endif
#if SLICES_E0
  if (slicesOn) {
    putPins(CE_MASK, CE_MASK);
    slicePhase(rom);
  }
#endif
#if defined(VCSROM_SCHEME_VALUE) && (VCSROM_SCHEME_VALUE != 0)
  if (slicesOn) {
    putPins(CE_MASK, CE_MASK);
    tigerPhase(rom);
  }
#endif

#if defined(VCSROM_CHANNEL) && (VCSROM_CHANNEL != 0)
  // The command channel, under the DMA load too when asked.
  if (channelOn) {
    putPins(CE_MASK, CE_MASK);
    if (dmaLoad) dmaLoadStart();
    chanPhase();
#if defined(VCSROM_INPUT) && (VCSROM_INPUT != 0)
    inputPhase();
#endif
    if (dmaLoad) dmaLoadStop();
  }
#endif

  // Bus stuffing; the watcher stays on afterwards, as in the console.
  if (stuffing) stuffPhase(rom);

  // Back to what the console expects: CE low, then every pin an input, CE
  // with its pull-down.
  putPins(CE_MASK, 0);
  gpio_set_dir_in_masked(ADDR_MASK | CE_MASK);
  gpio_pull_down(CE_GPIO);
  vcsromBench.runs++;
}

#if defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)
// The paced trigger (benchtest.h).
volatile uint32_t vcsromBenchTrigger = 0;
volatile BenchTrigger vcsromBenchTriggerState;

#define TRIGGER_PULSE_NS 838U         // the hotspot's stay: a bus cycle (NTSC)
#define TRIGGER_COUNTS_MAX 65536U     // a PWM slice counts 16 bits
#define TRIGGER_DIVIDER_MAX 255U      // its divider's integer part
#define TRIGGER_PERIOD_MIN_PULSES 2U  // the shortest period, in pulses
// The pulsed line is A2 or above: below it an address can stay inside the
// hotspot's group (two addresses in F8, F6 and JANE, four in F4).
#define TRIGGER_LOWEST_BIT 2U
#define TRIGGER_US_PER_S 1000000ULL

static uint triggerPin;  // the line pulsed
static bool triggerOn;

// Stop: the line back to SIO, at its rest level, before the slice stops (a
// slice stopped inside its pulse would hold the hotspot), then the pins as
// a test run leaves them: CE low, every pin an input, CE with its pull-down.
static void triggerStop(void) {
  if (!triggerOn) return;
  volatile BenchTrigger* state = &vcsromBenchTriggerState;
  gpio_set_function(triggerPin, GPIO_FUNC_SIO);
  pwm_set_enabled(pwm_gpio_to_slice_num(triggerPin), false);
  state->stoppedAtUs = time_us_32();
  state->switchesAtStop = vcsromBanks.switches;
  state->callsAtStop = vcsromPageWork.calls;
  putPins(CE_MASK, 0);
  gpio_set_dir_in_masked(ADDR_MASK | CE_MASK);
  gpio_pull_down(CE_GPIO);
  state->periodUs = 0;
  triggerOn = false;
}

// Start with a period of `periodUs`: false when the build has no banks
// switched by reads with CE high, or bank 0's hotspot has no bit to pulse
// that leaves every hotspot.
static bool triggerStart(uint32_t periodUs) {
  volatile BenchTrigger* state = &vcsromBenchTriggerState;
  const uint32_t hotspot = BANK_HOTSPOT_OF(0U);
  // The hotspot's lowest set bit from TRIGGER_LOWEST_BIT up: cleared, it
  // gives the rest address.
  const uint32_t pulsable = hotspot & ~((1U << TRIGGER_LOWEST_BIT) - 1U);
  if (bankCount < 2 || BANK_LOW || BANK_COUNTER || BANK_NEXT || pulsable == 0) {
    return false;
  }
  const uint32_t bit = (uint32_t)__builtin_ctz(pulsable);
  const uint32_t rest = hotspot & ~(1U << bit);
  if (isBankHotspot(rest)) return false;

  // The slice's divider: the smallest that fits the period in 16 bits; the
  // pulse at least TRIGGER_PULSE_NS, in whole counts.
  const uint32_t clk = clock_get_hz(clk_sys);
  const uint64_t periodCycles = (uint64_t)periodUs * clk / TRIGGER_US_PER_S;
  uint32_t divider =
      (uint32_t)((periodCycles + TRIGGER_COUNTS_MAX - 1U) / TRIGGER_COUNTS_MAX);
  if (divider < 1U) divider = 1U;
  if (divider > TRIGGER_DIVIDER_MAX) divider = TRIGGER_DIVIDER_MAX;
  const uint32_t pulseCycles =
      (uint32_t)((uint64_t)TRIGGER_PULSE_NS * clk / NS_PER_S);
  uint32_t level = (pulseCycles + divider - 1U) / divider;
  if (level < 1U) level = 1U;
  uint64_t counts = periodCycles / divider;
  if (counts > TRIGGER_COUNTS_MAX) counts = TRIGGER_COUNTS_MAX;
  if (counts < TRIGGER_PERIOD_MIN_PULSES * level) {
    counts = TRIGGER_PERIOD_MIN_PULSES * level;
  }

  const uint pin = ADDR_GPIO_BASE + bit;
  const uint slice = pwm_gpio_to_slice_num(pin);
  pwm_config config = pwm_get_default_config();
  pwm_config_set_clkdiv_int(&config, divider);
  pwm_config_set_wrap(&config, (uint16_t)(counts - 1U));
  pwm_init(slice, &config, false);
  pwm_set_chan_level(slice, pwm_gpio_to_channel(pin), (uint16_t)level);
  // A stopped slice still compares its counter with the level: the counter
  // starts at the level, so the line is low until a whole period has gone.
  pwm_set_counter(slice, (uint16_t)level);
  // The lines as a test run takes them: CE low, every line an output at the
  // rest address, then CE high; then the pulsed line to its slice.
  putPins(ADDR_MASK | CE_MASK, rest << ADDR_GPIO_BASE);
  gpio_set_dir_out_masked(ADDR_MASK | CE_MASK);
  putPins(CE_MASK, CE_MASK);
  gpio_set_function(pin, GPIO_FUNC_PWM);

  state->periodCycles = (uint32_t)counts * divider;
  state->pulseCycles = level * divider;
  state->clkSysHz = clk;
  state->hotspot = hotspot;
  state->rest = rest;
  state->switchesAtStart = state->switchesAtStop = vcsromBanks.switches;
  state->callsAtStart = state->callsAtStop = vcsromPageWork.calls;
  state->startedAtUs = state->stoppedAtUs = time_us_32();
  state->periodUs = periodUs;
  triggerPin = pin;
  triggerOn = true;
  pwm_set_enabled(slice, true);
  return true;
}

// Start, stop or change the trigger as vcsromBenchTrigger says.
static void triggerPoll(void) {
  const uint32_t wanted = vcsromBenchTrigger;
  if (wanted == vcsromBenchTriggerState.periodUs) return;
  triggerStop();
  if (wanted != 0 && !triggerStart(wanted)) {
    vcsromBenchTriggerState.refused++;
    vcsromBenchTrigger = 0;
  }
}
#endif

#if defined(VCSROM_HANDOVER) && (VCSROM_HANDOVER != 0)
// The hand-over's pulses (benchtest.h).
volatile uint32_t vcsromBenchHandover = 0;
volatile uint32_t vcsromBenchHandoverWatch = 0;
volatile BenchHandover vcsromBenchHandoverState;

// A period a slice counts at divider 1, where a count is a clk_sys cycle
// (65,536 of them are 273 us at 240 MHz).
#define HANDOVER_PULSE_PERIOD_US 250U
#define HANDOVER_PULSE_COUNTS_MAX 65536U
#define HANDOVER_PULSE_US_PER_S 1000000ULL
// A watch of the counted run lasts two periods: one would end as the next
// pulse does, and cut the watch of a pulse near the stay short.
#define HANDOVER_WATCH_PERIODS 2U

static uint handoverPin;  // the line pulsed
static bool handoverPulsing;

// Stop: the line back to SIO, at its rest level, before the slice stops,
// then the pins as a test run leaves them.
static void handoverPulseStop(void) {
  if (!handoverPulsing) return;
  gpio_set_function(handoverPin, GPIO_FUNC_SIO);
  pwm_set_enabled(pwm_gpio_to_slice_num(handoverPin), false);
  putPins(CE_MASK, 0);
  gpio_set_dir_in_masked(ADDR_MASK | CE_MASK);
  gpio_pull_down(CE_GPIO);
  vcsromBenchHandoverState.widthNs = 0;
  handoverPulsing = false;
}

// Start pulses `widthNs` wide: false when the slice cannot make them (under
// a count, or over half the period).
static bool handoverPulseStart(uint32_t widthNs) {
  volatile BenchHandover* state = &vcsromBenchHandoverState;
  // The trigger's lowest set bit is the line pulsed ($FF0: A4): cleared, it
  // gives the rest address ($FE0).
  const uint32_t bit = (uint32_t)__builtin_ctz(HANDOVER_TRIGGER_ADDR);
  const uint32_t rest = HANDOVER_TRIGGER_ADDR & ~(1U << bit);
  const uint32_t clk = clock_get_hz(clk_sys);
  const uint32_t counts = (uint32_t)((uint64_t)HANDOVER_PULSE_PERIOD_US * clk /
                                     HANDOVER_PULSE_US_PER_S);
  // The width in whole counts, rounded.
  const uint32_t level =
      (uint32_t)((((uint64_t)widthNs * clk) + (NS_PER_S / 2U)) / NS_PER_S);
  if (counts > HANDOVER_PULSE_COUNTS_MAX || level < 1U || level * 2U > counts) {
    return false;
  }

  const uint pin = ADDR_GPIO_BASE + bit;
  const uint slice = pwm_gpio_to_slice_num(pin);
  pwm_config config = pwm_get_default_config();
  pwm_config_set_clkdiv_int(&config, 1U);
  pwm_config_set_wrap(&config, (uint16_t)(counts - 1U));
  pwm_init(slice, &config, false);
  pwm_set_chan_level(slice, pwm_gpio_to_channel(pin), (uint16_t)level);
  // A stopped slice still compares its counter with the level: the counter
  // starts at the level, so the line is low until a whole period has gone.
  pwm_set_counter(slice, (uint16_t)level);
  // The lines as a test run takes them: CE low, every line an output at the
  // rest address, then CE high; then the pulsed line to its slice.
  putPins(ADDR_MASK | CE_MASK, rest << ADDR_GPIO_BASE);
  gpio_set_dir_out_masked(ADDR_MASK | CE_MASK);
  putPins(CE_MASK, CE_MASK);
  gpio_set_function(pin, GPIO_FUNC_PWM);

  state->pulseCycles = level;
  state->periodCycles = counts;
  state->clkSysHz = clk;
  state->rest = rest;
  state->line = bit;
  state->widthNs = widthNs;
  handoverPin = pin;
  handoverPulsing = true;
  pwm_set_enabled(slice, true);
  return true;
}

// Start, stop or change the pulses as vcsromBenchHandover says, then the
// counted run vcsromBenchHandoverWatch asks for: that many watches, and how
// many saw the trigger.
static void handoverPoll(void) {
  volatile BenchHandover* state = &vcsromBenchHandoverState;
  const uint32_t wanted = vcsromBenchHandover;
  if (wanted != state->widthNs) {
    handoverPulseStop();
    if (wanted != 0 && !handoverPulseStart(wanted)) {
      state->refused++;
      vcsromBenchHandover = 0;
    }
  }
  const uint32_t watches = vcsromBenchHandoverWatch;
  if (watches == 0) return;
  const uint32_t want = CE_MASK | (HANDOVER_TRIGGER_ADDR << ADDR_GPIO_BASE);
  uint32_t taken = 0;
  for (uint32_t i = 0; i < watches; i++) {
    if (handover_waitTrigger(HANDOVER_WATCH_PERIODS *
                             HANDOVER_PULSE_PERIOD_US)) {
      taken++;
      // The rest of this pulse first: the next watch is another pulse's.
      while ((sio_hw->gpio_in & (CE_MASK | ADDR_MASK)) == want) {
        tight_loop_contents();
      }
    }
  }
  state->watches = watches;
  state->taken = taken;
  state->runs++;
  vcsromBenchHandoverWatch = 0;
}
#endif

void bench_poll(const RomemulEntry* rom) {
#if defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)
  // A test run takes the same pins: the trigger stops first.
  if (vcsromBenchRequest != 0) vcsromBenchTrigger = 0;
  triggerPoll();
#endif
#if defined(VCSROM_HANDOVER) && (VCSROM_HANDOVER != 0)
  // A test run takes the same pins: the pulses stop first, with no count.
  if (vcsromBenchRequest != 0) {
    vcsromBenchHandover = 0;
    vcsromBenchHandoverWatch = 0;
  }
  handoverPoll();
#endif
  if (vcsromBenchRequest == 0) return;
  // No interrupt in the middle of a timed sequence.
  const uint32_t saved = save_and_disable_interrupts();
  run(rom, vcsromBenchRequest == REQUEST_WITH_DMA_LOAD);
  restore_interrupts(saved);
  vcsromBenchRequest = 0;
}
