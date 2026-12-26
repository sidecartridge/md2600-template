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
#include "include/romemul.h"

extern int main(void);
static void run(void) { main(); }

const mdfw_app_t mdfw_app = {
    .name = MDFW_NAME, .version = MDFW_VERSION, .main = run};

// benchtest.c drives and times the pins.
void bench_poll(const RomemulEntry* rom) { (void)rom; }
void bench_setChannel(bool enabled) { (void)enabled; }
void bench_setBanks(uint32_t count) { (void)count; }
