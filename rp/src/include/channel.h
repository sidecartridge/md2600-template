/**
 * File: channel.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The command channel on the cartridge port (a build with
 * VCSROM_CHANNEL): the 6507 sends a byte by reading the command page (a
 * read of $FDxx sends xx) and reads the replies in the reply page ($FC00),
 * which the RP rewrites; the protocol is chancore's. A ROM that uses the
 * channel keeps both pages for it.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/channel.h at commit b2e657c, unchanged.
 */

#ifndef CHANNEL_H
#define CHANNEL_H

#include <stdbool.h>
#include <stdint.h>

#include "chancore.h"
#include "hardware/structs/m33.h"
#include "hardware/structs/sio.h"
#include "romemul.h"

// The pages, A0-A11 (build parameters).
#ifndef VCSROM_CHANNEL_COMMAND_PAGE
#define VCSROM_CHANNEL_COMMAND_PAGE 0xD00U  // $FD00
#endif
#ifndef VCSROM_CHANNEL_REPLY_PAGE
#define VCSROM_CHANNEL_REPLY_PAGE 0xC00U  // $FC00
#endif

// The pins (SIO's gpio_in) on the command page: its page bits, CE high.
#define CHANNEL_PAGE_BITS 0xF00U  // A8-A11
#define CHANNEL_PAGE_MASK \
  ((CHANNEL_PAGE_BITS << ADDR_GPIO_BASE) | (1U << CE_GPIO))
#define CHANNEL_PAGE_MATCH \
  ((VCSROM_CHANNEL_COMMAND_PAGE << ADDR_GPIO_BASE) | (1U << CE_GPIO))

#if defined(VCSROM_INPUT) && (VCSROM_INPUT != 0)
#include "windows.h"
// With the input windows (input.h): the command page or an input window's,
// CE high. Each capture is A0-A11, sorted by its page in channel_poll.
#define CHANNEL_SAMPLE_PAGE_SHIFT 8U  // A8-A11 in an A0-A11 capture
#define CHANNEL_PAGE_SHIFT (ADDR_GPIO_BASE + CHANNEL_SAMPLE_PAGE_SHIFT)
#define CHANNEL_PAGE_FIELD 0xFU
#define CHANNEL_COMMAND_PAGE_NUMBER \
  (VCSROM_CHANNEL_COMMAND_PAGE >> CHANNEL_SAMPLE_PAGE_SHIFT)
#define CHANNEL_WINDOW_PAGES             \
  ((1U << CHANNEL_COMMAND_PAGE_NUMBER) | \
   (((1U << WINDOW_INPUT_COUNT) - 1U) << WINDOW_INPUT_FIRST))
static __force_inline bool channel_onWindow(uint32_t pins) {
  return (pins & (1U << CE_GPIO)) != 0U &&
         ((CHANNEL_WINDOW_PAGES >>
           ((pins >> CHANNEL_PAGE_SHIFT) & CHANNEL_PAGE_FIELD)) &
          1U) != 0U;
}
#else
static __force_inline bool channel_onWindow(uint32_t pins) {
  return (pins & CHANNEL_PAGE_MASK) == CHANNEL_PAGE_MATCH;
}
#endif

// The commands served so far.
#define CHANNEL_ECHO 0x01U   // the payload back
#define CHANNEL_HELLO 0x02U  // the firmware's build ID
#define CHANNEL_LOG 0x80U    // one-way: the payload into vcsromChannelLog

// The protocol's state and counters (its first member, ChancoreStats), read
// over SWD.
extern Chancore vcsromChannel;

// The one-way log: the last CHANNEL_LOG_SIZE bytes and how many came.
#define CHANNEL_LOG_SIZE 256U
extern volatile uint8_t vcsromChannelLog[CHANNEL_LOG_SIZE];
extern volatile uint32_t vcsromChannelLogCount;

// Since boot (a bench run makes them large): the longest time between two
// polls, and the longest poll that took bytes. A byte waits in the ring at
// most the first, and its answer is written within the second: their sum
// bounds the time from a command's last byte to its answer.
extern volatile uint32_t vcsromChannelPollGapMaxUs;
extern volatile uint32_t vcsromChannelPollWorkMaxUs;

// Stays on the command page too short to be a read (the lines passing
// through it as they change), since boot.
extern volatile uint32_t vcsromChannelRejects;

// Write the reply page's first seed into `window`, the served ROM, and into
// its `banks` - 1 banks after it (each ROMEMUL_ROM_SIZE entries on: the
// reply page is in every bank), then let the main loop take the bytes. With
// `core1`, core 1 runs the channel's own capture loop (no bank scheme);
// otherwise the scheme's core 1 loop calls channel_capture. True when the
// channel runs.
bool channel_start(RomemulEntry* window, uint32_t banks, bool core1);

// Core 1, before a loop that calls channel_capture: the cycle counter it
// times the stays with.
void channel_core1Init(void);

// Core 1: a stay on the command page that began with `pins` at `start`
// (the cycle counter), its byte taken once it has held the dwell; returns
// when the address leaves the page or CE falls. Runs from SRAM.
void channel_captureStay(uint32_t pins, uint32_t start);

// Core 1, in its loop: the stay captured when the address is on the
// command page (or an input window: no hotspot can be read meanwhile, the
// 6507 is on the page).
static __force_inline void channel_capture(void) {
  const uint32_t pins = sio_hw->gpio_in;
  if (channel_onWindow(pins)) {
    channel_captureStay(pins, m33_hw->dwt_cyccnt);
  }
}

// Take the bytes core 1 captured since the last call: parse, dispatch,
// reply. Call it often: the ring holds CHANNEL_RING_SIZE bytes.
#define CHANNEL_RING_SIZE 1024U
void channel_poll(void);

// Forget the bytes captured so far and any frame in progress (the bench,
// around the walk, whose reads of the command page are not commands).
void channel_reset(void);

#endif  // CHANNEL_H
