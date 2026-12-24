/**
 * File: slow_page_work.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: banksdemo.c with a page work that takes 9 ms, for the build
 * that must fail tests/emu/app_test.py: the program gives it 7.4 ms on PAL and
 * 6 on NTSC, and core 1 is not back at the hotspots when the 6507 switches.
 */

#include "include/banks.h"
#include "pico/stdlib.h"

static void moveBands(void);
static void slowWork(void) {
  moveBands();
  busy_wait_us_32(9000);
}

#define banks_setPageWork(work) banks_setPageWork(slowWork)
#include "../rp/src/banksdemo.c"
