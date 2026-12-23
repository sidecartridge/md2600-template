/**
 * File: stray_byte.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: main.c with one fault in the capture's ROM, for the build that
 * must fail tests/emu/app_test.py: before a command's checksum the program
 * reads the go word with an index that crosses a page, `lda $FDFF,y`. The
 * 6507 reads $FDF4 first, and the board takes a byte nobody sent.
 */

#include <stdint.h>
#include <string.h>

#include "pico/stdlib.h"

#define FREE 0x700U  // $F700: free in the ROM

static void copyWithFault(uint8_t* rom, const uint8_t* from, size_t size) {
  static const uint8_t send[] = {0xDD, 0x00, 0xFD};          // cmp $FD00,x
  static const uint8_t call[] = {0x20, FREE & 0xFFU, 0xF7};  // jsr $F700
  static const uint8_t code[] = {
      0xA0, 0xF5,        // ldy #$F5
      0xB9, 0xFF, 0xFD,  // lda $FDFF,y
      0xDD, 0x00, 0xFD,  // cmp $FD00,x: the checksum
      0x60,              // rts
  };
  memcpy(rom, from, size);
  for (size_t at = FREE; at-- > 0;) {
    if (memcmp(rom + at, send, sizeof(send)) == 0) {
      memcpy(rom + at, call, sizeof(call));
      memcpy(rom + FREE, code, sizeof(code));
      return;
    }
  }
}

#define memcpy copyWithFault
#include "../rp/src/main.c"
