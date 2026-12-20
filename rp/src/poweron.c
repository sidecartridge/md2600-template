/**
 * File: poweron.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The power-on check and the jump to Booster (see poweron.h).
 *
 * From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
 * bringup/src/poweron.c at commit 30b38b0, unchanged.
 */

#include "include/poweron.h"

#include <string.h>

#include "hardware/gpio.h"
#include "hardware/structs/m33.h"
#include "hardware/structs/nvic.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/watchdog.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

enum {
  SELECT_SETTLE_US = 10,  // the pull-down against the pad's capacitance
  ENTRY_BYTES = 127,      // a settings entry: key, type, value
  KEY_BYTES = 30,
  TYPE_BYTES = 1,
  VALUE_BYTES = 96,
  MAX_ENTRIES = 32,
  UUID_CHARS = 36,
  STACK_ALIGN_MASK = 7,
  ERASED_BYTE = 0xFF,  // flash with nothing written
  STACK_TOP_MIN = 0x20000000,
  STACK_TOP_MAX = 0x20082000,
};

// MAGICVERSION, as Booster's settings library writes it: magic 0x1234,
// version 1, as decimal text.
#define POWERON_SETTINGS_MAGIC "305397761"

static const char *settingsValue(const char *key) {
  const char *sector = (const char *)POWERON_GLOBAL_SETTINGS_START;
  if (strncmp(sector, "MAGICVERSION", KEY_BYTES) != 0 ||
      strncmp(sector + KEY_BYTES + TYPE_BYTES, POWERON_SETTINGS_MAGIC,
              VALUE_BYTES) != 0) {
    return NULL;
  }
  for (uint32_t i = 1; i < MAX_ENTRIES; i++) {
    const char *entry = sector + (i * ENTRY_BYTES);
    if (entry[0] == '\0' || (uint8_t)entry[0] == ERASED_BYTE) {
      return NULL;
    }
    if (strncmp(entry, key, KEY_BYTES) == 0) {
      return entry + KEY_BYTES + TYPE_BYTES;
    }
  }
  return NULL;
}

poweron_reason_t poweronCheck(const char *appUuid) {
  gpio_init(SELECT_GPIO);
  gpio_set_dir(SELECT_GPIO, false);  // an input
  gpio_pull_down(SELECT_GPIO);
  busy_wait_us(SELECT_SETTLE_US);
  if (gpio_get(SELECT_GPIO)) {
    return POWERON_SELECT;
  }
  if (watchdog_hw->scratch[POWERON_FLAG_SCRATCH] == POWERON_FLAG_BOOSTER) {
    watchdog_hw->scratch[POWERON_FLAG_SCRATCH] = 0;
    return POWERON_FLAG;
  }
  const char *selected = settingsValue("BOOT_FEATURE");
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

void poweronJumpToBooster(void) {
  const volatile uint32_t *vectors =
      (const volatile uint32_t *)POWERON_BOOSTER_FLASH_START;
  const uint32_t stackTop = vectors[0];
  const uint32_t resetHandler = vectors[1];
  if (stackTop <= STACK_TOP_MIN || stackTop > STACK_TOP_MAX ||
      (stackTop & STACK_ALIGN_MASK) != 0 || (resetHandler & 1U) == 0 ||
      resetHandler < POWERON_BOOSTER_FLASH_START ||
      resetHandler >= POWERON_GLOBAL_SETTINGS_START) {
    return;
  }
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
}
