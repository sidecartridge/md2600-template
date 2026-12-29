/**
 * File: balls.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The time budget's load (budgetdemo.h): balls that melt into each
 * other, a cell lit where they are strong enough. Each cell looks at every
 * ball, so each ball costs the same time. The same picture in two ways: with
 * the FPU, and in whole numbers.
 */

#ifndef BALLS_H
#define BALLS_H

#include <stdbool.h>
#include <stdint.h>

#define BALLS_MAX 99U

typedef struct {
  int32_t row;
  int32_t column;
} Ball;

// Where the first `count` balls are at `time`, in a field of `rows`.
void balls_place(Ball* balls, uint32_t count, uint32_t time, uint32_t rows);

// A row of the picture, its 40 cells.
void balls_row(uint8_t* cells, uint32_t row, const Ball* balls, uint32_t count,
               bool whole);

#endif  // BALLS_H
