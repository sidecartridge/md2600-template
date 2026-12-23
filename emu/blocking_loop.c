/**
 * File: blocking_loop.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: frame.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the main loop stops for longer than a frame after
 * each mark, as one that waits for a card or a long print does.
 */

#define frame_poll frame_poll_right
#include "../rp/src/frame.c"
#undef frame_poll

#define BLOCKED_US 25000U  // a frame is 20,056 us on PAL, 16,688 on NTSC

bool frame_poll(void);

bool frame_poll(void) {
  const uint32_t before = vcsromFrameMarks;
  const bool began = frame_poll_right();
  if (vcsromFrameMarks != before) sleep_us(BLOCKED_US);
  return began;
}
