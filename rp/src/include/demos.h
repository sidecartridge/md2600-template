/**
 * File: demos.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's demos as data: one entry each, and main.c runs the
 * one the kept word names. A demo has the whole board to itself, core 1, the
 * PIO, the DMA and the SRAM, and never gives anything back: the way to the
 * next one is a reboot. The page: docs/menu.md.
 *
 * After md-framebuffer-template's rp/src/include/demo.h, whose demos are
 * started and stopped with no reboot.
 */

#ifndef DEMOS_H
#define DEMOS_H

#include <stdbool.h>
#include <stdint.h>

#include "banks.h"
#include "commands.h"
#include "romemul.h"
#include "tvsetting.h"

// The menu: what a power-on starts, and where SELECT goes from a demo.
#define DEMOS_MENU 0U
// The largest ROM: a banked one's banks, one after the other.
#define DEMOS_ROM_MAX (BANKS_F4_COUNT * ROMEMUL_ROM_SIZE)

typedef struct {
  const char* name;                  // in the menu's list: 30 characters
  const uint8_t* rom[TV_STANDARDS];  // each standard's build
  uint32_t banks;                    // of 4 KB: BANKS_F4_COUNT, or 1 (or none)
  bool sends;  // the ROM sends commands or inputs, and keeps their pages free
  // Any of these may be NULL.
  // Once, with bank 0 of `image` served from `rom` and before the 6507's first
  // hotspot. False when it could not: the app blinks error 3.
  bool (*start)(RomemulEntry* rom, const uint8_t* image,
                tv_standard_t standard);
  // When frame_poll() says that a frame has begun (frame.h).
  void (*frame)(RomemulEntry* rom, tv_standard_t standard);
  // On every turn of the main loop. It takes less than FRAME_LATE_US, unless
  // core 1 keeps the screen by itself (docs/microsd.md).
  void (*poll)(void);
  // A command of the demo's own, sent by a ROM that `sends` (commands.h).
  CommandHandler command;
} Demo;

// demos.c's table: the menu first, then the list in its order.
extern const Demo demos[];
extern const uint32_t demosCount;

// The demo left for this one, or DEMOS_MENU. main.c's.
extern volatile uint32_t vcsromCameFrom;

// Leave for the demo `number`: the main loop hands the console over and
// reboots. When the hand-over does not come, nothing changes. main.c's. To go
// one level up, as SELECT does: vcsromSelectAsk = SELECT_ASK_UP (select.h).
void demos_goTo(uint32_t number);

#endif  // DEMOS_H
