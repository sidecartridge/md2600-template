// units: rp/src/settings/settings.c
// defines: -fshort-enums -Wno-unused-parameter
// From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
// tests/host/test_settings.c at commit 685e6f5. Changed: where the library is, and the
// interrupts, which are the test's here.
/* settings.c: the sector it writes. An entry is 127 bytes, as on the board
 * (short enums), and nothing but zeros follows the last one: no leftovers of
 * the heap, and a reader finds the end of the list. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "settings/settings.h"
#include "test.h"

enum { SECTOR = SETTINGS_FLASH_PAGE_SIZE, MAGIC = 0x1234, VERSION = 1 };

uint8_t host_flash[SECTOR];

uint32_t save_and_disable_interrupts(void) { return 0; }
void restore_interrupts(uint32_t status) { (void)status; }

void flash_range_erase(uint32_t offset, size_t count) {
  memset(host_flash + offset, 0xFF, count);
}

void flash_range_program(uint32_t offset, const uint8_t *data, size_t count) {
  memcpy(host_flash + offset, data, count);
}

/* Every new allocation is filled with 0xBE, so an uncleared one shows. */
const char *__asan_default_options(void);
const char *__asan_default_options(void) {
  return "max_malloc_fill_size=65536:malloc_fill_byte=190";
}

static const SettingsConfigEntry defaults[] = {
    {"BOOT_FEATURE", SETTINGS_TYPE_STRING, "FABRIC"},
    {"WIFI_SSID", SETTINGS_TYPE_STRING, ""},
    {"TV_STANDARD", SETTINGS_TYPE_STRING, ""},
};

static int init(SettingsContext *ctx, uint16_t entries) {
  return settings_init(ctx, defaults, entries, 0, SECTOR, MAGIC, VERSION);
}

/* The sector's bytes after `entries` entries that are not zero. */
static int leftovers(size_t entries) {
  int found = 0;
  for (size_t i = entries * sizeof(SettingsConfigEntry); i < SECTOR; i++) {
    found += host_flash[i] != 0;
  }
  return found;
}

int main(void) {
  SettingsContext ctx;
  CHECK_EQ(sizeof(SettingsConfigEntry), 127);

  /* A first save, on erased flash: MAGICVERSION and three settings. */
  memset(host_flash, 0xFF, SECTOR);
  CHECK_EQ(init(&ctx, 3), -1);  // nothing stored: the defaults
  CHECK_EQ(settings_put_string(&ctx, "BOOT_FEATURE", "BOOSTER"), 0);
  CHECK_EQ(settings_save(&ctx, true), 0);
  CHECK_EQ(leftovers(4), 0);
  settings_deinit(&ctx);

  /* A sector written before the buffer was cleared, by a list one setting
   * shorter: it loads, the new setting has its default, and the next save
   * cleans it. */
  memset(host_flash + (3 * sizeof(SettingsConfigEntry)), 0xBE,
         SECTOR - (3 * sizeof(SettingsConfigEntry)));
  CHECK_EQ(init(&ctx, 3), 4);
  CHECK(strcmp(settings_find_entry(&ctx, "BOOT_FEATURE")->value, "BOOSTER") ==
        0);
  CHECK(strcmp(settings_find_entry(&ctx, "TV_STANDARD")->value, "") == 0);
  CHECK_EQ(settings_save(&ctx, true), 0);
  CHECK_EQ(leftovers(4), 0);
  settings_deinit(&ctx);

  TEST_END();
}
