/**
 * File: budget.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The time that an app's frame has (see budget.h).
 */

#include "include/budget.h"

#include "include/frame.h"
#include "pico/stdlib.h"

#define CYCLES_PER_LINE 76ULL
#define US_PER_S 1000000ULL

volatile Budget vcsromBudget;

static uint32_t beganUs;

void budget_start(tv_standard_t standard) {
  const TvFigures* const figures = &tvFigures[standard];
  const uint32_t frameUs =
      (uint32_t)(figures->lines * CYCLES_PER_LINE * US_PER_S / figures->cpuHz);
  // frame_poll() says yes to a mark that has waited for less than this.
  vcsromBudget = (Budget){.limitUs = frameUs - FRAME_LATE_US};
  beganUs = time_us_32();
}

void budget_begin(void) { beganUs = time_us_32(); }

uint32_t budget_leftUs(void) {
  const uint32_t took = time_us_32() - beganUs;
  return took < vcsromBudget.limitUs ? vcsromBudget.limitUs - took : 0U;
}

void budget_end(void) {
  const uint32_t took = time_us_32() - beganUs;
  vcsromBudget.lastUs = took;
  if (took > vcsromBudget.maxUs) vcsromBudget.maxUs = took;
  if (took > vcsromBudget.limitUs) vcsromBudget.over++;
}
