/**
 * File: written_hotspot.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: main.c with one fault in the bank switching's ROM, for the
 * build that must fail tests/emu/app_test.py: bank 0 switches to bank 1 with a
 * write, `sta $FFF5`, in place of the read, `bit $FFF5`. The board drives the
 * bus at that address, and so does the 6507.
 */

#include <stdint.h>
#include <string.h>

#include "pico/stdlib.h"

#define BANKS_DEMO 4U  // its number in demos.c

extern volatile uint32_t vcsromChoice;

static void copyWithFault(uint8_t* rom, const uint8_t* from, size_t size) {
  static const uint8_t hop[] = {0x2C, 0xF5, 0xFF};  // bit $FFF5
  memcpy(rom, from, size);
  if (vcsromChoice != BANKS_DEMO) return;  // the menu is banked too
  for (size_t at = 0; at + sizeof(hop) <= size; at++) {
    if (memcmp(rom + at, hop, sizeof(hop)) == 0) rom[at] = 0x8D;  // sta
  }
}

#define memcpy copyWithFault
#include "../rp/src/main.c"
