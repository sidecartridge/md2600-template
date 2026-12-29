/**
 * File: timed_balls.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: budgetdemo.c with a time for its load, as emuMD2600 has none:
 * each ball takes 6 us of each row. tests/emu/app_test.py sees the frames that
 * are lost past the limit, and that none is when the work stops in time.
 */

#include "../rp/src/include/balls.h"
#include "pico/stdlib.h"
#define balls_row(cells, row, balls, count, whole) \
  (busy_wait_us((count) * 6U), balls_row(cells, row, balls, count, whole))
#include "../rp/src/budgetdemo.c"
