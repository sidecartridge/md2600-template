/**
 * File: frame.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The frame mark (see frame.h).
 */

#include "include/frame.h"

#include "hardware/sync.h"
#include "include/markpage.h"
#include "include/romemul.h"
#include "pico/stdlib.h"

#define RATE_PERIOD_US 1000000U
#define CONSOLE_FRESH_US 100000U  // five frames with no mark: no console

volatile uint32_t vcsromFrameMarks = 0;
volatile uint32_t vcsromFramesMissed = 0;
volatile uint32_t vcsromFrameRate = 0;
volatile uint32_t vcsromFrameUs = 0;
volatile uint32_t vcsromFailMarks = 0;

static int frameWatch = -1;
static int failWatch = -1;
static bool running = false;
static uint32_t lastMarkUs = 0;
static uint32_t lastPollUs = 0;
// This second's: when it began, its frames, and the time and the frames its
// mean length is taken over.
static uint32_t periodUs = 0;
static uint32_t periodMarks = 0;
static uint32_t measuredUs = 0;
static uint32_t measuredFrames = 0;

bool frame_start(void) {
  frameWatch = romemul_watchStart(MARKPAGE_FRAME_1);
  failWatch = romemul_watchStart(MARKPAGE_FAIL_1);
  periodUs = lastPollUs = time_us_32();
  return frameWatch >= 0 && failWatch >= 0;
}

bool frame_poll(void) {
  // The clock and the marks read as one: an interrupt between them would be
  // time the loop was away and nobody counted.
  const uint32_t interrupts = save_and_disable_interrupts();
  const bool late = time_us_32() - lastPollUs >= FRAME_LATE_US;
  const uint32_t marks = frameWatch >= 0 ? romemul_watchTake(frameWatch) : 0;
  const uint32_t now = time_us_32();
  lastPollUs = now;
  restore_interrupts(interrupts);
  if (failWatch >= 0) vcsromFailMarks += romemul_watchTake(failWatch);
  const bool fresh = running && now - lastMarkUs < CONSOLE_FRESH_US;
  if (marks != 0U) {
    // The first marks of a console that starts were missed by nobody.
    if (running && late) vcsromFramesMissed += marks;
    if (fresh) {
      measuredUs += now - lastMarkUs;
      measuredFrames += marks;
    }
    vcsromFrameMarks += marks;
    periodMarks += marks;
    lastMarkUs = now;
    running = true;
  } else {
    running = fresh;
  }
  if (now - periodUs >= RATE_PERIOD_US) {
    vcsromFrameRate = periodMarks;
    vcsromFrameUs = measuredFrames != 0U ? measuredUs / measuredFrames : 0U;
    periodUs = now;
    periodMarks = measuredUs = measuredFrames = 0;
  }
  return marks != 0U && !late;
}

bool frame_consoleRunning(void) { return running || frameWatch < 0; }
