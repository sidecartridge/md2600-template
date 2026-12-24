/**
 * File: banksdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The bank switching's demo, the board's side: a ROM of 8 banks
 * (banksrom.asm, F4) switched by core 1, and a page work that rewrites a byte
 * of each bank's code once a frame. The page: docs/bank-switching.md.
 */

#ifndef BANKSDEMO_H
#define BANKSDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "banks.h"
#include "romemul.h"
#include "tvsetting.h"

#define BANKSDEMO_ROM_SIZE (BANKS_F4_COUNT * ROMEMUL_ROM_SIZE)

// With bank 0 of `image` already served from `rom`: copy the other banks and
// start the switching, before the 6507's first hotspot. It takes core 1.
// False when the switching did not start.
bool banksdemo_start(RomemulEntry* rom, const uint8_t* image,
                     tv_standard_t standard);

#endif  // BANKSDEMO_H
