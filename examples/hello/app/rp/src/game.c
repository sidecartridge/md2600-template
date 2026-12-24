/**
 * File: game.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Your game (see game.h).
 */

#include "include/game.h"

#include <string.h>

#include "include/fb.h"
#include "include/input.h"

// InputSet's bits (input.h): 0 is pressed.
#define P0_RIGHT 0x80U
#define P0_LEFT 0x40U
#define P0_DOWN 0x20U
#define P0_UP 0x10U
#define P0_FIRE 0x80U
#define RESET 0x01U
#define STALE_FRAMES 2U  // an older set is not the player's any more

// A cell is some 3.7 times as wide as it is high: 3 by 11 is a square.
#define SQUARE_COLUMNS 3U
#define SQUARE_ROWS 11U
// Places and speeds are in parts of a cell: a speed may be less than a cell a
// frame.
#define PARTS 256U

// What is not the same on PAL and on NTSC: the 2600's colours, and the speeds.
// NTSC has more frames a second and fewer rows: with these the square takes as
// long to cross both screens.
typedef struct {
  uint8_t line;
  uint8_t square;
  uint8_t fire;
  uint32_t rowSpeed;  // in parts a frame
  uint32_t columnSpeed;
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.line = 0x06,
                .square = 0x56,
                .fire = 0x66,
                .rowSpeed = 256,
                .columnSpeed = 64},
    [TV_NTSC] = {.line = 0x06,
                 .square = 0xC6,
                 .fire = 0x46,
                 .rowSpeed = 180,
                 .columnSpeed = 53},
};

static struct {
  uint32_t column;  // of the square's top left cell, in parts
  uint32_t row;     // the same, from the first row under the line
  bool fire;
} game;

// The furthest it goes: the sides, and the line at the bottom.
static uint32_t lastColumn(void) {
  return (FB_COLUMNS - SQUARE_COLUMNS) * PARTS;
}
static uint32_t lastRow(void) { return (fb_rows() - 2U - SQUARE_ROWS) * PARTS; }

// Where it is on the screen, in cells.
static uint32_t squareColumn(void) { return game.column / PARTS; }
static uint32_t squareRow(void) { return 1U + (game.row / PARTS); }

static void restart(void) {
  game.column = lastColumn() / 2U;
  game.row = lastRow() / 2U;
  game.fire = false;
}

// A frame's step from `place`, back or on, between 0 and `last`.
static uint32_t step(uint32_t place, uint32_t speed, bool back, bool forward,
                     uint32_t last) {
  if (back == forward) return place;
  if (back) return place > speed ? place - speed : 0U;
  return place + speed < last ? place + speed : last;
}

// One frame of the game.
static void move(const Look* look) {
  InputSet set;
  // Nothing is held before the first set, or when the 2600 stops sending.
  if (!input_get(&set) || input_staleFrames() > STALE_FRAMES) return;
  if ((set.swchb & RESET) == 0U) restart();
  game.fire = (set.fire & P0_FIRE) == 0U;
  game.row = step(game.row, look->rowSpeed, (set.swcha & P0_UP) == 0U,
                  (set.swcha & P0_DOWN) == 0U, lastRow());
  game.column =
      step(game.column, look->columnSpeed, (set.swcha & P0_LEFT) == 0U,
           (set.swcha & P0_RIGHT) == 0U, lastColumn());
}

static void draw(const Look* look) {
  const uint32_t last = fb_rows() - 1U;
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  memset(fbPicture.cells[0], 1, FB_COLUMNS);
  memset(fbPicture.cells[last], 1, FB_COLUMNS);
  fbPicture.colours[0] = fbPicture.colours[last] = look->line;
  for (uint32_t i = 0; i < SQUARE_ROWS; i++) {
    fbPicture.colours[squareRow() + i] = game.fire ? look->fire : look->square;
    memset(&fbPicture.cells[squareRow() + i][squareColumn()], 1,
           SQUARE_COLUMNS);
  }
}

bool game_start(RomemulEntry* rom, const uint8_t* image,
                tv_standard_t standard) {
  (void)image;
  fb_start(rom, standard);
  restart();
  draw(&looks[standard]);
  fb_show();
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void game_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  fb_copy();  // first: the picture drawn in the last frame
  move(&looks[standard]);
  draw(&looks[standard]);
  fb_show();
}
