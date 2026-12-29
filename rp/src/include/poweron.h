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
 * key, a 1-byte type, a 96-byte value as text), the first MAGICVERSION. An app
 * reads any of them the same way (poweronSettingValue), and the console's TV
 * standard, which Booster measures or the user forces in Booster's web pages,
 * before it serves (poweronTvStandard). It
 * never writes them: Booster's library rewrites the whole sector with the
 * list it was built with, and drops the keys that list does not have.
 *
 * From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
 * bringup/src/include/poweron.h at commit 57a72d8, unchanged.
 */

#ifndef POWERON_H
#define POWERON_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum {
  // The map's addresses an app reads (booster/src/linker/).
  POWERON_BOOSTER_FLASH_START = 0x10800000,
  POWERON_GLOBAL_SETTINGS_START = 0x10FFF000,
  // The flag (WATCHDOG SCRATCH1) an app sets before its watchdog reboot when
  // the user asks for Booster.
  POWERON_FLAG_SCRATCH = 1,
  POWERON_FLAG_BOOSTER = 0x4B057E12,
  // The global settings as Booster's settings library lays them out: entries
  // of a key, a type and a value as text, MAGICVERSION first; the first empty
  // or erased key ends them.
  POWERON_SETTINGS_KEY_BYTES = 30,
  POWERON_SETTINGS_TYPE_BYTES = 1,
  POWERON_SETTINGS_VALUE_BYTES = 96,
  POWERON_SETTINGS_ENTRY_BYTES = 127,
  POWERON_SETTINGS_MAX_ENTRIES = 32,
  POWERON_SETTINGS_ERASED_BYTE = 0xFF,  // flash with nothing written
};

// MAGICVERSION, as Booster's settings library writes it: magic 0x1234,
// version 1, as decimal text.
#define POWERON_SETTINGS_MAGIC "305397761"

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

// The TV standard to serve, as Booster keeps it (poweronTvStandard).
typedef enum {
  POWERON_TV_UNKNOWN = 0,  // not measured, or no settings: serve PAL
  POWERON_TV_PAL = 1,
  POWERON_TV_NTSC = 2,
} poweron_tv_t;

// The value of a global setting, read in place from flash: its text (ended by
// a zero byte within POWERON_SETTINGS_VALUE_BYTES), or NULL when there are no
// settings or no such key.
const char *poweronSettingValue(const char *key);

// The TV standard to serve: the global setting TV_STANDARD, "PAL" or "NTSC".
// An app with a picture for each serves NTSC's on POWERON_TV_NTSC and PAL's
// otherwise. It is the one the user forces in Booster's web pages, or else the
// console's as Booster last measured it: an app the board starts at power-on
// runs before Booster could see the console it is in now. POWERON_TV_UNKNOWN
// with neither (after a factory reset until Booster has run in a console, or
// from a Booster that did not measure).
poweron_tv_t poweronTvStandard(void);

// The two above on a sector at `sector`: what they read, SDK-free (the host
// tests feed them a sector).
static inline const char *poweronSettingValueIn(const char *sector,
                                                const char *key) {
  if (strncmp(sector, "MAGICVERSION", POWERON_SETTINGS_KEY_BYTES) != 0 ||
      strncmp(sector + POWERON_SETTINGS_KEY_BYTES + POWERON_SETTINGS_TYPE_BYTES,
              POWERON_SETTINGS_MAGIC, POWERON_SETTINGS_VALUE_BYTES) != 0) {
    return NULL;
  }
  for (uint32_t i = 1; i < POWERON_SETTINGS_MAX_ENTRIES; i++) {
    const char *entry = sector + (i * POWERON_SETTINGS_ENTRY_BYTES);
    if (entry[0] == '\0' || (uint8_t)entry[0] == POWERON_SETTINGS_ERASED_BYTE) {
      return NULL;
    }
    if (strncmp(entry, key, POWERON_SETTINGS_KEY_BYTES) == 0) {
      return entry + POWERON_SETTINGS_KEY_BYTES + POWERON_SETTINGS_TYPE_BYTES;
    }
  }
  return NULL;
}

static inline poweron_tv_t poweronTvStandardIn(const char *sector) {
  const char *value = poweronSettingValueIn(sector, "TV_STANDARD");
  if (value == NULL) {
    return POWERON_TV_UNKNOWN;
  }
  if (strncmp(value, "NTSC", POWERON_SETTINGS_VALUE_BYTES) == 0) {
    return POWERON_TV_NTSC;
  }
  if (strncmp(value, "PAL", POWERON_SETTINGS_VALUE_BYTES) == 0) {
    return POWERON_TV_PAL;
  }
  return POWERON_TV_UNKNOWN;
}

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
