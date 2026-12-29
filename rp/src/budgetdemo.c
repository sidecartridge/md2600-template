/**
 * File: budgetdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The time budget's demo (see budgetdemo.h).
 */

#include "include/budgetdemo.h"

#include <string.h>

#include "include/balls.h"
#include "include/budget.h"
#include "include/digits.h"
#include "include/fb.h"
#include "include/input.h"
#include "include/joystick.h"

#define NO_DIRECTION 0xF0U  // SWCHA's bits of player 0: 0 is pressed
#define STALE_FRAMES 2U
#define FIRST_BALLS 5U
#define HUES 8U
#define ROWS_PER_HUE 8U
// What the frame keeps for the numbers, the meter and fb_show().
#define RESERVE_US 1500U
#define PICTURES_PER_READING 16U  // a number that changes at every frame blurs

// At the bottom: the balls and the microseconds, the meter, and its scale.
#define METER_ROWS 4U
#define BOTTOM_ROWS (1U + DIGITS_ROWS(DIGITS_LOW) + 1U + METER_ROWS + 2U)

typedef struct {
  uint8_t hues[HUES];
  uint8_t all;      // the numbers, when every row is drawn in every frame
  uint8_t bounded;  // and when only what fits is
  uint8_t inTime;
  uint8_t late;
  uint8_t scale;
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.hues = {0x28, 0x48, 0x68, 0x88, 0xC8, 0xD8, 0x98, 0x58},
                .all = 0x0E,
                .bounded = 0x2C,
                .inTime = 0x56,
                .late = 0x66,
                .scale = 0x06},
    [TV_NTSC] = {.hues = {0x18, 0x28, 0x48, 0x58, 0x78, 0x88, 0xA8, 0xC8},
                 .all = 0x0E,
                 .bounded = 0x1C,
                 .inTime = 0xC6,
                 .late = 0x46,
                 .scale = 0x06}};

static struct {
  const Look* look;
  joystick_t joystick;
  bool centred;  // the stick, once: it may be held from the menu
  bool whole;    // whole numbers in place of the FPU's
  bool bounded;  // the rows stop when the time does
  uint32_t balls;
  uint32_t time;  // pictures drawn
  uint32_t row;   // the next one to draw
  uint32_t shownUs;
} demo;

static void play(void) {
  // The frames that the last work lost make the set older, not the player gone.
  const uint32_t lost = vcsromBudget.lastUs / vcsromBudget.limitUs;
  InputSet set;
  if (input_get(&set) && input_staleFrames() <= STALE_FRAMES + lost) {
    if ((set.swcha & NO_DIRECTION) == NO_DIRECTION) demo.centred = true;
    joystick_set(&demo.joystick, demo.centred ? set.swcha : NO_DIRECTION,
                 set.fire, set.frame);
  } else {
    joystick_stop(&demo.joystick);
  }
  switch (joystick_next(&demo.joystick)) {
    case JOYSTICK_UP:
      if (demo.balls < BALLS_MAX) demo.balls++;
      break;
    case JOYSTICK_DOWN:
      if (demo.balls > 1U) demo.balls--;
      break;
    case JOYSTICK_LEFT:
      demo.whole = true;
      break;
    case JOYSTICK_RIGHT:
      demo.whole = false;
      break;
    case JOYSTICK_FIRE:
      demo.bounded = !demo.bounded;
      break;
    default:
      break;
  }
}

// Every row, or with `bounded` as many as there is time for: the next frame
// goes on from there, and the ones not drawn stay as they were.
static void drawBalls(uint32_t field) {
  static Ball balls[BALLS_MAX];
  balls_place(balls, demo.balls, demo.time, field);
  for (uint32_t drawn = 0; drawn < field; drawn++) {
    if (demo.bounded && budget_leftUs() < RESERVE_US) return;
    balls_row(fbPicture.cells[demo.row], demo.row, balls, demo.balls,
              demo.whole);
    fbPicture.colours[demo.row] =
        demo.look->hues[(demo.row / ROWS_PER_HUE) % HUES];
    demo.row = (demo.row + 1U) % field;
  }
}

static void draw(void) {
  const uint32_t field = fb_rows() - BOTTOM_ROWS;
  drawBalls(field);
  memset(fbPicture.cells[field], 0, (size_t)BOTTOM_ROWS * FB_COLUMNS);
  const uint8_t colour = demo.bounded ? demo.look->bounded : demo.look->all;
  const Digits balls = {
      .row = field + 1U, .column = 2, .count = 2, .dotRows = DIGITS_LOW};
  const Digits micros = {
      .row = field + 1U, .column = 19, .count = 5, .dotRows = DIGITS_LOW};
  digits_draw(&balls, demo.balls, colour);
  digits_draw(&micros, demo.shownUs, colour);
  // The meter: the whole width is the time that a frame has.
  const uint32_t limit = vcsromBudget.limitUs;
  uint32_t lit = ((demo.shownUs * FB_COLUMNS) + limit - 1U) / limit;
  if (lit > FB_COLUMNS) lit = FB_COLUMNS;
  const uint32_t meter = field + DIGITS_ROWS(DIGITS_LOW) + 2U;
  for (uint32_t row = meter; row < meter + METER_ROWS; row++) {
    fbPicture.colours[row] =
        demo.shownUs <= limit ? demo.look->inTime : demo.look->late;
    memset(fbPicture.cells[row], 1, lit);
  }
  fbPicture.colours[meter + METER_ROWS] = demo.look->scale;
  memset(fbPicture.cells[meter + METER_ROWS], 1, FB_COLUMNS);
}

bool budgetdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard) {
  (void)image;
  memset(&demo, 0, sizeof(demo));
  demo.look = &looks[standard];
  demo.balls = FIRST_BALLS;
  joystick_init(&demo.joystick);
  fb_start(rom, standard);
  budget_start(standard);
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void budgetdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  (void)standard;
  budget_begin();
  fb_copy();  // first: the picture drawn in the last frame
  play();
  draw();
  fb_show();
  budget_end();
  demo.time++;
  if (demo.time % PICTURES_PER_READING == 0U) {
    demo.shownUs = vcsromBudget.lastUs;
  }
}
