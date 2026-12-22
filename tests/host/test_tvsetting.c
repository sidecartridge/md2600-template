// units: rp/src/tvsetting.c
//
// The console's standard as the app takes it: Booster's reader of the global
// settings (poweron.h's SDK-free poweronSettingValueIn and poweronTvStandardIn,
// fed a sector here) and the app's choice from its answer (tvsetting.c).
#include <stdint.h>
#include <string.h>

#include "include/poweron.h"
#include "include/tvsetting.h"
#include "test.h"

#define SECTOR 4096
#define ENTRY 127
#define KEY 30

static char sector[SECTOR];

static void entry(int i, const char* key, const char* value) {
  memset(sector + i * ENTRY, 0, ENTRY);
  strncpy(sector + i * ENTRY, key, KEY);
  sector[i * ENTRY + KEY] = 2;  // the type byte: a string
  strncpy(sector + i * ENTRY + KEY + 1, value, 96);
}

static tv_standard_t served(void) {
  return tvsetting_standard(poweronTvStandardIn(sector));
}

int main(void) {
  // Erased flash: no settings, PAL.
  memset(sector, 0xFF, SECTOR);
  CHECK_EQ(poweronTvStandardIn(sector), POWERON_TV_UNKNOWN);
  CHECK_EQ(served(), TV_PAL);

  // Booster's layout: MAGICVERSION first, then the entries.
  entry(0, "MAGICVERSION", "305397761");
  entry(1, "BOOT_FEATURE", "44444444-4444-4444-8444-444444444444");
  CHECK_EQ(poweronTvStandardIn(sector), POWERON_TV_UNKNOWN);  // not there
  CHECK_EQ(served(), TV_PAL);

  entry(2, "TV_STANDARD", "NTSC");
  CHECK_EQ(served(), TV_NTSC);
  entry(2, "TV_STANDARD", "PAL");
  CHECK_EQ(served(), TV_PAL);
  entry(2, "TV_STANDARD", "");  // not measured: PAL
  CHECK_EQ(served(), TV_PAL);
  entry(2, "TV_STANDARD", "SECAM");  // unknown: PAL
  CHECK_EQ(served(), TV_PAL);

  // The sector as a board holds it: after the last key, entries of random
  // bytes, neither erased nor zero. The scan passes over them to entry 31.
  uint32_t seed = 12345;
  for (int i = 3 * ENTRY; i < SECTOR; i++) {
    seed = seed * 1103515245u + 12345u;
    sector[i] = (char)(seed >> 16);
  }
  for (int i = 3; i < 32; i++) {
    if (sector[i * ENTRY] == '\0' || (unsigned char)sector[i * ENTRY] == 0xFF)
      sector[i * ENTRY] = 0x1B;
  }
  CHECK(strcmp(poweronSettingValueIn(sector, "BOOT_FEATURE"),
               "44444444-4444-4444-8444-444444444444") == 0);
  CHECK_EQ(served(), TV_PAL);  // entry 2 still says SECAM
  entry(2, "TV_STANDARD", "NTSC");
  CHECK_EQ(served(), TV_NTSC);
  entry(2, "WIFI_SSID", "net");  // no TV_STANDARD before the random entries
  CHECK(poweronSettingValueIn(sector, "TV_STANDARD") == NULL);

  // A wrong magic: no settings at all.
  entry(0, "MAGICVERSION", "1");
  CHECK(poweronSettingValueIn(sector, "BOOT_FEATURE") == NULL);
  CHECK_EQ(served(), TV_PAL);

  // The figures.
  CHECK_EQ(tvFigures[TV_PAL].lines, 312);
  CHECK_EQ(tvFigures[TV_NTSC].lines, 262);
  TEST_END();
}
