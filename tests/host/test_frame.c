// units: rp/src/frame.c rp/src/tvsetting.c
// The frame mark's work: what frame_poll() answers and counts, on simulated
// marks and time. The console reads the mark every frameUs; the watcher holds
// four events, as the state machine's FIFO does.
#include <stdbool.h>
#include <stdint.h>

#include "include/frame.h"
#include "include/markpage.h"
#include "include/romemul.h"
#include "include/tvsetting.h"
#include "test.h"

#define FIFO_DEPTH 4U
#define FRAME_WATCH 2
#define FAIL_WATCH 3
#define TURN_US 50U
#define SECOND_US 1000000U
#define IRQ_PLACES 4U  // frame_poll() reads the timer twice and two watchers

static uint64_t now;       // the console's and the board's time
static uint32_t timerAt0;  // the 32-bit timer when now is 0
static uint64_t nextMarkUs;
static uint32_t frameUs;
static bool console;
static uint32_t held;
static uint32_t failsHeld;

// An interrupt of irqUs, due after irqAfter reads of the timer or of a watcher:
// it comes then, or when the interrupts are let in again.
static uint32_t irqUs;
static uint32_t irqAfter;
static bool masked;
static void pass(uint64_t us);
static void chance(void) {
  if (irqUs == 0) return;
  if (irqAfter > 0) {
    irqAfter--;
    return;
  }
  if (masked) return;
  const uint32_t us = irqUs;
  irqUs = 0;
  pass(us);
}

#define INTERRUPTS 0x5AU
uint32_t save_and_disable_interrupts(void) {
  masked = true;
  return INTERRUPTS;
}
void restore_interrupts(uint32_t status) {
  if (status != INTERRUPTS) CHECK_EQ(status, INTERRUPTS);
  masked = false;
  chance();
}

uint32_t time_us_32(void) {
  chance();
  return timerAt0 + (uint32_t)now;
}

static int watchers;  // free ones
int romemul_watchStart(uint32_t addr) {
  if (watchers == 0) return -1;
  watchers--;
  if (addr == MARKPAGE_FRAME_1) return FRAME_WATCH;
  CHECK_EQ(addr, MARKPAGE_FAIL_1);
  return FAIL_WATCH;
}

uint32_t romemul_watchTake(int watch) {
  chance();
  uint32_t* events = watch == FRAME_WATCH ? &held : &failsHeld;
  const uint32_t taken = *events;
  *events = 0;
  return taken;
}

static void pass(uint64_t us) {
  now += us;
  while (nextMarkUs <= now) {
    if (console && held < FIFO_DEPTH) held++;
    nextMarkUs += frameUs;
  }
}

// Turns of the main loop for `us`: the frames it was told of.
static uint32_t loop(uint64_t us) {
  uint32_t told = 0;
  for (const uint64_t end = now + us; now < end;) {
    pass(TURN_US);
    if (frame_poll()) told++;
  }
  return told;
}

// Turns until the next frame begins.
static void toMark(void) {
  uint32_t turns = 0;
  do {
    pass(TURN_US);
  } while (!frame_poll() && ++turns < 2U * frameUs / TURN_US);
  CHECK(turns < 2U * frameUs / TURN_US);
}

// The loop away for `us` from a mark: whether it was told of a frame then, and
// the frames counted as missed.
static bool told;
static uint32_t missedBy(uint64_t us) {
  const uint32_t before = vcsromFramesMissed;
  toMark();
  pass(us);
  told = frame_poll();
  return vcsromFramesMissed - before;
}

static void frames(uint32_t us) {
  frameUs = us;
  nextMarkUs = now + us;
}

int main(void) {
  // The timer wraps in the middle of the test.
  timerAt0 = UINT32_MAX - 3U * SECOND_US;
  watchers = 0;
  CHECK(!frame_start());
  CHECK(!frame_poll());
  CHECK(frame_consoleRunning());
  watchers = 2;
  CHECK(frame_start());

  // No console: nothing to do.
  frames(20000);
  CHECK_EQ(loop(2U * SECOND_US), 0);
  CHECK(!frame_consoleRunning());
  CHECK_EQ(vcsromFrameUs, 0);

  // Each standard's frame, one by one, measured.
  uint32_t total = 0;
  for (int tv = TV_PAL; tv < TV_STANDARDS; tv++) {
    console = false;
    (void)loop(SECOND_US);
    CHECK(!frame_consoleRunning());
    CHECK_EQ(vcsromFrameUs, 0);
    const uint32_t us =
        (uint32_t)(tvFigures[tv].lines * 76ULL * SECOND_US / tvFigures[tv].cpuHz);
    console = true;
    frames(us);
    const uint32_t seen = loop(3U * SECOND_US);
    total += seen;
    CHECK(seen + 1U >= 3U * SECOND_US / us && seen <= 3U * SECOND_US / us);
    CHECK_EQ(vcsromFrameMarks, total);
    CHECK_EQ(vcsromFramesMissed, 0);
    CHECK(frame_consoleRunning());
    CHECK(vcsromFrameUs + 5U >= us && vcsromFrameUs <= us + 5U);
    CHECK(vcsromFrameRate + 1U >= tvFigures[tv].framesPerSec &&
          vcsromFrameRate <= tvFigures[tv].framesPerSec + 1U);
  }

  // Away from a mark for part of a frame and back before the next: no harm.
  CHECK_EQ(missedBy(12000), 0);
  CHECK(!told);
  // Away over the next mark, by little or by much: that frame is missed, and
  // the loop is not told to draw while the 6507 may be drawing.
  CHECK_EQ(missedBy(frameUs + 1000ULL), 1);
  CHECK(!told);
  CHECK_EQ(missedBy(2ULL * frameUs - 1000U), 1);
  CHECK(!told);
  CHECK_EQ(missedBy(5ULL * frameUs / 2U), 2);
  CHECK(!told);
  // Longer than the watcher holds: what it held.
  CHECK_EQ(missedBy(10ULL * frameUs), FIFO_DEPTH);
  CHECK(!told);
  CHECK(frame_consoleRunning());
  // Just under and at the limit, with the mark in between.
  toMark();
  (void)loop(frameUs - 1000U);
  pass(FRAME_LATE_US - 1U);
  CHECK(!frame_poll());
  pass(FRAME_LATE_US - 1U);
  CHECK(frame_poll());
  toMark();
  (void)loop(frameUs - 1000U);
  pass(FRAME_LATE_US);
  CHECK(!frame_poll());
  pass(FRAME_LATE_US);
  CHECK(!frame_poll());
  const uint32_t missed = vcsromFramesMissed;
  CHECK_EQ(missed, 9);
  // A 3 ms interrupt anywhere inside frame_poll(), over the mark: that frame is
  // missed.
  for (uint32_t after = 0; after < IRQ_PLACES; after++) {
    toMark();
    (void)loop(frameUs - 1000U);
    irqUs = 3000;
    irqAfter = after;
    CHECK(!frame_poll());
    CHECK(!frame_poll());
    CHECK_EQ(irqUs, 0);
    CHECK_EQ(vcsromFramesMissed, missed + after + 1U);
  }
  // A stop is no frame's length.
  (void)loop(2U * SECOND_US);
  CHECK(vcsromFrameUs + 5U >= frameUs && vcsromFrameUs <= frameUs + 5U);

  // The console off, then on after more than the timer's 32 bits: its frames
  // are new, not missed, and it is not running in between.
  console = false;
  (void)loop(SECOND_US / 4U);
  CHECK(!frame_consoleRunning());
  now += 1ULL << 32;
  frames(frameUs);
  CHECK(!frame_poll());
  CHECK(!frame_consoleRunning());
  held = 3;
  now += frameUs;
  CHECK(!frame_poll());
  CHECK_EQ(vcsromFramesMissed, missed + IRQ_PLACES);
  CHECK(frame_consoleRunning());

  // The fail mark is counted apart.
  CHECK_EQ(vcsromFailMarks, 0);
  failsHeld = 2;
  (void)frame_poll();
  CHECK_EQ(vcsromFailMarks, 2);

  TEST_END();
}
