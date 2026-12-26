/**
 * File: poweron.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The power-on check and the jump to Booster (see poweron.h).
 *
 * From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
 * bringup/src/poweron.c at commit e77a7b9, unchanged.
 */

#include "include/poweron.h"

#include <string.h>

#include "hardware/gpio.h"
#include "hardware/structs/watchdog.h"
#include "pico/stdlib.h"
#ifdef __arm__
#include "hardware/structs/m33.h"
#include "hardware/structs/nvic.h"
#include "hardware/structs/systick.h"
#include "hardware/sync.h"
#else
// A build for a computer: what runs the app there enters Booster its own way.
void poweronHostJump(uint32_t stackTop, uint32_t resetHandler);
#endif

// Where the program reads the flash address `addr`: `addr` itself on the
// board, and in the emulated flash on a computer, where XIP_BASE is that.
#define FLASH_READ_ADDR(addr) (XIP_BASE + ((addr) - FLASH_START))

enum {
  FLASH_START = 0x10000000,  // the chip's address of the flash
  SELECT_SETTLE_US = 10,     // the pull-down against the pad's capacitance
  UUID_CHARS = 36,
  STACK_ALIGN_MASK = 7,
  STACK_TOP_MIN = 0x20000000,
  STACK_TOP_MAX = 0x20082000,
};

const char *poweronSettingValue(const char *key) {
  return poweronSettingValueIn(
      (const char *)FLASH_READ_ADDR(POWERON_GLOBAL_SETTINGS_START), key);
}

poweron_tv_t poweronTvStandard(void) {
  return poweronTvStandardIn(
      (const char *)FLASH_READ_ADDR(POWERON_GLOBAL_SETTINGS_START));
}

poweron_reason_t poweronCheck(const char *appUuid) {
  gpio_init(SELECT_GPIO);
  gpio_set_dir(SELECT_GPIO, false);  // an input
  gpio_pull_down(SELECT_GPIO);
  busy_wait_us(SELECT_SETTLE_US);
  // The flag is taken whatever the answer: left set under SELECT, it would
  // send the next app launched back to Booster.
  const bool flagged =
      watchdog_hw->scratch[POWERON_FLAG_SCRATCH] == POWERON_FLAG_BOOSTER;
  if (flagged) {
    watchdog_hw->scratch[POWERON_FLAG_SCRATCH] = 0;
  }
  if (gpio_get(SELECT_GPIO)) {
    return POWERON_SELECT;
  }
  if (flagged) {
    return POWERON_FLAG;
  }
  const char *selected = poweronSettingValue("BOOT_FEATURE");
  if (selected == NULL) {
    return POWERON_NO_SETTINGS;
  }
  if (appUuid == NULL || strncmp(selected, appUuid, UUID_CHARS) != 0 ||
      selected[UUID_CHARS] != '\0') {
    return POWERON_NOT_SELECTED;
  }
  return POWERON_RUN_APP;
}

void poweronSetFlag(void) {
  watchdog_hw->scratch[POWERON_FLAG_SCRATCH] = POWERON_FLAG_BOOSTER;
}

#ifdef __arm__
// The last steps, with no stack: the stack limits and CONTROL cleared first
// (MSPLIM would fault the new stack, and Booster must start on the main
// stack, privileged), then MSP, interrupts on, the reset handler.
static void __attribute__((noreturn)) enterBooster(uint32_t stackTop,
                                                   uint32_t resetHandler) {
  __asm volatile(
      "movs r2, #0\n"
      "msr msplim, r2\n"
      "msr psplim, r2\n"
      "msr control, r2\n"
      "isb\n"
      "msr msp, %0\n"
      "cpsie i\n"
      "bx %1\n"
      :
      : "r"(stackTop), "r"(resetHandler)
      : "r2", "memory");
  __builtin_unreachable();
}
#endif

void poweronJumpToBooster(void) {
  const volatile uint32_t *vectors =
      (const volatile uint32_t *)FLASH_READ_ADDR(POWERON_BOOSTER_FLASH_START);
  const uint32_t stackTop = vectors[0];
  const uint32_t resetHandler = vectors[1];
  if (stackTop <= STACK_TOP_MIN || stackTop > STACK_TOP_MAX ||
      (stackTop & STACK_ALIGN_MASK) != 0 || (resetHandler & 1U) == 0 ||
      resetHandler < POWERON_BOOSTER_FLASH_START ||
      resetHandler >= POWERON_GLOBAL_SETTINGS_START) {
    return;
  }
#ifdef __arm__
  (void)save_and_disable_interrupts();
  for (uint32_t i = 0; i < sizeof(nvic_hw->icer) / sizeof(nvic_hw->icer[0]);
       i++) {
    nvic_hw->icer[i] = UINT32_MAX;
    nvic_hw->icpr[i] = UINT32_MAX;
  }
  systick_hw->csr = 0;
  m33_hw->icsr = M33_ICSR_PENDSTCLR_BITS | M33_ICSR_PENDSVCLR_BITS;
  m33_hw->vtor = POWERON_BOOSTER_FLASH_START;
  __dsb();
  __isb();
  enterBooster(stackTop, resetHandler);
#else
  poweronHostJump(stackTop, resetHandler);
#endif
}
