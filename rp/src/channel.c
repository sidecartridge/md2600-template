/**
 * File: channel.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The command channel's transport on the cartridge port
 * (channel.h), after the Multi-device's commemul. Core 1 captures it, as the
 * Superchip's writes are caught (banks.c): it reads A0-A11 and CE through
 * SIO, and a read of the command page counts once its address has held
 * CHANNEL_DWELL_NS (the 6507's lines pass through other addresses as they
 * change: a shorter stay is a transient), once a stay on the page; the byte
 * sent (A0-A7) goes into a ring core 0's main loop polls. No PIO state
 * machine and no DMA channel. The replies go into the reply page's entries
 * in the served ROM.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/channel.c at commit b2e657c, unchanged.
 */

#include "include/channel.h"

#include <string.h>

#include "build_id.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "pico/multicore.h"

#define CHANNEL_BYTE_MASK 0xFFU   // A0-A7: the byte sent
#define CHANNEL_ADDR_BITS 0xFFFU  // A0-A11
// The pins core 1 reads: A0-A11 and CE.
#define CHANNEL_ADDR_CE \
  ((CHANNEL_ADDR_BITS << ADDR_GPIO_BASE) | (1U << CE_GPIO))
// A read counts once its address has held this long: the 6507's lines
// settle within ~300 ns and then hold ~500 ns. At 250 ns (the Superchip's
// dwell, banks.c) the bench's DMA load slowed core 1 enough that 25 of 64
// passes of 250 ns through the page were taken. In cycles of the clock set
// at boot (the board's SYS_CLK_HZ), so a scheme's loop needs no setup.
#define CHANNEL_DWELL_NS 300U
#define CYCLES_PER_US (SYS_CLK_HZ / 1000000U)
#define NS_PER_US 1000U
#define CHANNEL_DWELL_CYCLES (CHANNEL_DWELL_NS * CYCLES_PER_US / NS_PER_US)
#define CHANNEL_SEED 1U

#if defined(VCSROM_INPUT) && (VCSROM_INPUT != 0)
#include "include/input.h"
// Each capture is A0-A11: its page says whose it is (channel_poll).
typedef uint16_t ChannelSample;
#define CHANNEL_SAMPLE_BITS CHANNEL_ADDR_BITS
#else
// Each capture is the byte sent, A0-A7.
typedef uint8_t ChannelSample;
#define CHANNEL_SAMPLE_BITS CHANNEL_BYTE_MASK
#endif

// An entry of the served ROM holding `byte`, driven.
#if defined(VCSROM_MASK) && (VCSROM_MASK != 0)
#define CHANNEL_DRIVEN 0xFF00U
#define CHANNEL_ENTRY(byte) ((RomemulEntry)(CHANNEL_DRIVEN | (byte)))
#else
#define CHANNEL_ENTRY(byte) ((RomemulEntry)(byte))
#endif

Chancore vcsromChannel;
volatile uint8_t vcsromChannelLog[CHANNEL_LOG_SIZE];
volatile uint32_t vcsromChannelLogCount;
volatile uint32_t vcsromChannelPollGapMaxUs;
volatile uint32_t vcsromChannelPollWorkMaxUs;
volatile uint32_t vcsromChannelRejects;

static ChannelSample ring[CHANNEL_RING_SIZE];
static volatile uint32_t ringHead;  // captures core 1 has put in, in all
static uint32_t consumed;           // captures core 0 has taken, in all
static bool started;
static bool polled;  // a poll since start: the gaps are timed from it
static uint32_t lastPollUs;
static volatile RomemulEntry* replyPage;
static uint32_t replyBanks;

void channel_core1Init(void) {
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
}

// Another byte of the page before the dwell is the lines still settling
// (timed again from it); after the byte is taken, the rest of the stay is
// ignored. Only core 1 writes the ring and its count.
void __no_inline_not_in_flash_func(channel_captureStay)(uint32_t pins,
                                                        uint32_t start) {
  uint32_t held = pins & CHANNEL_ADDR_CE;
  bool taken = false;
  while (true) {
    const uint32_t current = sio_hw->gpio_in & CHANNEL_ADDR_CE;
    const uint32_t now = m33_hw->dwt_cyccnt;
    if (!channel_onWindow(current)) break;
    if (current != held) {
      held = current;
      start = now;
      continue;
    }
    if (!taken && now - start >= CHANNEL_DWELL_CYCLES) {
      const uint32_t head = ringHead;
      ring[head % CHANNEL_RING_SIZE] =
          (ChannelSample)((held >> ADDR_GPIO_BASE) & CHANNEL_SAMPLE_BITS);
      __dmb();  // the capture in the ring before the count that shows it
      ringHead = head + 1U;
      taken = true;
    }
  }
  if (!taken) vcsromChannelRejects++;
}

// Core 1 with no bank scheme: nothing but the capture.
static void __no_inline_not_in_flash_func(captureLoop)(void) {
  channel_core1Init();
  while (true) channel_capture();
}

static void writeReply(void* ctx, uint32_t offset, uint8_t byte) {
  (void)ctx;
  // The reply in SRAM before the token releases the host.
  if (offset == CHANCORE_REPLY_TOKEN) __dmb();
  volatile RomemulEntry* entry = replyPage + offset;
  for (uint32_t bank = 0; bank < replyBanks; bank++) {
    *entry = CHANNEL_ENTRY(byte);
    entry += ROMEMUL_ROM_SIZE;
  }
}

static uint32_t handle(void* ctx, uint8_t command, const uint8_t* payload,
                       uint32_t size, uint8_t* reply) {
  (void)ctx;
  switch (command) {
    case CHANNEL_ECHO: {
      // As much of the payload as a reply holds.
      const uint32_t count =
          size < CHANCORE_REPLY_MAX ? size : CHANCORE_REPLY_MAX;
      memcpy(reply, payload, count);
      return count;
    }
    case CHANNEL_HELLO: {
      const uint32_t length = (uint32_t)strlen(RELEASE_BUILD_ID);
      const uint32_t count =
          length < CHANCORE_REPLY_MAX ? length : CHANCORE_REPLY_MAX;
      memcpy(reply, RELEASE_BUILD_ID, count);
      return count;
    }
    case CHANNEL_LOG:
      for (uint32_t i = 0; i < size; i++) {
        vcsromChannelLog[vcsromChannelLogCount % CHANNEL_LOG_SIZE] = payload[i];
        vcsromChannelLogCount++;
      }
      return 0;
    default:
      return CHANCORE_UNKNOWN;
  }
}

bool channel_start(RomemulEntry* window, uint32_t banks, bool core1) {
  replyPage = window + VCSROM_CHANNEL_REPLY_PAGE;
  replyBanks = banks;
  chancore_init(&vcsromChannel, handle, writeReply, NULL, CHANNEL_SEED);
  consumed = ringHead;
  if (core1) multicore_launch_core1(captureLoop);
  started = true;
  return true;
}

void channel_reset(void) {
  if (!started) return;
  consumed = ringHead;
  chancore_resync(&vcsromChannel);
}

void channel_poll(void) {
  if (!started) return;
  const uint32_t now = time_us_32();
  // Not the first: the boot's wait for the reset vector comes before it.
  const uint32_t gap = polled ? now - lastPollUs : 0;
  polled = true;
  lastPollUs = now;
  if (gap > vcsromChannelPollGapMaxUs) vcsromChannelPollGapMaxUs = gap;
  const uint32_t end = ringHead;
  if (end == consumed) return;
  __dmb();  // the count before the bytes it shows
  if (end - consumed > CHANNEL_RING_SIZE) {
    // Overwritten before they were taken.
    chancore_overrun(&vcsromChannel);
    consumed = end;
    return;
  }
  while (consumed != end) {
#if defined(VCSROM_INPUT) && (VCSROM_INPUT != 0)
    // The command page's bytes to the protocol, the input windows' to
    // input.c.
    const uint32_t sample = ring[consumed % CHANNEL_RING_SIZE];
    const uint32_t page = sample >> CHANNEL_SAMPLE_PAGE_SHIFT;
    if (page == CHANNEL_COMMAND_PAGE_NUMBER) {
      chancore_take(&vcsromChannel, (uint8_t)sample, now);
    } else {
      input_take(page, (uint8_t)sample);
    }
#else
    chancore_take(&vcsromChannel, ring[consumed % CHANNEL_RING_SIZE], now);
#endif
    consumed++;
  }
  const uint32_t work = time_us_32() - now;
  if (work > vcsromChannelPollWorkMaxUs) vcsromChannelPollWorkMaxUs = work;
}
