/**
 * File: sample.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Recorded sounds over the framebuffer (see sample.h). A frame of
 * samples goes where fbsoundrom.asm's lines read them: the picture's, then
 * overscan's and VSYNC's, and at last the next VBLANK's, in the set that is not
 * playing now.
 */

#include "include/sample.h"

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "hardware/sync.h"
#include "include/fb.h"
#include "include/frame.h"
#include "include/markpage.h"
#include "include/sample_layout.h"
#include "include/sample_ntsc_layout.h"
#include "pico/stdlib.h"

#define MAX_LINES 312U  // PAL's
#define SAMPLE_BITS 8
#define LEVEL_BITS 4
#define LEVEL_MAX 15

static_assert(SAMPLE_A_OFFSET == SAMPLE_NTSC_A_OFFSET &&
                  SAMPLE_B_OFFSET == SAMPLE_NTSC_B_OFFSET &&
                  SAMPLE_BLANK_OFFSET == SAMPLE_NTSC_BLANK_OFFSET &&
                  SAMPLE_VBLANK_OFFSET == SAMPLE_NTSC_VBLANK_OFFSET &&
                  SAMPLE_SET == SAMPLE_NTSC_SET,
              "the samples' places are the same on both standards");

static const struct {
  uint32_t blankLines;
  uint32_t vblankLines;
} shapes[TV_STANDARDS] = {
    [TV_PAL] = {SAMPLE_BLANK_LINES, SAMPLE_VBLANK_LINES},
    [TV_NTSC] = {SAMPLE_NTSC_BLANK_LINES, SAMPLE_NTSC_VBLANK_LINES}};

typedef struct {
  const Clip* clip;  // NULL: free
  uint32_t at;       // the next of its samples
  uint32_t order;    // of its start among the others'
} Voice;

static Voice voices[SAMPLE_VOICES];
static Voice music;  // the one that loops
static uint32_t started;
static int16_t sums[MAX_LINES];
static uint8_t levels[MAX_LINES];
static RomemulEntry* served;
static tv_standard_t tvStandard;
static uint32_t lastMark;
volatile SampleState vcsromSample;

// The levels, in the order the 6507 plays them, each in its place.
static void put(void) {
  const uint32_t rows = fb_rows();
  const uint8_t* next = levels;
  for (uint32_t row = 0; row < rows; row++) {
    served[SAMPLE_A_OFFSET + row] = *next++;
    served[SAMPLE_B_OFFSET + row] = *next++;
  }
  memcpy(served + SAMPLE_BLANK_OFFSET, next, shapes[tvStandard].blankLines);
  next += shapes[tvStandard].blankLines;
  const uint8_t set = served[MARKPAGE_SAMPLES] == 0U ? (uint8_t)SAMPLE_SET : 0U;
  memcpy(served + SAMPLE_VBLANK_OFFSET + set, next,
         shapes[tvStandard].vblankLines);
  __dmb();  // the samples before the byte that shows them
  served[MARKPAGE_SAMPLES] = set;
}

void sample_start(RomemulEntry* rom, tv_standard_t standard) {
  served = rom;
  tvStandard = standard;
  sample_stop();
  memset(levels, SAMPLE_SILENCE, sizeof(levels));
  put();
  lastMark = vcsromFrameMarks;
}

void sample_play(const Clip* clip) {
  Voice* voice = &voices[0];
  for (uint32_t i = 0; i < SAMPLE_VOICES && voice->clip != NULL; i++) {
    if (voices[i].clip == NULL || voices[i].order < voice->order) {
      voice = &voices[i];
    }
  }
  if (voice->clip != NULL) vcsromSample.cut++;
  *voice = (Voice){.clip = clip, .order = started++};
}

void sample_loop(const Clip* clip) { music = (Voice){.clip = clip}; }

void sample_stop(void) {
  memset(voices, 0, sizeof(voices));
  music.clip = NULL;
}

const uint8_t* sample_frame(void) {
  const uint32_t start = time_us_32();
  const uint32_t lines = tvFigures[tvStandard].lines;
  memset(sums, 0, sizeof(sums));
  for (uint32_t line = 0; music.clip != NULL && line < lines; line++) {
    sums[line] = music.clip->samples[music.at++];
    if (music.at >= music.clip->count) music.at = 0;
  }
  for (uint32_t i = 0; i < SAMPLE_VOICES; i++) {
    Voice* const voice = &voices[i];
    if (voice->clip == NULL) continue;
    for (uint32_t line = 0; line < lines && voice->at < voice->clip->count;
         line++) {
      sums[line] = (int16_t)(sums[line] + voice->clip->samples[voice->at++]);
    }
    if (voice->at >= voice->clip->count) voice->clip = NULL;
  }
  // To the nearest of the 16 levels; what is too loud stays at the last one.
  const int step = 1 << (SAMPLE_BITS - LEVEL_BITS);
  for (uint32_t line = 0; line < lines; line++) {
    const int raised = sums[line] + (step / 2) + ((int)SAMPLE_SILENCE * step);
    const int level = raised < 0 ? 0 : raised / step;
    levels[line] = (uint8_t)(level > LEVEL_MAX ? LEVEL_MAX : level);
  }
  put();
  const uint32_t mark = vcsromFrameMarks;
  if (mark - lastMark > 1U) vcsromSample.late += mark - lastMark - 1U;
  lastMark = mark;
  vcsromSample.frames++;
  const uint32_t took = time_us_32() - start;
  if (took > vcsromSample.maxUs) vcsromSample.maxUs = took;
  return levels;
}
