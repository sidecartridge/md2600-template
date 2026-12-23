/**
 * File: crossing_index.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: main.c with one fault in the input windows' ROM, for the build
 * that must fail tests/emu/app_test.py: it sends the joysticks with an index
 * that crosses a page, `cmp $FAFF,x`. With a stick held the 6507 reads the
 * fire buttons' window first, and the board takes a value nobody sent.
 */

#include <stdint.h>
#include <string.h>

#include "pico/stdlib.h"

#define FREE 0x600U  // $F600: free in the ROM

static void copyWithFault(uint8_t* rom, const uint8_t* from, size_t size) {
  static const uint8_t send[] = {0xDD, 0x00, 0xFB};          // cmp $FB00,x
  static const uint8_t call[] = {0x20, FREE & 0xFFU, 0xF6};  // jsr $F600
  static const uint8_t code[] = {
      0xE8,              // inx
      0xDD, 0xFF, 0xFA,  // cmp $FAFF,x: the joysticks
      0x60,              // rts
  };
  memcpy(rom, from, size);
  for (size_t at = 0; at < FREE; at++) {
    if (memcmp(rom + at, send, sizeof(send)) == 0) {
      memcpy(rom + at, call, sizeof(call));
      memcpy(rom + FREE, code, sizeof(code));
      return;
    }
  }
}

#define memcpy copyWithFault
#include "../rp/src/main.c"
