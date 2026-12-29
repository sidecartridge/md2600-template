// units: rp/src/budget.c rp/src/tvsetting.c
// The time that a frame's work has: the limit for each standard, what is left,
// and what goes past it.
#include "include/budget.h"

#include "pico/stdlib.h"
#include "test.h"

static uint32_t now;
uint32_t time_us_32(void) { return now; }

static void work(uint32_t us) {
  budget_begin();
  now += us;
  budget_end();
}

int main(void) {
  // A frame is 20,056 us on PAL and 16,688 on NTSC (docs/frame.md), and its
  // mark may have waited 500.
  budget_start(TV_PAL);
  const uint32_t pal = vcsromBudget.limitUs;
  CHECK(pal >= 19555U && pal <= 19556U);
  budget_start(TV_NTSC);
  const uint32_t ntsc = vcsromBudget.limitUs;
  CHECK(ntsc >= 16187U && ntsc <= 16189U);

  // What is left, with the timer's wrap in the middle.
  budget_start(TV_PAL);
  now = UINT32_MAX - 1000U;
  budget_begin();
  CHECK_EQ(budget_leftUs(), pal);
  now += 5000U;
  CHECK_EQ(budget_leftUs(), pal - 5000U);
  now += pal - 5001U;
  CHECK_EQ(budget_leftUs(), 1);
  now += 1U;
  CHECK_EQ(budget_leftUs(), 0);
  budget_end();
  CHECK_EQ(vcsromBudget.lastUs, pal);
  CHECK_EQ(vcsromBudget.over, 0);
  now += 100000U;
  CHECK_EQ(budget_leftUs(), 0);

  // The longest stays, the last changes, and only what is past counts.
  work(pal + 1U);
  work(300);
  CHECK_EQ(vcsromBudget.lastUs, 300);
  CHECK_EQ(vcsromBudget.maxUs, pal + 1U);
  CHECK_EQ(vcsromBudget.over, 1);
  // Another demo starts from nothing.
  budget_start(TV_NTSC);
  CHECK_EQ(vcsromBudget.maxUs + vcsromBudget.lastUs + vcsromBudget.over, 0);
  TEST_END();
}
