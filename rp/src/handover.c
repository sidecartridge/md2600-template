/**
 * File: handover.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The hand-over's timed watch for the trigger (handover.h), the
 * step of the board's side every firmware shares.
 *
 * From rp2350-booster-bootloader at 494b208, waitTrigger in
 * booster/src/hosts/atari2600/host_atari2600.c, where it ran on the PAL
 * console. The two loops are unchanged: their instructions set the stay a
 * read must hold. Changed here: its name; the timer read from its register
 * by name; and the interrupts masked inside it, where its callers there
 * masked them around it.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/handover.c at commit 154da13, unchanged.
 */

#include "include/handover.h"

#include "hardware/structs/m33.h"
#include "hardware/structs/sio.h"
#include "hardware/structs/timer.h"
#include "hardware/sync.h"
#include "pico.h"

#define ADDR_LINES 0xFFFU  // A0-A11
#define NS_PER_S 1000000000ULL
// The stay in clk_sys cycles, a constant of the build: 72 at 240 MHz.
#define STAY_CYCLES \
  ((uint32_t)(((uint64_t)SYS_CLK_HZ * HANDOVER_STAY_NS) / NS_PER_S))

bool __no_inline_not_in_flash_func(handover_waitTrigger)(uint32_t waitUs) {
  const uint32_t want =
      (1U << CE_GPIO) | (HANDOVER_TRIGGER_ADDR << ADDR_GPIO_BASE);
  const uint32_t mask = (1U << CE_GPIO) | (ADDR_LINES << ADDR_GPIO_BASE);
  const uint32_t stay = STAY_CYCLES;
  const uint32_t interrupts = save_and_disable_interrupts();
  // The cycle counter times the stay.
  m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
  m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
  bool seen = false;
  const uint32_t start = timer0_hw->timerawl;
  while (timer0_hw->timerawl - start < waitUs) {
    if ((sio_hw->gpio_in & mask) != want) continue;
    const uint32_t from = m33_hw->dwt_cyccnt;
    bool held = true;
    while (m33_hw->dwt_cyccnt - from < stay) {
      if ((sio_hw->gpio_in & mask) != want) {
        held = false;
        break;
      }
    }
    if (held) {
      seen = true;
      break;
    }
  }
  restore_interrupts(interrupts);
  return seen;
}
