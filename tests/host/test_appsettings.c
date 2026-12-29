// units: rp/src/appsettings.c rp/src/settings/settings.c
// defines: -fshort-enums -Wno-unused-parameter -DCURRENT_APP_UUID_KEY="\"44444444-4444-4444-8444-444444444444\""
// The app's settings: which sector is the app's, what a damaged one gives, and
// what a save writes, and where.
#include "test.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "include/appsettings.h"

#define FLASH 0x1000000U
#define LOOKUP 0xFF5000U
#define SECTORS 0xC00000U
#define SECTOR 4096U
#define OTHER "12345678-1234-4234-9234-123456789abc"

uint8_t host_flash[FLASH];
static uint32_t erased;
static uint32_t programmed;
static uint32_t lastErased;
static bool off;     // the interrupts
static bool broken;  // the flash does not take the write
static uint32_t now;

uint32_t time_us_32(void) { return now; }
uint32_t save_and_disable_interrupts(void) {
  off = true;
  return 7;
}
void restore_interrupts(uint32_t status) {
  CHECK_EQ(status, 7);
  off = false;
}
void flash_range_erase(uint32_t offset, size_t count) {
  CHECK(off);
  CHECK_EQ(count, SECTOR);
  memset(host_flash + offset, 0xFF, count);
  lastErased = offset;
  erased++;
  now += 56200;
}
void flash_range_program(uint32_t offset, const uint8_t* data, size_t count) {
  CHECK(off);
  CHECK_EQ(offset, lastErased);
  CHECK_EQ(count, SECTOR);
  if (!broken) memcpy(host_flash + offset, data, count);
  programmed++;
  now += 8000;
}

static const SettingsConfigEntry defaults[] = {
    {"COLOUR", SETTINGS_TYPE_STRING, "white"},
    {"LEVEL", SETTINGS_TYPE_INT, "1"},
    {"SOUND", SETTINGS_TYPE_BOOL, "true"},
    {"BEST", SETTINGS_TYPE_INT, "-20"},
};

static void entry(uint32_t place, const char* uuid, uint16_t sector) {
  uint8_t* const at = host_flash + LOOKUP + (place * 38U);
  memcpy(at, uuid, 36);
  at[36] = (uint8_t)sector;
  at[37] = (uint8_t)(sector >> 8U);
}

static bool start(void) { return appsettings_start(defaults, 3); }
static void areDefaults(void) {
  CHECK(strcmp(appsettings_text("COLOUR"), "white") == 0);
  CHECK_EQ(appsettings_int("LEVEL"), 1);
  CHECK(appsettings_bool("SOUND"));
}
// Every byte outside the app's sector is as before.
static uint8_t before[FLASH];
static void onlyIn(uint32_t sector) {
  const uint32_t at = SECTORS + (sector * SECTOR);
  CHECK(memcmp(before, host_flash, at) == 0);
  CHECK(memcmp(before + at + SECTOR, host_flash + at + SECTOR,
               FLASH - at - SECTOR) == 0);
}

int main(void) {
  // Before a start there is nothing, and nothing is written.
  CHECK(!appsettings_save());
  CHECK_EQ(appsettings_int("LEVEL"), 0);

  // No table, and one without the app: the defaults, and no write.
  memset(host_flash, 0xFF, FLASH);
  CHECK(!start());
  CHECK_EQ(vcsromAppSettings.sector, -1);
  areDefaults();
  CHECK(appsettings_putInt("LEVEL", 5));
  CHECK_EQ(appsettings_int("LEVEL"), 5);
  CHECK(!appsettings_save());
  entry(0, OTHER, 0);
  memset(host_flash + LOOKUP + 38, 0, 38);
  entry(2, CURRENT_APP_UUID_KEY, 9);  // after the table's end
  CHECK(!start());
  // The other app's settings, in the first sector, are not read for this one's.
  memset(host_flash + SECTORS, 0, SECTOR);
  strcpy((char*)host_flash + SECTORS, "MAGICVERSION");
  strcpy((char*)host_flash + SECTORS + 31, "305397761");
  strcpy((char*)host_flash + SECTORS + 127, "LEVEL");
  host_flash[SECTORS + 127 + 30] = 0;
  strcpy((char*)host_flash + SECTORS + 127 + 31, "8");
  CHECK(!start());
  areDefaults();
  CHECK(!appsettings_save());
  CHECK_EQ(erased + programmed, 0);

  // A sector that Booster does not have.
  entry(1, CURRENT_APP_UUID_KEY, 1013);
  CHECK(!start());
  CHECK_EQ(vcsromAppSettings.sector, -1);

  // The last one it has: a change, a save, and the same after a start.
  entry(1, CURRENT_APP_UUID_KEY, 1012);
  CHECK(start());
  CHECK_EQ(vcsromAppSettings.sector, 1012);
  CHECK_EQ(vcsromAppSettings.loaded, 0);
  areDefaults();
  CHECK(appsettings_putText("COLOUR", "gold"));
  CHECK(appsettings_putInt("LEVEL", -7));
  CHECK(appsettings_putBool("SOUND", false));
  CHECK(!appsettings_putInt("NOT_THERE", 1));
  CHECK(!appsettings_putText("COLOUR", NULL));
  memcpy(before, host_flash, FLASH);
  CHECK(appsettings_save());
  onlyIn(1012);
  CHECK_EQ(erased, 1);
  CHECK_EQ(programmed, 1);
  CHECK_EQ(vcsromAppSettings.writes, 1);
  CHECK_EQ(vcsromAppSettings.writeUs, 64200);
  CHECK(!off);
  CHECK(start());
  CHECK_EQ(vcsromAppSettings.loaded, 1);
  CHECK(strcmp(appsettings_text("COLOUR"), "gold") == 0);
  CHECK_EQ(appsettings_int("LEVEL"), -7);
  CHECK(!appsettings_bool("SOUND"));
  CHECK(strcmp(appsettings_text("NOT_THERE"), "") == 0);

  // A power cut in the save, after any of its pages but the last: the defaults,
  // never some of the new values. And the next save is a whole one.
  static uint8_t saved[SECTOR];
  uint8_t* const mine = host_flash + SECTORS + (1012U * SECTOR);
  memcpy(saved, mine, SECTOR);
  for (uint32_t page = 0; page < 16U; page++) {
    memcpy(mine, saved, SECTOR);
    memset(mine + (page * 256U), 0xFF, SECTOR - (page * 256U));
    CHECK(start());
    CHECK_EQ(vcsromAppSettings.loaded, 0);
    areDefaults();
  }
  CHECK(appsettings_save());
  CHECK(start());
  CHECK_EQ(vcsromAppSettings.loaded, 1);
  memcpy(mine, saved, SECTOR);
  CHECK(start());
  erased = 1;

  // Nothing new: nothing written. Changed and changed back: the same.
  CHECK(appsettings_save());
  CHECK(appsettings_putInt("LEVEL", 2));
  CHECK(appsettings_putInt("LEVEL", -7));
  CHECK(appsettings_save());
  CHECK_EQ(erased, 1);
  CHECK_EQ(vcsromAppSettings.same, 2);

  // A new setting at the end: its default, the others as they were.
  CHECK(appsettings_start(defaults, 4));
  CHECK_EQ(appsettings_int("LEVEL"), -7);
  CHECK_EQ(appsettings_int("BEST"), -20);

  // A flash that does not take it.
  CHECK(start());
  CHECK(appsettings_putInt("LEVEL", 3));
  broken = true;
  CHECK(!appsettings_save());
  CHECK_EQ(vcsromAppSettings.failed, 1);
  broken = false;
  // The sector is erased, as after a power cut: the defaults, and it saves.
  CHECK(start());
  CHECK_EQ(vcsromAppSettings.loaded, 0);
  areDefaults();
  CHECK(appsettings_save());
  CHECK(start());
  CHECK_EQ(vcsromAppSettings.loaded, 1);

  // A value with no end stays inside its own.
  uint8_t* const level = host_flash + SECTORS + (1012U * SECTOR) + (2U * 127U);
  CHECK(strcmp((char*)level, "LEVEL") == 0);
  memset(level + 31, '9', 96);
  CHECK(start());
  CHECK_EQ(strlen(appsettings_text("LEVEL")), 95);

  // More than fit are cut, not written past the sector.
  static SettingsConfigEntry many[40];
  for (uint32_t i = 0; i < 40U; i++) {
    many[i] = (SettingsConfigEntry){"K00", SETTINGS_TYPE_INT, "4"};
    many[i].key[1] = (char)('0' + (i / 10U));
    many[i].key[2] = (char)('0' + (i % 10U));
  }
  CHECK(appsettings_start(many, 40));
  CHECK_EQ(appsettings_int("K30"), 4);
  CHECK(strcmp(appsettings_text("K31"), "") == 0);
  CHECK(appsettings_save());
  onlyIn(1012);
  TEST_END();
}
