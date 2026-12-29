// units: rp/src/balls.c
// The time budget's load: every ball inside its field, and the FPU's picture
// and the whole numbers' the same, but for a cell on the edge.
#include "include/balls.h"

#include "include/fb.h"
#include "test.h"

#define ROWS 94U  // PAL's field in the demo

int main(void) {
  Ball balls[BALLS_MAX];
  uint32_t cells = 0;
  uint32_t other = 0;
  for (uint32_t time = 0; time < 100000U; time += 997U) {
    const uint32_t count = 1U + (time % BALLS_MAX);
    balls_place(balls, count, time, ROWS);
    for (uint32_t i = 0; i < count; i++) {
      CHECK(balls[i].row >= 0 && balls[i].row < (int32_t)ROWS);
      CHECK(balls[i].column >= 0 && balls[i].column < (int32_t)FB_COLUMNS);
    }
    uint32_t lit = 0;
    for (uint32_t row = 0; row < ROWS; row++) {
      uint8_t fpu[FB_COLUMNS];
      uint8_t whole[FB_COLUMNS];
      balls_row(fpu, row, balls, count, false);
      balls_row(whole, row, balls, count, true);
      for (uint32_t i = 0; i < FB_COLUMNS; i++) {
        cells++;
        other += fpu[i] != whole[i] ? 1U : 0U;
        lit += fpu[i];
      }
    }
    CHECK(lit != 0U && lit < ROWS * FB_COLUMNS / 2U);
  }
  CHECK(other * 100U < cells);
  // One ball alone: lit around its centre, and nowhere else.
  const Ball one = {.row = 40, .column = 20};
  uint8_t row[FB_COLUMNS];
  balls_row(row, 40, &one, 1, false);
  CHECK(row[19] && row[20] && row[21] && !row[17] && !row[23]);
  balls_row(row, 48, &one, 1, false);
  CHECK(!row[20]);
  TEST_END();
}
