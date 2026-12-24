/**
 * File: banksdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The bank switching's demo (see banksdemo.h).
 */

#include "include/banksdemo.h"

#include <string.h>

#include "pico.h"

// The operand of the `lda #` each bank's band starts with (banksrom.asm).
#define COLOUR_OFFSET 0x002U
// The bands' colours move up one every this many frames.
#define STEP_FRAMES 8U

// Each standard's colours, from the top, as banksrom.asm has them. In SRAM,
// as the page work reads them: a plain const table would be in flash.
static const uint8_t __not_in_flash("banksdemo") hues[TV_STANDARDS][BANKS_F4_COUNT] =
    {[TV_PAL] = {0x28, 0x48, 0x68, 0x88, 0xC8, 0xD8, 0x98, 0x58},
     [TV_NTSC] = {0x18, 0x28, 0x48, 0x58, 0x78, 0x88, 0xA8, 0xC8}};

static RomemulEntry* served;
static const uint8_t* colours;
static uint32_t frames;

// The page work: core 1 runs it each time the program comes back to bank 0,
// at the end of the picture. In SRAM with all it reads, and it never blocks.
static void __no_inline_not_in_flash_func(moveBands)(void) {
  frames++;
  const uint32_t first = frames / STEP_FRAMES;
  for (uint32_t bank = 0; bank < BANKS_F4_COUNT; bank++) {
    served[(bank * ROMEMUL_ROM_SIZE) + COLOUR_OFFSET] =
        colours[(first + bank) % BANKS_F4_COUNT];
  }
}

bool banksdemo_start(RomemulEntry* rom, const uint8_t* image,
                     tv_standard_t standard) {
  memcpy(rom + ROMEMUL_ROM_SIZE, image + ROMEMUL_ROM_SIZE,
         BANKSDEMO_ROM_SIZE - ROMEMUL_ROM_SIZE);
  served = rom;
  colours = hues[standard];
  banks_setPageWork(moveBands);
  return banks_start(rom, &banksF4);
}
