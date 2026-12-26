/**
 * File: fbdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The playfield framebuffer's demo (see fbdemo.h).
 */

#include "include/fbdemo.h"

#include <string.h>

#include "include/fb.h"
#include "include/input.h"
#include "pico/stdlib.h"

#define FIRE_P0 0x80U    // 0 is pressed
#define STALE_FRAMES 2U  // an older set is not the player's any more
#define US_PER_S 1000000U
#define CYCLES_PER_LINE 76U

#define BAR_COLUMNS 3U
// A cell is some 3.7 times as wide as it is high: 14 is its square.
#define BALL_RADIUS 18
#define BALL_COLUMNS 5  // the radius across
#define CELL_ASPECT 14
#define HUES 8U
#define ROWS_PER_HUE 8U
#define FRAMES_PER_STEP 4U  // the colours move up a row in so many
// At the bottom: a black row, the meter, a black row, the scale's line.
#define METER_ROWS 4U
#define BOTTOM_ROWS (METER_ROWS + 3U)

typedef struct {
  uint8_t hues[HUES];
  uint8_t inTime;
  uint8_t late;
  uint8_t scale;
  uint8_t vblankLines;  // from the mark to the kernel: fbrom.asm's
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.hues = {0x28, 0x48, 0x68, 0x88, 0xC8, 0xD8, 0x98, 0x58},
                .inTime = 0x56,
                .late = 0x66,
                .scale = 0x06,
                .vblankLines = 45},
    [TV_NTSC] = {.hues = {0x18, 0x28, 0x48, 0x58, 0x78, 0x88, 0xA8, 0xC8},
                 .inTime = 0xC6,
                 .late = 0x46,
                 .scale = 0x06,
                 .vblankLines = 37}};

static const Look* look;
static uint32_t vblankUs;
static uint32_t halfFrameUs;
static uint32_t number;  // of the picture drawn last
static uint32_t markUs;
static uint32_t tookUs;  // from the mark until the next picture was ready
static bool waiting;     // fire is held: the copy is due at half the frame

// 0 up to `span` and back, a step for each `n`.
static uint32_t bounce(uint32_t n, uint32_t span) {
  const uint32_t step = n % (2U * span);
  return step < span ? step : (2U * span) - step;
}

static void draw(void) {
  const uint32_t field = fb_rows() - BOTTOM_ROWS;
  const uint32_t bar = bounce(number, FB_COLUMNS - BAR_COLUMNS);
  const int ballColumn =
      BALL_COLUMNS +
      (int)bounce(number / 3U, FB_COLUMNS - 1U - (2U * BALL_COLUMNS));
  const int ballRow =
      BALL_RADIUS + (int)bounce(number, field - 1U - (2U * BALL_RADIUS));
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  for (uint32_t row = 0; row < field; row++) {
    uint8_t* const cells = fbPicture.cells[row];
    fbPicture.colours[row] =
        look->hues[((row + (number / FRAMES_PER_STEP)) / ROWS_PER_HUE) % HUES];
    for (uint32_t i = 0; i < BAR_COLUMNS; i++) cells[bar + i] = 1;
    const int down = (int)row - ballRow;
    for (int across = -BALL_COLUMNS; across <= BALL_COLUMNS; across++) {
      // Where the ball meets the bar, black.
      if ((down * down) + (across * across * CELL_ASPECT) <=
          BALL_RADIUS * BALL_RADIUS) {
        cells[ballColumn + across] ^= 1U;
      }
    }
  }
  // The meter: the whole width is VBLANK, from the mark to the first line.
  uint32_t lit = ((tookUs * FB_COLUMNS) + vblankUs - 1U) / vblankUs;
  if (lit > FB_COLUMNS) lit = FB_COLUMNS;
  for (uint32_t row = field + 1U; row <= field + METER_ROWS; row++) {
    fbPicture.colours[row] = lit < FB_COLUMNS ? look->inTime : look->late;
    memset(fbPicture.cells[row], 1, lit);
  }
  const uint32_t scale = fb_rows() - 1U;
  fbPicture.colours[scale] = look->scale;
  memset(fbPicture.cells[scale], 1, FB_COLUMNS);
}

// The picture drawn last, in; then the next one, aside.
static void nextPicture(void) {
  fb_copy();
  number++;
  draw();
  fb_show();
  tookUs = time_us_32() - markUs;
}

bool fbdemo_start(RomemulEntry* rom, const uint8_t* image,
                  tv_standard_t standard) {
  (void)image;
  const TvFigures* const figures = &tvFigures[standard];
  look = &looks[standard];
  vblankUs = look->vblankLines * CYCLES_PER_LINE * US_PER_S / figures->cpuHz;
  halfFrameUs = US_PER_S / figures->framesPerSec / 2U;
  number = tookUs = 0;
  waiting = false;
  fb_start(rom, standard);
  draw();
  fb_show();
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void fbdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  (void)standard;
  InputSet set;
  markUs = time_us_32();
  waiting = input_get(&set) && input_staleFrames() <= STALE_FRAMES &&
            (set.fire & FIRE_P0) == 0U;
  if (!waiting) nextPicture();
}

// The mistake, for the player to see: the copy in the middle of the screen.
void fbdemo_poll(void) {
  if (waiting && time_us_32() - markUs >= halfFrameUs) {
    waiting = false;
    nextPicture();
  }
}
