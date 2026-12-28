/**
 * File: effectdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The sound effects' demo (see effectdemo.h).
 */

#include "include/effectdemo.h"

#include <string.h>

#include "include/effect.h"
#include "include/fb.h"
#include "include/input.h"
#include "include/joystick.h"

// InputSet's bits (input.h): 0 is pressed.
#define P0_RIGHT 0x80U
#define P0_SIDES 0xC0U
#define NOTHING_HELD 0xFFU
#define STALE_FRAMES 2U  // an older set is not the player's any more

// The effects. A step: the kind of sound (4 a clear note, 8 noise, 12 a lower
// note), how low, how loud, how many fiftieths of a second.
// clang-format off
static const EffectStep coin[] = {     // two notes, the second goes away
    {4, 15, 12, 4}, {4, 11, 12, 6}, {4, 11, 8, 4}, {4, 11, 4, 4},
    {4, 11, 2, 4}};
static const EffectStep jump[] = {     // it goes up
    {4, 28, 10, 2}, {4, 24, 10, 2}, {4, 20, 10, 2}, {4, 17, 10, 2},
    {4, 14, 8, 2}, {4, 12, 6, 2}, {4, 10, 4, 2}};
static const EffectStep shot[] = {     // it goes down, fast
    {4, 4, 12, 1}, {4, 6, 12, 1}, {4, 8, 11, 1}, {4, 11, 10, 1},
    {4, 14, 9, 1}, {4, 18, 7, 2}, {4, 23, 5, 2}, {4, 29, 3, 2}};
static const EffectStep explosion[] = {  // noise, lower and lower
    {8, 8, 15, 3}, {8, 12, 15, 4}, {8, 16, 13, 5}, {8, 20, 11, 6},
    {8, 24, 9, 7}, {8, 28, 6, 8}, {8, 31, 3, 10}};
static const EffectStep alarm[] = {    // two notes, three times
    {4, 11, 10, 8}, {4, 15, 10, 8}, {4, 11, 10, 8}, {4, 15, 10, 8},
    {4, 11, 10, 8}, {4, 15, 10, 4}, {4, 15, 6, 2}, {4, 15, 2, 2}};
static const EffectStep win[] = {      // a tune, with its silences
    {4, 14, 12, 5}, {4, 14, 0, 2}, {4, 11, 12, 5}, {4, 11, 0, 2},
    {4, 9, 12, 5}, {4, 9, 0, 2}, {4, 6, 12, 14}, {4, 6, 8, 5},
    {4, 6, 4, 5}, {4, 6, 2, 5}};
static const EffectStep tick[] = {{12, 24, 3, 3}, {12, 24, 2, 3}, {12, 24, 1, 3}};
// clang-format on

#define TICK 0U    // what matters less than any effect
#define PLAYED 1U  // what the player hears because of what was done
#define EFFECTS 6U
static const Effect effects[EFFECTS] = {
    EFFECT(coin, PLAYED),      EFFECT(jump, PLAYED),  EFFECT(shot, PLAYED),
    EFFECT(explosion, PLAYED), EFFECT(alarm, PLAYED), EFFECT(win, PLAYED)};
static const Effect quietTick = EFFECT(tick, TICK);
// The mistake, for the player to hear: a tick that matters as much.
static const Effect wrongTick = EFFECT(tick, PLAYED);
#define TICKS_PER_S 3U  // it beats so many times a second

// The picture: a block for each effect at the left, the chosen one longer, and
// the chosen one's volume over time: outlined, and full as far as it was heard.
// The tick is the bar at the bottom.
#define LOUDEST 15U
#define ROWS_PER_LEVEL 4U
#define GRAPH_ROWS (LOUDEST * ROWS_PER_LEVEL)
#define GRAPH_COLUMN 7U
#define GRAPH_COLUMNS 32U
#define BLOCK_ROWS (GRAPH_ROWS / EFFECTS)
#define BLOCK_COLUMN 1U
#define BLOCK_COLUMNS 2U
#define CHOSEN_COLUMNS 5U
#define BAR_ROWS 4U
#define BAR_GAP 6U

typedef struct {
  uint8_t hues[EFFECTS];  // of each block's rows
  uint8_t cut;
  uint8_t bar;
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.hues = {0x2A, 0x5A, 0x7A, 0x9A, 0xBA, 0xCA},
                .cut = 0x66,
                .bar = 0x08},
    [TV_NTSC] = {.hues = {0x1A, 0xCA, 0xAA, 0x9A, 0x7A, 0x5A},
                 .cut = 0x46,
                 .bar = 0x08}};

static struct {
  joystick_t joystick;
  uint32_t chosen;
  uint32_t length;     // of the chosen one, in ticks
  uint32_t frames;     // of it, heard
  bool running;        // it is playing
  bool cut;            // by the tick, before its end
  uint32_t beatCount;  // frames towards the next tick
  uint32_t barFrames;  // the tick is heard for so many more
} demo;

static uint32_t lengthOf(const Effect* effect) {
  uint32_t ticks = 0;
  for (uint32_t i = 0; i < effect->count; i++) ticks += effect->steps[i].ticks;
  return ticks;
}

static uint32_t volumeAt(const Effect* effect, uint32_t tickAt) {
  uint32_t step = 0;
  while (tickAt >= effect->steps[step].ticks) {
    tickAt -= effect->steps[step].ticks;
    step++;
  }
  return effect->steps[step].audv;
}

static void choose(uint32_t effect) {
  demo.chosen = effect;
  demo.length = lengthOf(&effects[effect]);
  demo.frames = 0;
  demo.running = demo.cut = false;
}

// The ticks heard in so many frames: the first of them in the first frame.
static uint32_t ticksIn(uint32_t frames, uint32_t framesPerSec) {
  if (frames == 0U) return 0;
  return ((frames - 1U) * EFFECT_TICKS_PER_S / framesPerSec) + 1U;
}

// What the player does, and the tick: what each of them starts.
static void play(tv_standard_t standard) {
  InputSet set;
  const bool known = input_get(&set) && input_staleFrames() <= STALE_FRAMES;
  if (known) {
    // Only up and down move in the list.
    joystick_set(&demo.joystick, set.swcha | P0_SIDES, set.fire, set.frame);
  } else {
    joystick_stop(&demo.joystick);
    set.swcha = NOTHING_HELD;
  }
  switch (joystick_next(&demo.joystick)) {
    case JOYSTICK_UP:
      choose((demo.chosen + EFFECTS - 1U) % EFFECTS);
      break;
    case JOYSTICK_DOWN:
      choose((demo.chosen + 1U) % EFFECTS);
      break;
    case JOYSTICK_FIRE:
      choose(demo.chosen);
      demo.running = effect_play(&effects[demo.chosen]);
      demo.barFrames = 0;  // nothing here stops it: the tick is cut
      break;
    default:
      break;
  }
  const uint32_t framesPerSec = tvFigures[standard].framesPerSec;
  demo.beatCount += TICKS_PER_S;
  if (demo.beatCount >= framesPerSec) {
    demo.beatCount -= framesPerSec;
    const bool wrong = (set.swcha & P0_RIGHT) == 0U;
    if (effect_play(wrong ? &wrongTick : &quietTick)) {
      demo.barFrames = lengthOf(&quietTick) * framesPerSec / EFFECT_TICKS_PER_S;
      if (demo.running) demo.cut = true;
      demo.running = false;
    }
  }
}

static void light(uint32_t row, uint32_t column, uint32_t rows,
                  uint32_t columns) {
  for (uint32_t i = 0; i < rows; i++) {
    memset(&fbPicture.cells[row + i][column], 1, columns);
  }
}

static void draw(tv_standard_t standard) {
  const Look* const look = &looks[standard];
  const uint32_t top = (fb_rows() - GRAPH_ROWS - BAR_GAP - BAR_ROWS) / 2U;
  const uint32_t heard = ticksIn(demo.frames, tvFigures[standard].framesPerSec);
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  for (uint32_t i = 0; i < EFFECTS; i++) {
    const uint32_t row = top + (i * BLOCK_ROWS);
    memset(&fbPicture.colours[row], demo.cut ? look->cut : look->hues[i],
           BLOCK_ROWS);
    light(row + 1U, BLOCK_COLUMN, BLOCK_ROWS - 2U,
          i == demo.chosen ? CHOSEN_COLUMNS : BLOCK_COLUMNS);
  }
  for (uint32_t i = 0; i < GRAPH_COLUMNS; i++) {
    const uint32_t tickAt = i * demo.length / GRAPH_COLUMNS;
    const uint32_t rows =
        volumeAt(&effects[demo.chosen], tickAt) * ROWS_PER_LEVEL;
    if (rows == 0U) continue;
    light(top + GRAPH_ROWS - rows, GRAPH_COLUMN + i, tickAt < heard ? rows : 1U,
          1);
  }
  const uint32_t bar = top + GRAPH_ROWS + BAR_GAP;
  memset(&fbPicture.colours[bar], look->bar, BAR_ROWS);
  if (demo.barFrames != 0U) light(bar, GRAPH_COLUMN, BAR_ROWS, GRAPH_COLUMNS);
}

bool effectdemo_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard) {
  (void)image;
  fb_start(rom, standard);
  effect_stop();
  memset(&demo, 0, sizeof(demo));
  joystick_init(&demo.joystick);
  choose(0);
  draw(standard);
  fb_show();
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void effectdemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  fb_copy();  // first: the picture and the sound of the last frame
  play(standard);
  if (demo.running) {
    demo.running = effect_playing();
    if (demo.running) demo.frames++;
  }
  fbPicture.sound = effect_frame(standard);
  draw(standard);
  fb_show();
  if (demo.barFrames != 0U) demo.barFrames--;
}
