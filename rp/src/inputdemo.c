/**
 * File: inputdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The input windows' demo (see inputdemo.h).
 */

#include "include/inputdemo.h"

#include <stdint.h>

#include "include/input.h"

#if !defined(VCSROM_INPUT) || (VCSROM_INPUT == 0)
#error "VCSROM_INPUT=1 is needed: without it the capture ignores the windows"
#endif

// Where the program reads the colours, a band each: inputrom.asm's
// BOARD_COLOURS, $F700.
#define COLOURS_OFFSET 0x700U
#define BANDS 15U
#define COLOUR_OFF 0x02U
#define NOTHING_HELD 0xFFU
// A set older than this is not the player's any more: the 6507 stopped
// sending. Every frame sends one, and it is used at the next frame's mark.
#define STALE_FRAMES 2U

// A band: the value and the bit of it that lights it when it reads 0.
typedef struct {
  uint8_t value;
  uint8_t bit;
} Band;

// Three groups of five, from the top.
#define GROUP_BANDS 5U
#define GROUPS (BANDS / GROUP_BANDS)
static const Band bands[BANDS] = {
    // Player 0: right, left, down, up, fire.
    {INPUT_SWCHA, 7},
    {INPUT_SWCHA, 6},
    {INPUT_SWCHA, 5},
    {INPUT_SWCHA, 4},
    {INPUT_FIRE, 7},
    // Player 1: the same.
    {INPUT_SWCHA, 3},
    {INPUT_SWCHA, 2},
    {INPUT_SWCHA, 1},
    {INPUT_SWCHA, 0},
    {INPUT_FIRE, 6},
    // The console: RESET, SELECT, black and white, left and right difficulty
    // B.
    {INPUT_SWCHB, 0},
    {INPUT_SWCHB, 1},
    {INPUT_SWCHB, 3},
    {INPUT_SWCHB, 6},
    {INPUT_SWCHB, 7},
};
// Red, blue and green in each standard's palette.
static const uint8_t lit[TV_STANDARDS][GROUPS] = {
    [TV_PAL] = {0x66, 0xD6, 0x56}, [TV_NTSC] = {0x46, 0x86, 0xC6}};

void inputdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  uint8_t values[INPUT_VALUES] = {NOTHING_HELD, NOTHING_HELD, NOTHING_HELD};
  InputSet set;
  if (input_get(&set) && input_staleFrames() <= STALE_FRAMES) {
    values[INPUT_SWCHA] = set.swcha;
    values[INPUT_FIRE] = set.fire;
    values[INPUT_SWCHB] = set.swchb;
  }
  for (uint32_t i = 0; i < BANDS; i++) {
    const bool held = ((values[bands[i].value] >> bands[i].bit) & 1U) == 0U;
    rom[COLOURS_OFFSET + i] =
        held ? lit[standard][i / GROUP_BANDS] : COLOUR_OFF;
  }
}
