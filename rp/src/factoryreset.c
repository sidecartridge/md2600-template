/**
 * File: factoryreset.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: See factoryreset.h.
 */

#include "include/factoryreset.h"

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "include/poweron.h"

#define FLASH_BASE 0x10000000U  // where the board maps the flash

void factoryreset_eraseSettings(void) {
  const uint32_t interrupts = save_and_disable_interrupts();
  flash_range_erase((uint32_t)POWERON_GLOBAL_SETTINGS_START - FLASH_BASE,
                    FLASH_SECTOR_SIZE);
  restore_interrupts(interrupts);
}
