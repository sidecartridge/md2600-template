/**
 * File: frame.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The frame mark, the beat an app's work follows. The 2600
 * program reads it once a frame, right after VSYNC, and then runs its own
 * code through VBLANK: from the mark to the first visible line the board may
 * change what the screen's kernel reads or runs. The main loop calls
 * frame_poll() on every turn and does the frame's work when it says so:
 *
 *   while (true) {
 *     if (frame_poll()) {
 *       // put in the frame drawn last, then draw the next
 *     }
 *     // everything else, in pieces shorter than FRAME_LATE_US
 *   }
 *
 * The page: docs/frame.md.
 */

#ifndef FRAME_H
#define FRAME_H

#include <stdbool.h>
#include <stdint.h>

// How long a mark may have waited for the loop and its frame still be put in:
// it leaves the work 1.8 ms of NTSC's VBLANK (2.36 ms), the shorter one.
#define FRAME_LATE_US 500U

// Read over SWD. Frames since the watch began; of them, the ones the loop
// found too late, at least (frame_poll()); the frames of the last second; and
// a frame's mean length in that second, in microseconds (0: no console). The
// length is taken where the loop finds the mark, not where the 6507 read it:
// a diagnostic, not a measurement of the console.
extern volatile uint32_t vcsromFrameMarks;
extern volatile uint32_t vcsromFramesMissed;
extern volatile uint32_t vcsromFrameRate;
extern volatile uint32_t vcsromFrameUs;
// Fail marks seen (markpage.h).
extern volatile uint32_t vcsromFailMarks;

// Watch for the frame mark and the fail mark: once, after romemul_start(). It
// takes two of the four state machines of the engine's address PIO. False
// when it could not have both; with no watcher for the frame mark no frame is
// ever seen.
bool frame_start(void);

// Once on every turn of the main loop: true when a frame has just begun, the
// time to put in the next one. When the loop was away for FRAME_LATE_US or
// more, the 6507 may be drawing already: a mark found then is a missed frame,
// and the answer is false. The screen keeps what it had. The watcher holds
// four marks: after a longer stop the rest are not counted.
bool frame_poll(void);

// Whether a console runs the ROM: a mark in the last 100 ms, as of the last
// frame_poll(). True as well when there is no watcher to know it by, so that
// nobody reboots under a running console.
bool frame_consoleRunning(void);

#endif  // FRAME_H
