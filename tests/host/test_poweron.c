// units:
// The power-on check: what runs, the app or Booster, from SELECT, the "go to
// Booster" flag and the settings. SELECT held comes first, whatever the rest
// says; and the flag is good for one start only, also when SELECT is held.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hardware/structs/watchdog.h"
#include "test.h"

#define SECTOR 4096
static char sector[SECTOR];
sim_watchdog_t sim_watchdog;
// The flash as poweron.c reads it: only the settings' sector is there.
#define XIP_BASE \
  ((uintptr_t)sector - (POWERON_GLOBAL_SETTINGS_START - FLASH_START))
#include "../../rp/src/poweron.c"

#define APP "44444444-4444-4444-8444-444444444444"
#define OTHER_VALUE 0x12345678U  // the register used for something else

static bool selectHeld;
static bool pulledDown;
static bool settled;

bool gpio_get(uint32_t pin) {
  CHECK_EQ(pin, SELECT_GPIO);
  CHECK(pulledDown && settled);  // before that, the level means nothing
  return selectHeld;
}
void gpio_init(uint32_t pin) { CHECK_EQ(pin, SELECT_GPIO); }
void gpio_set_dir(uint32_t pin, bool out) { CHECK(pin == SELECT_GPIO && !out); }
void gpio_pull_down(uint32_t pin) { pulledDown = pin == SELECT_GPIO; }
void busy_wait_us(uint64_t us) { settled = us >= SELECT_SETTLE_US; }
void poweronHostJump(uint32_t stackTop, uint32_t resetHandler) {
  (void)stackTop;
  (void)resetHandler;
}

static void entry(int i, const char* key, const char* value) {
  char* at = sector + i * POWERON_SETTINGS_ENTRY_BYTES;
  memset(at, 0, POWERON_SETTINGS_ENTRY_BYTES);
  strcpy(at, key);
  strcpy(at + POWERON_SETTINGS_KEY_BYTES + POWERON_SETTINGS_TYPE_BYTES, value);
}

static poweron_reason_t start(bool held) {
  selectHeld = held;
  pulledDown = settled = false;
  return poweronCheck(APP);
}

int main(void) {
  uint32_t* flag = &sim_watchdog.scratch[POWERON_FLAG_SCRATCH];

  // No settings: Booster, by SELECT when it is held.
  memset(sector, POWERON_SETTINGS_ERASED_BYTE, SECTOR);
  CHECK_EQ(start(false), POWERON_NO_SETTINGS);
  CHECK_EQ(start(true), POWERON_SELECT);

  entry(0, "MAGICVERSION", POWERON_SETTINGS_MAGIC);
  entry(1, "BOOT_FEATURE", APP);
  CHECK_EQ(start(false), POWERON_RUN_APP);
  CHECK_EQ(start(true), POWERON_SELECT);

  // The way back: Booster once, then the app.
  poweronSetFlag();
  CHECK_EQ(start(false), POWERON_FLAG);
  CHECK_EQ(start(false), POWERON_RUN_APP);

  // The same with SELECT down at that start: the app next time, not Booster.
  poweronSetFlag();
  CHECK_EQ(start(true), POWERON_SELECT);
  CHECK_EQ(*flag, 0);
  CHECK_EQ(start(false), POWERON_RUN_APP);

  // Any other value in the register is somebody else's.
  *flag = OTHER_VALUE;
  CHECK_EQ(start(true), POWERON_SELECT);
  CHECK_EQ(start(false), POWERON_RUN_APP);
  CHECK_EQ(*flag, OTHER_VALUE);

  // Another app chosen, or one whose UUID only starts like this one's.
  entry(1, "BOOT_FEATURE", "BOOSTER");
  CHECK_EQ(start(false), POWERON_NOT_SELECTED);
  entry(1, "BOOT_FEATURE", APP "0");
  CHECK_EQ(start(false), POWERON_NOT_SELECTED);
  TEST_END();
}
