/**
 * File: appsettings.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's own settings (see appsettings.h).
 */

#include "include/appsettings.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/flash.h"
#include "pico/stdlib.h"

// Booster's flash map (its docs/boot.md), from the start of the flash.
#define SECTORS_OFFSET 0xC00000U
#define SECTORS 1013U
#define LOOKUP_OFFSET 0xFF5000U
#define LOOKUP_BYTES 0xA000U
// An entry of the lookup table: an app's UUID as text, and its sector's number.
#define UUID_CHARS 36U
#define ENTRY_BYTES (UUID_CHARS + 2U)

#define SECTOR_BYTES 4096U
#define MAGIC 0x1234U  // the Atari ST's apps' too
#define DECIMAL 10

// What the settings never use at the sector's end. A save writes it with zeros,
// and last of all: after a power cut in the middle it is still erased.
#define TAIL_OFFSET (sizeof(SettingsConfigEntry) * (APPSETTINGS_MAX + 1U))

static_assert(TAIL_OFFSET < SECTOR_BYTES,
              "the settings do not fit in a sector");

volatile AppSettings vcsromAppSettings = {.sector = -1};

static SettingsContext context;

static const uint8_t* flashAt(uint32_t offset) {
  return (const uint8_t*)(XIP_BASE + offset);
}

// The app's sector, or -1. Booster ends the table with a zero, and erased flash
// ends it too.
static int32_t findSector(void) {
  const uint8_t* entry = flashAt(LOOKUP_OFFSET);
  const uint8_t* const end = entry + LOOKUP_BYTES;
  for (; entry + ENTRY_BYTES <= end && isxdigit(entry[0]) != 0;
       entry += ENTRY_BYTES) {
    if (memcmp(entry, CURRENT_APP_UUID_KEY, UUID_CHARS) == 0) {
      const uint32_t sector =
          entry[UUID_CHARS] | ((uint32_t)entry[UUID_CHARS + 1U] << 8U);
      return sector < SECTORS ? (int32_t)sector : -1;
    }
  }
  return -1;
}

// Whether the last save in the sector got to its end.
static bool whole(uint32_t offset) {
  const uint8_t* const sector = flashAt(offset);
  for (uint32_t i = TAIL_OFFSET; i < SECTOR_BYTES; i++) {
    if (sector[i] != 0) return false;
  }
  return true;
}

bool appsettings_start(const SettingsConfigEntry* defaults, uint32_t count) {
  if (context.configData.entries != NULL) (void)settings_deinit(&context);
  if (count > APPSETTINGS_MAX) count = APPSETTINGS_MAX;
  const int32_t sector = findSector();
  const uint32_t offset =
      SECTORS_OFFSET + ((sector < 0 ? 0U : (uint32_t)sector) * SECTOR_BYTES);
  // With no sector, or half a save in it, the library still wants something to
  // read: Booster's table, which is no settings, so the defaults load.
  const bool readable = sector >= 0 && whole(offset);
  const int loaded = settings_init(
      &context, defaults, (uint16_t)count, readable ? offset : LOOKUP_OFFSET,
      SECTOR_BYTES, MAGIC, (uint16_t)APPSETTINGS_VERSION);
  context.flashSettingsOffset = offset;  // where a save goes
  // A value from a damaged sector may have no end.
  for (size_t i = 0; i < context.configData.count; i++) {
    context.configData.entries[i].value[SETTINGS_MAX_VALUE_LENGTH - 1] = '\0';
  }
  vcsromAppSettings =
      (AppSettings){.sector = sector, .loaded = loaded > 0 ? 1U : 0U};
  return sector >= 0;
}

const char* appsettings_text(const char* key) {
  const SettingsConfigEntry* const entry = settings_find_entry(&context, key);
  return entry != NULL ? entry->value : "";
}

int appsettings_int(const char* key) {
  return (int)strtol(appsettings_text(key), NULL, DECIMAL);
}

bool appsettings_bool(const char* key) {
  return strcmp(appsettings_text(key), "true") == 0;
}

bool appsettings_putInt(const char* key, int value) {
  return settings_put_integer(&context, key, value) == 0;
}

bool appsettings_putBool(const char* key, bool value) {
  return settings_put_bool(&context, key, value) == 0;
}

bool appsettings_putText(const char* key, const char* value) {
  return settings_put_string(&context, key, value) == 0;
}

// Whether the sector has what the list says.
static bool stored(void) {
  return memcmp(flashAt(context.flashSettingsOffset),
                context.configData.entries, SECTOR_BYTES) == 0;
}

bool appsettings_save(void) {
  if (vcsromAppSettings.sector < 0) return false;
  if (stored()) {
    vcsromAppSettings.same++;
    return true;
  }
  const uint32_t start = time_us_32();
  const bool saved = settings_save(&context, true) == 0 && stored();
  vcsromAppSettings.writeUs = time_us_32() - start;
  vcsromAppSettings.writes++;
  if (!saved) vcsromAppSettings.failed++;
  return saved;
}
