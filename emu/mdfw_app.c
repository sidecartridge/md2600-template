/**
 * File: mdfw_app.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app as a .mdfw (mdfw.ini): its own main() runs, with a
 * stand-in for each function of the sources that only work on the real pins.
 *
 * Started from emuMD2600 (github.com/sidecartridge/emuMD2600)
 * examples/hello/emu/mdfw_app.c and tests/md2600-template/glue.c at v1.0.0,
 * GPL-3.0-or-later.
 */

#include "mdfw.h"

#include "include/benchtest.h"
#include "include/handover.h"
#include "include/romemul.h"
#include "pico/stdlib.h"

extern int main(void);
static void run(void) { main(); }

const mdfw_app_t mdfw_app = {
    .name = MDFW_NAME, .version = MDFW_VERSION, .main = run};

// benchtest.c drives and times the pins.
void bench_poll(const RomemulEntry* rom) { (void)rom; }

// handover.c's reads the pins in a loop, which emuMD2600 does not run: its code
// is checked by tests/host/test_handover.c, and on the board. Here a watcher of
// the engine's model sees the same read. The model has three watchers and the
// board's wait takes none: with all three in use the run ends, and says why.
bool handover_waitTrigger(uint32_t waitUs) {
  static int watch = -1;
  if (watch < 0) watch = romemul_watchStart(HANDOVER_TRIGGER_ADDR);
  if (watch < 0) {
    panic("emu/mdfw_app.c: the hand-over's stand-in needs a watcher, and the "
          "app uses the three that emuMD2600 has");
  }
  (void)romemul_watchTake(watch);
  const uint32_t start = time_us_32();
  while (time_us_32() - start < waitUs) {
    if (romemul_watchTake(watch) != 0) return true;
  }
  return false;
}
