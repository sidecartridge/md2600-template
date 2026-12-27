/**
 * File: late_page.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: textpagedemo.c with one fault, for the build that must fail
 * tests/emu/app_test.py: each page is written 8 ms after its frame began, when
 * the 6507 runs the one before.
 */

#include "include/textpage.h"
#include "pico/stdlib.h"

#define LATE_US 8000U

static bool writeLate(RomemulEntry* rom, const TextPage* page) {
  busy_wait_us_32(LATE_US);
  return textpage_write(rom, page);
}
#define textpage_write(rom, page) writeLate(rom, page)
#include "../rp/src/textpagedemo.c"
