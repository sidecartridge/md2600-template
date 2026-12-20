/**
 * File: poweron.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: What the image at 0x10000000 (an app, or the placeholder)
 * does first thing in main(), before it serves: decide whether Booster runs
 * instead, and jump to it.
 *
 * The 16 MB map puts the app slot at 0x10000000 and Booster at 0x10800000
 * (booster/src/linker/): the boot ROM starts the app at every power-on, and
 * the app hands over to Booster when it is asked to, in this order:
 *
 * 1. SELECT held (the board header's SELECT_GPIO, its pull-down's state read
 *    after the pad settles): the user's way to Booster, whatever is selected;
 * 2. the "go to Booster" flag in WATCHDOG SCRATCH1: an app's way back to
 *    Booster through a watchdog reboot (the reboot keeps it, a power-on
 *    clears it; the check clears it too);
 * 3. the global settings' BOOT_FEATURE is not this app's UUID (or the
 *    settings are not there): Booster selects an app by writing its UUID.
 *
 * The settings are read in place from flash, with no allocation: Booster's
 * settings library lays the 4 KB sector out as 127-byte entries (a 30-byte
 * key, a 1-byte type, a 96-byte value as text), the first MAGICVERSION.
 *
 * From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
 * bringup/src/include/poweron.h at commit 30b38b0, unchanged.
 */

#ifndef POWERON_H
#define POWERON_H

#include <stdbool.h>
#include <stdint.h>

enum {
  // The map's addresses an app reads (booster/src/linker/).
  POWERON_BOOSTER_FLASH_START = 0x10800000,
  POWERON_GLOBAL_SETTINGS_START = 0x10FFF000,
  // The flag (WATCHDOG SCRATCH1) an app sets before its watchdog reboot when
  // the user asks for Booster.
  POWERON_FLAG_SCRATCH = 1,
  POWERON_FLAG_BOOSTER = 0x4B057E12,
};

// Why Booster runs instead (poweronCheck).
typedef enum {
  POWERON_RUN_APP = 0,       // none of the reasons: the app runs
  POWERON_SELECT = 1,        // SELECT held
  POWERON_FLAG = 2,          // the flag set
  POWERON_NO_SETTINGS = 3,   // no global settings, or no BOOT_FEATURE
  POWERON_NOT_SELECTED = 4,  // BOOT_FEATURE is another app's (or Booster's)
} poweron_reason_t;

// The checks, in their order. appUuid is this app's UUID (36 characters);
// NULL for the placeholder, which is never the selected app. Clears the
// flag when it finds it.
poweron_reason_t poweronCheck(const char *appUuid);

// Set the flag: the next boot goes to Booster (an app's way back, before its
// watchdog reboot).
void poweronSetFlag(void);

// Enter Booster at POWERON_BOOSTER_FLASH_START: interrupts off, every NVIC
// interrupt disabled and cleared, SysTick off, VTOR, the stack limits and
// CONTROL cleared, MSP and the reset handler from Booster's vector table,
// interrupts on again (as after a reset). Returns only when Booster's vector
// table is not valid (no Booster flashed).
void poweronJumpToBooster(void);

#endif  // POWERON_H
