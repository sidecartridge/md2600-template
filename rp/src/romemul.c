/**
 * File: romemul.c
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The cartridge bus engine (see romemul.pio). After sidecartos's
 * RP2350B engine (tosemul_2350b.c): an address state machine, a two-channel
 * DMA lookup, a data state machine; here 8 bits wide, selected by CE (the
 * 6507's A12) and asked for a byte whenever A0-A11 change.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/romemul.c at commit 154da13, unchanged.
 */

#include "include/romemul.h"

#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/structs/busctrl.h"
#include "pico/stdlib.h"
#include "romemul.pio.h"

static_assert(ROMEMUL_CE_GPIO == CE_GPIO,
              "romemul.pio's CE_GPIO must be the board header's CE_GPIO");

// The data PIO reaches D0-D7 (GPIO 32-39) only through the GPIO 16-47 window.
#define DATA_PIO_GPIO_BASE 16

// Shift registers: shift every bit, no auto push or pull.
#define SHIFT_BITS 32
// The address bits romemul_hotspot's compares drop as assembled (its
// `out null, 2`): a group of four.
#define HOTSPOT_BITS_ASSEMBLED 2
// The SRAM copy is aligned to a bank: its address >> ROM_BASE_SHIFT is what
// the address state machine puts above A0-A11 (above A0-A11 << 1 with the
// drive mask).
#define ROM_BASE_SHIFT ROMEMUL_BASE_SHIFT

#define ADDR_PIO pio0
#define DATA_PIO pio1

// Builds with bus stuffing use the data program that parks while CE is low
// (romemul.pio): the stuff state machine owns D0-D7 in those cycles.
// Builds with the drive mask (VCSROM_MASK) look up 16-bit entries: the
// address program that forms an entry's address, the data program that sets
// the pin directions from it, and a 16-bit lookup.
#if defined(VCSROM_STUFF) && (VCSROM_STUFF != 0)
#define DATA_PROGRAM romemul_data_park_program
#define DATA_PROGRAM_CONFIG romemul_data_park_program_get_default_config
#elif defined(VCSROM_MASK) && (VCSROM_MASK != 0)
#define DATA_PROGRAM romemul_data_mask_program
#define DATA_PROGRAM_CONFIG romemul_data_mask_program_get_default_config
#else
#define DATA_PROGRAM romemul_data_program
#define DATA_PROGRAM_CONFIG romemul_data_program_get_default_config
#endif
// Builds with slices (VCSROM_SLICES) use the drive mask's address program
// that asks for the current address again after a new base.
#if defined(VCSROM_SLICES) && (VCSROM_SLICES != 0)
#define ADDR_PROGRAM romemul_addr16_slices_program
#define ADDR_PROGRAM_CONFIG romemul_addr16_slices_program_get_default_config
#define LOOKUP_SIZE DMA_SIZE_16
#elif defined(VCSROM_MASK) && (VCSROM_MASK != 0)
#define ADDR_PROGRAM romemul_addr16_program
#define ADDR_PROGRAM_CONFIG romemul_addr16_program_get_default_config
#define LOOKUP_SIZE DMA_SIZE_16
#else
#define ADDR_PROGRAM romemul_addr_program
#define ADDR_PROGRAM_CONFIG romemul_addr_program_get_default_config
#define LOOKUP_SIZE DMA_SIZE_8
#endif

static int addrSm = -1;
static int dataSm = -1;
static int addrOffset = -1;
static int dataOffset = -1;
static int addrDmaChannel = -1;
static int lookupDmaChannel = -1;

// The cartridge's inputs: A0-A11 and CE, with input enabled and the pad
// isolation the reset left cleared (gpio_init). CE keeps its pull-down: it
// reads low, not selected, while the console is off and the line floats.
static void busInputs(void) {
  for (uint pin = ADDR_GPIO_BASE; pin < ADDR_GPIO_BASE + ADDR_PIN_COUNT;
       pin++) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_disable_pulls(pin);
  }
  gpio_init(CE_GPIO);
  gpio_set_dir(CE_GPIO, GPIO_IN);
  gpio_pull_down(CE_GPIO);
}

static void addrSmInit(uint offset, uint32_t romBase) {
  pio_sm_config cfg = ADDR_PROGRAM_CONFIG(offset);
  sm_config_set_in_pins(&cfg, ADDR_GPIO_BASE);
  sm_config_set_in_pin_count(&cfg, ADDR_PIN_COUNT);
  sm_config_set_in_shift(&cfg, false, false, SHIFT_BITS);  // left, no autopush
  sm_config_set_out_shift(&cfg, true, false, SHIFT_BITS);
  // `mov x, status`: all ones while no new base waits in the TX FIFO.
  sm_config_set_mov_status(&cfg, STATUS_TX_LESSTHAN, 1);
  sm_config_set_clkdiv(&cfg, 1.0F);
  pio_sm_init(ADDR_PIO, addrSm, offset, &cfg);
  // The program's first instruction pulls the base once and keeps it in OSR.
  pio_sm_put(ADDR_PIO, addrSm, romBase >> ROM_BASE_SHIFT);
}

static void dataSmInit(uint offset) {
  pio_sm_config cfg = DATA_PROGRAM_CONFIG(offset);
  sm_config_set_out_pins(&cfg, DATA_GPIO_BASE, DATA_PIN_COUNT);
  sm_config_set_out_shift(&cfg, true, false, SHIFT_BITS);  // right, no autopull
  sm_config_set_jmp_pin(&cfg, CE_GPIO);
  sm_config_set_clkdiv(&cfg, 1.0F);
  for (uint pin = DATA_GPIO_BASE; pin < DATA_GPIO_BASE + DATA_PIN_COUNT;
       pin++) {
    pio_gpio_init(DATA_PIO, pin);
    // No pull, as a ROM chip: when the 6507 reads the TIA, which drives only
    // D6-D7, the other lines keep the level the bus last held, and programs
    // can depend on it.
    gpio_disable_pulls(pin);
    gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_8MA);
  }
  // Inputs until CE asks for them: the program drives them only then.
  pio_sm_set_consecutive_pindirs(DATA_PIO, dataSm, DATA_GPIO_BASE,
                                 DATA_PIN_COUNT, false);
  pio_sm_init(DATA_PIO, dataSm, offset, &cfg);
}

// Lookup channel: one byte from the address it is given (its read-address
// trigger) to the data state machine's TX FIFO; then back to the address
// channel. Address channel: one pointer from the address state machine's RX
// FIFO into the lookup channel's read-address trigger.
static void dmaInit(void) {
  dma_channel_config lookup = dma_channel_get_default_config(lookupDmaChannel);
  channel_config_set_transfer_data_size(&lookup, LOOKUP_SIZE);
  channel_config_set_read_increment(&lookup, false);
  channel_config_set_write_increment(&lookup, false);
  channel_config_set_dreq(&lookup, pio_get_dreq(DATA_PIO, dataSm, true));
  channel_config_set_chain_to(&lookup, addrDmaChannel);
  channel_config_set_high_priority(&lookup, true);
  dma_channel_configure(lookupDmaChannel, &lookup, &DATA_PIO->txf[dataSm], NULL,
                        1, false);

  dma_channel_config addr = dma_channel_get_default_config(addrDmaChannel);
  channel_config_set_transfer_data_size(&addr, DMA_SIZE_32);
  channel_config_set_read_increment(&addr, false);
  channel_config_set_write_increment(&addr, false);
  channel_config_set_dreq(&addr, pio_get_dreq(ADDR_PIO, addrSm, false));
  channel_config_set_high_priority(&addr, true);
  dma_channel_configure(addrDmaChannel, &addr,
                        &dma_hw->ch[lookupDmaChannel].al3_read_addr_trig,
                        &ADDR_PIO->rxf[addrSm], 1, true);
}

bool romemul_start(const RomemulEntry* rom) {
  if (((uintptr_t)rom & (ROMEMUL_BANK_BYTES - 1)) != 0) return false;
  if (addrSm >= 0) return false;  // already serving

  busInputs();
  // The DMA reads SRAM ahead of the cores on the bus fabric.
  busctrl_hw->priority =
      BUSCTRL_BUS_PRIORITY_DMA_R_BITS | BUSCTRL_BUS_PRIORITY_DMA_W_BITS;

  pio_set_gpio_base(DATA_PIO, DATA_PIO_GPIO_BASE);
  addrSm = pio_claim_unused_sm(ADDR_PIO, false);
  dataSm = pio_claim_unused_sm(DATA_PIO, false);
  addrDmaChannel = dma_claim_unused_channel(false);
  lookupDmaChannel = dma_claim_unused_channel(false);
  if (addrSm < 0 || dataSm < 0 || addrDmaChannel < 0 || lookupDmaChannel < 0 ||
      !pio_can_add_program(ADDR_PIO, &ADDR_PROGRAM) ||
      !pio_can_add_program(DATA_PIO, &DATA_PROGRAM)) {
    romemul_stop();
    return false;
  }
  addrOffset = pio_add_program(ADDR_PIO, &ADDR_PROGRAM);
  dataOffset = pio_add_program(DATA_PIO, &DATA_PROGRAM);

  dataSmInit((uint)dataOffset);
  addrSmInit((uint)addrOffset, (uint32_t)(uintptr_t)rom);
  dmaInit();
  // The data side first, so the first lookup has somewhere to go.
  pio_sm_set_enabled(DATA_PIO, dataSm, true);
  pio_sm_set_enabled(ADDR_PIO, addrSm, true);
  return true;
}

void romemul_setClkdiv(uint16_t intPart, uint8_t frac) {
  if (intPart == 0) return;  // 0 would mean 65536
  if (addrSm >= 0) pio_sm_set_clkdiv_int_frac8(ADDR_PIO, addrSm, intPart, frac);
  if (dataSm >= 0) pio_sm_set_clkdiv_int_frac8(DATA_PIO, dataSm, intPart, frac);
}

int romemul_watchStart(uint32_t addr) {
  static int watchOffset = -1;
  if (watchOffset < 0) {
    if (!pio_can_add_program(ADDR_PIO, &romemul_watch_program)) return -1;
    watchOffset = pio_add_program(ADDR_PIO, &romemul_watch_program);
  }
  int watchSm = pio_claim_unused_sm(ADDR_PIO, false);
  if (watchSm < 0) return -1;
  pio_sm_config cfg = romemul_watch_program_get_default_config(watchOffset);
  sm_config_set_in_pins(&cfg, ADDR_GPIO_BASE);
  sm_config_set_in_pin_count(&cfg, ADDR_PIN_COUNT);
  sm_config_set_in_shift(&cfg, false, false, SHIFT_BITS);
  sm_config_set_clkdiv(&cfg, 1.0F);
  pio_sm_init(ADDR_PIO, watchSm, watchOffset, &cfg);
  pio_sm_put(ADDR_PIO, watchSm, addr & (ROMEMUL_ROM_SIZE - 1));
  pio_sm_set_enabled(ADDR_PIO, watchSm, true);
  return watchSm;
}

int romemul_hotspotGroupStart(uint32_t first, uint32_t bits) {
  static int hotspotOffset = -1;
  static uint32_t hotspotBits = 0;
  // The program as assembled ignores 2 address bits in its compares.
  static uint16_t code[sizeof(romemul_hotspot_program_instructions) /
                       sizeof(romemul_hotspot_program_instructions[0])];
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  if (bits < 1 || bits > ROMEMUL_HOTSPOT_BITS_MAX ||
      (first & ((1U << bits) - 1U)) != 0) {
    return -1;
  }
  if (hotspotOffset < 0) {
    // Each `out null, 2` becomes `out null, bits`: the compares drop the
    // group's low `bits` address bits.
    const uint16_t assembled = pio_encode_out(pio_null, HOTSPOT_BITS_ASSEMBLED);
    for (size_t i = 0; i < count_of(code); i++) {
      const uint16_t instr = romemul_hotspot_program_instructions[i];
      code[i] = instr == assembled ? pio_encode_out(pio_null, bits) : instr;
    }
    pio_program_t program = romemul_hotspot_program;
    program.instructions = code;
    pio_set_gpio_base(pio, 0);
    if (!pio_can_add_program(pio, &program)) return -1;
    hotspotOffset = pio_add_program(pio, &program);
    hotspotBits = bits;
  } else if (bits != hotspotBits) {
    return -1;
  }
  int hotspotSm = pio_claim_unused_sm(pio, false);
  if (hotspotSm < 0) return -1;
  pio_sm_config cfg = romemul_hotspot_program_get_default_config(hotspotOffset);
  sm_config_set_in_pins(&cfg, ADDR_GPIO_BASE);
  sm_config_set_in_pin_count(&cfg, ADDR_PIN_COUNT);
  sm_config_set_in_shift(&cfg, false, false, SHIFT_BITS);  // left
  sm_config_set_out_shift(&cfg, true, false, SHIFT_BITS);  // right
  sm_config_set_jmp_pin(&cfg, CE_GPIO);
  sm_config_set_clkdiv(&cfg, 1.0F);
  pio_sm_init(pio, hotspotSm, hotspotOffset, &cfg);
  // The group's address bits above its low `bits`.
  pio_sm_put(pio, hotspotSm, (first & (ROMEMUL_ROM_SIZE - 1)) >> bits);
  pio_sm_set_enabled(pio, hotspotSm, true);
  return hotspotSm;
}

int romemul_hotspotStart(uint32_t first) {
  return romemul_hotspotGroupStart(first, HOTSPOT_BITS_ASSEMBLED);
}

int romemul_lowWatchStart(void) {
  PIO pio = ROMEMUL_HOTSPOT_PIO;
  pio_set_gpio_base(pio, 0);
  if (!pio_can_add_program(pio, &romemul_lowwatch_program)) return -1;
  const int lowSm = pio_claim_unused_sm(pio, false);
  if (lowSm < 0) return -1;
  const uint offset = pio_add_program(pio, &romemul_lowwatch_program);
  pio_sm_config cfg = romemul_lowwatch_program_get_default_config(offset);
  sm_config_set_in_pins(&cfg, ADDR_GPIO_BASE);
  sm_config_set_in_pin_count(&cfg, ADDR_PIN_COUNT);
  sm_config_set_in_shift(&cfg, false, false, SHIFT_BITS);  // left
  sm_config_set_jmp_pin(&cfg, CE_GPIO);
  sm_config_set_clkdiv(&cfg, 1.0F);
  pio_sm_init(pio, (uint)lowSm, offset, &cfg);
  pio_sm_set_enabled(pio, (uint)lowSm, true);
  return lowSm;
}

// --- Bus stuffing (see romemul.pio) -----------------------------------------
#define STUFF_WATCH_PIO ROMEMUL_HOTSPOT_PIO
#define STUFF_MIRROR_A6_A7 1U  // A6 = 1, A7 = 0: the TIA's mirror $40-$7F
#define STUFF_WATCH_PINS 8     // A0-A7
static int stuffSm = -1;
static int stuffWatchSm = -1;
static int stuffDmaChannel = -1;

bool romemul_stuffStart(void) {
  if (dataSm < 0 || stuffSm >= 0) return false;
  stuffSm = pio_claim_unused_sm(DATA_PIO, false);
  stuffWatchSm = pio_claim_unused_sm(STUFF_WATCH_PIO, false);
  stuffDmaChannel = dma_claim_unused_channel(false);
  if (stuffSm < 0 || stuffWatchSm < 0 || stuffDmaChannel < 0 ||
      !pio_can_add_program(DATA_PIO, &romemul_stuff_program) ||
      !pio_can_add_program(STUFF_WATCH_PIO, &romemul_stuffwatch_program)) {
    return false;
  }
  // The stuff state machine: D0-D7 as its out pins (pio_gpio_init'd with
  // the data state machine), directions left alone until a stuff.
  const uint stuffOffset = pio_add_program(DATA_PIO, &romemul_stuff_program);
  pio_sm_config cfg = romemul_stuff_program_get_default_config(stuffOffset);
  sm_config_set_out_pins(&cfg, DATA_GPIO_BASE, DATA_PIN_COUNT);
  sm_config_set_out_shift(&cfg, true, false, SHIFT_BITS);
  sm_config_set_clkdiv(&cfg, 1.0F);
  pio_sm_init(DATA_PIO, stuffSm, stuffOffset, &cfg);

  // The watcher: A0-A7 and CE, from GPIO base 0.
  pio_set_gpio_base(STUFF_WATCH_PIO, 0);
  const uint watchOffset =
      pio_add_program(STUFF_WATCH_PIO, &romemul_stuffwatch_program);
  pio_sm_config wcfg =
      romemul_stuffwatch_program_get_default_config(watchOffset);
  sm_config_set_in_pins(&wcfg, ADDR_GPIO_BASE);
  sm_config_set_in_pin_count(&wcfg, STUFF_WATCH_PINS);
  sm_config_set_in_shift(&wcfg, false, false, SHIFT_BITS);  // left
  sm_config_set_out_shift(&wcfg, true, false, SHIFT_BITS);  // right
  sm_config_set_clkdiv(&wcfg, 1.0F);
  pio_sm_init(STUFF_WATCH_PIO, stuffWatchSm, watchOffset, &wcfg);
  pio_sm_put(STUFF_WATCH_PIO, stuffWatchSm, STUFF_MIRROR_A6_A7);

  // The stream: bytes from SRAM into the stuff state machine's TX FIFO.
  dma_channel_config dcfg = dma_channel_get_default_config(stuffDmaChannel);
  channel_config_set_transfer_data_size(&dcfg, DMA_SIZE_8);
  channel_config_set_read_increment(&dcfg, true);
  channel_config_set_write_increment(&dcfg, false);
  channel_config_set_dreq(&dcfg, pio_get_dreq(DATA_PIO, stuffSm, true));
  dma_channel_configure(stuffDmaChannel, &dcfg, &DATA_PIO->txf[stuffSm], NULL,
                        0, false);

  pio_sm_set_enabled(DATA_PIO, stuffSm, true);
  pio_sm_set_enabled(STUFF_WATCH_PIO, stuffWatchSm, true);
  return true;
}

void romemul_stuffStream(const uint8_t* bytes, uint32_t count) {
  if (stuffSm < 0) return;
  dma_channel_abort(stuffDmaChannel);
  pio_sm_clear_fifos(DATA_PIO, stuffSm);
  dma_channel_transfer_from_buffer_now(stuffDmaChannel, bytes, count);
}

uint32_t romemul_stuffFifoLevel(void) {
  if (stuffSm < 0) return 0;
  return pio_sm_get_tx_fifo_level(DATA_PIO, stuffSm);
}

uint32_t romemul_stuffLeft(void) {
  if (stuffDmaChannel < 0) return 0;
  return dma_hw->ch[stuffDmaChannel].transfer_count &
         DMA_CH0_TRANS_COUNT_COUNT_BITS;
}

void romemul_stuffWatch(bool enabled) {
  if (stuffWatchSm < 0) return;
  pio_sm_set_enabled(STUFF_WATCH_PIO, stuffWatchSm, enabled);
  // A stuff it raised and nobody took yet would fire on the next IRQ wait.
  pio_interrupt_clear(DATA_PIO, 0);
}

// --- Slices (see romemul.pio) -----------------------------------------------
#define QUARTER_ADDR_BIT 10U  // a quarter is A10-A11
#define QUARTER_FIRST_GPIO (ADDR_GPIO_BASE + QUARTER_ADDR_BIT)
#define QUARTER_PIN_COUNT 2U
#define QUARTER_TABLE_SHIFT 4  // the table: 16-byte aligned, four words
static int quarterSm = -1;
static int quarterPtrChannel = -1;
static int quarterBaseChannel = -1;
static uint32_t quarterRefresh;

bool romemul_quarterStart(const volatile uint32_t* table) {
  const uint32_t tableAddr = (uint32_t)(uintptr_t)table;
  if (addrSm < 0 || quarterSm >= 0 ||
      (tableAddr & ((1U << QUARTER_TABLE_SHIFT) - 1U)) != 0) {
    return false;
  }
  quarterSm = pio_claim_unused_sm(DATA_PIO, false);
  quarterPtrChannel = dma_claim_unused_channel(false);
  quarterBaseChannel = dma_claim_unused_channel(false);
  if (quarterSm < 0 || quarterPtrChannel < 0 || quarterBaseChannel < 0 ||
      !pio_can_add_program(DATA_PIO, &romemul_quarter_program)) {
    return false;
  }
  const uint offset = pio_add_program(DATA_PIO, &romemul_quarter_program);
  pio_sm_config cfg = romemul_quarter_program_get_default_config(offset);
  sm_config_set_in_pins(&cfg, QUARTER_FIRST_GPIO);
  sm_config_set_in_pin_count(&cfg, QUARTER_PIN_COUNT);
  sm_config_set_in_shift(&cfg, false, false, SHIFT_BITS);  // left
  sm_config_set_out_shift(&cfg, true, false, SHIFT_BITS);
  // `mov x, status`: all ones while no refresh waits in the TX FIFO.
  sm_config_set_mov_status(&cfg, STATUS_TX_LESSTHAN, 1);
  sm_config_set_clkdiv(&cfg, 1.0F);
  pio_sm_init(DATA_PIO, quarterSm, offset, &cfg);
  quarterRefresh = tableAddr >> QUARTER_TABLE_SHIFT;
  pio_sm_put(DATA_PIO, quarterSm, quarterRefresh);

  // Base channel: the table word the pointer channel points it at, into the
  // address state machine's TX FIFO; then back to the pointer channel.
  // Pointer channel: one pointer from the quarter state machine's RX FIFO
  // into the base channel's read-address trigger. As the lookup chain.
  dma_channel_config base = dma_channel_get_default_config(quarterBaseChannel);
  channel_config_set_transfer_data_size(&base, DMA_SIZE_32);
  channel_config_set_read_increment(&base, false);
  channel_config_set_write_increment(&base, false);
  channel_config_set_dreq(&base, pio_get_dreq(ADDR_PIO, addrSm, true));
  channel_config_set_chain_to(&base, quarterPtrChannel);
  channel_config_set_high_priority(&base, true);
  dma_channel_configure(quarterBaseChannel, &base, &ADDR_PIO->txf[addrSm], NULL,
                        1, false);

  dma_channel_config ptr = dma_channel_get_default_config(quarterPtrChannel);
  channel_config_set_transfer_data_size(&ptr, DMA_SIZE_32);
  channel_config_set_read_increment(&ptr, false);
  channel_config_set_write_increment(&ptr, false);
  channel_config_set_dreq(&ptr, pio_get_dreq(DATA_PIO, quarterSm, false));
  channel_config_set_high_priority(&ptr, true);
  dma_channel_configure(quarterPtrChannel, &ptr,
                        &dma_hw->ch[quarterBaseChannel].al3_read_addr_trig,
                        &DATA_PIO->rxf[quarterSm], 1, true);

  pio_sm_set_enabled(DATA_PIO, quarterSm, true);
  return true;
}

volatile uint32_t* romemul_quarterRefreshFifo(void) {
  return quarterSm >= 0 ? &DATA_PIO->txf[quarterSm] : NULL;
}

uint32_t romemul_quarterRefreshWord(void) { return quarterRefresh; }

volatile uint32_t* romemul_baseFifo(void) {
  return addrSm >= 0 ? &ADDR_PIO->txf[addrSm] : NULL;
}

uint32_t romemul_watchTake(int watchSm) {
  uint32_t events = 0;
  while (!pio_sm_is_rx_fifo_empty(ADDR_PIO, watchSm)) {
    (void)pio_sm_get(ADDR_PIO, watchSm);
    events++;
  }
  return events;
}

void romemul_stop(void) {
  if (dataSm >= 0) {
    pio_sm_set_enabled(DATA_PIO, dataSm, false);
    // A disabled state machine keeps driving its pins: let go of D0-D7.
    pio_sm_set_consecutive_pindirs(DATA_PIO, dataSm, DATA_GPIO_BASE,
                                   DATA_PIN_COUNT, false);
  }
  if (addrSm >= 0) pio_sm_set_enabled(ADDR_PIO, addrSm, false);
  if (lookupDmaChannel >= 0) {
    // Chain the lookup channel to itself (no chaining), so it cannot start
    // the address channel again while they are aborted.
    hw_write_masked(&dma_hw->ch[lookupDmaChannel].al1_ctrl,
                    (uint)lookupDmaChannel << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB,
                    DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS);
  }
  if (addrDmaChannel >= 0) {
    dma_channel_abort(addrDmaChannel);
    dma_channel_unclaim(addrDmaChannel);
  }
  if (lookupDmaChannel >= 0) {
    dma_channel_abort(lookupDmaChannel);
    dma_channel_unclaim(lookupDmaChannel);
  }
  if (addrOffset >= 0) {
    pio_remove_program(ADDR_PIO, &ADDR_PROGRAM, (uint)addrOffset);
  }
  if (dataOffset >= 0) {
    pio_remove_program(DATA_PIO, &DATA_PROGRAM, (uint)dataOffset);
  }
  if (addrSm >= 0) pio_sm_unclaim(ADDR_PIO, addrSm);
  if (dataSm >= 0) pio_sm_unclaim(DATA_PIO, dataSm);
  addrSm = dataSm = addrOffset = dataOffset = -1;
  addrDmaChannel = lookupDmaChannel = -1;
}
