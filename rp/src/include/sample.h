/**
 * File: sample.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Recorded sounds, over the framebuffer (fb.h) served with
 * fbsoundrom.asm's ROM: the 2600 plays a sample on every line of the TV, and
 * the board mixes the clips that sound. tools/dev/clip.py makes a clip of a WAV
 * file. The page: docs/samples.md.
 *
 *   if (frame_poll()) {
 *     fb_copy();
 *     sample_frame();                  // right after it, once in every frame
 *     if (hit) sample_play(&snare);    // when it happens
 *     ...
 *   }
 */

#ifndef SAMPLE_H
#define SAMPLE_H

#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// How many clips can sound at once, beside the one that loops.
#define SAMPLE_VOICES 4U
#define SAMPLE_SILENCE 8U  // the level when none does: the middle

// A sound: a signed sample for each line of the TV, 15,557 a second on PAL and
// 15,700 on NTSC. It must stay: the player keeps no copy.
typedef struct {
  const int8_t* samples;
  uint32_t count;
} Clip;

#define CLIP(table) {.samples = (table), .count = sizeof(table)}

// Read over SWD.
typedef struct {
  uint32_t frames;  // of samples written
  uint32_t late;    // frames that had none of their own: the last one's again
  uint32_t cut;     // clips stopped before their end for another
  uint32_t maxUs;   // the longest sample_frame()
} SampleState;
extern volatile SampleState vcsromSample;

// Once, after fb_start() and with the same arguments: silence.
void sample_start(RomemulEntry* rom, tv_standard_t standard);

// It sounds from the next sample_frame() on, with the others that do. When
// there are SAMPLE_VOICES already, in place of the one that started first.
void sample_play(const Clip* clip);

// The music: from the next sample_frame() on, under the others, and at its end
// it starts again. sample_play() never takes its place, only another
// sample_loop().
void sample_loop(const Clip* clip);

// Silence, whatever sounds, the music too.
void sample_stop(void);

// The next frame of sound, written in the ROM: right after fb_copy(), and once
// in every frame, also in silence. It returns the frame's levels, 0-15, one for
// each of tvFigures[standard].lines.
const uint8_t* sample_frame(void);

#endif  // SAMPLE_H
