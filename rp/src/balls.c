/**
 * File: balls.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The time budget's load (see balls.h).
 */

#include "include/balls.h"

#include "include/fb.h"

// A ball's strength in a cell is STRENGTH divided by the distance squared, in
// rows: a cell is some 3.7 times as wide as it is high.
#define STRENGTH 60
#define CELL_ASPECT 14
// A cell is lit from a strength of 1, and an eighth more for each ball.
#define LIT 8U
// The whole numbers' 1.
#define ONE 1024
// How far a ball starts from the one before, and the speeds that they have.
#define COLUMNS_APART 7U
#define ROWS_APART 11U
#define COLUMN_SPEEDS 3U
#define COLUMN_SLOWER 8U
#define ROW_SPEEDS 5U
#define ROW_SLOWER 4U

// 0 up to `span` and back, a step for each `n`.
static int32_t bounce(uint32_t n, uint32_t span) {
  const uint32_t step = n % (2U * span);
  return (int32_t)(step < span ? step : (2U * span) - step);
}

void balls_place(Ball* balls, uint32_t count, uint32_t time, uint32_t rows) {
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t across = time * (1U + (i % COLUMN_SPEEDS)) / COLUMN_SLOWER;
    const uint32_t down = time * (1U + (i % ROW_SPEEDS)) / ROW_SLOWER;
    balls[i].column = bounce((i * COLUMNS_APART) + across, FB_COLUMNS - 1U);
    balls[i].row = bounce((i * ROWS_APART) + down, rows - 1U);
  }
}

static int32_t squared(const Ball* ball, int32_t row, int32_t column) {
  const int32_t down = row - ball->row;
  const int32_t across = column - ball->column;
  return 1 + (down * down) + (across * across * CELL_ASPECT);
}

void balls_row(uint8_t* cells, uint32_t row, const Ball* balls, uint32_t count,
               bool whole) {
  const uint32_t lit = LIT + count;
  for (uint32_t column = 0; column < FB_COLUMNS; column++) {
    if (whole) {
      int32_t strength = 0;
      for (uint32_t i = 0; i < count; i++) {
        strength +=
            STRENGTH * ONE / squared(&balls[i], (int32_t)row, (int32_t)column);
      }
      cells[column] = (uint32_t)strength * LIT >= lit * ONE;
    } else {
      float strength = 0.0F;
      for (uint32_t i = 0; i < count; i++) {
        const float distance =
            (float)squared(&balls[i], (int32_t)row, (int32_t)column);
        const float one = (float)STRENGTH / distance;
        strength += one;
      }
      cells[column] = strength * (float)LIT >= (float)lit;
    }
  }
}
