/**
 * File: effect.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A game's sound effects, on the 2600's channel 0, or 1 beside
 * the samples (sample.h): an effect is a table of steps, played one at a time,
 * and one that matters is not cut by one that does not. It gives the sound of
 * each frame, for the framebuffer (fb.h). The page: docs/sound.md.
 *
 *   static const EffectStep eatSteps[] = {{4, 15, 12, 4}, {4, 11, 8, 10}};
 *   static const Effect eat = EFFECT(eatSteps, 1);
 *
 *   effect_play(&eat);                              // when it happens
 *   fbPicture.sound = effect_frame(standard);       // once in every frame
 */

#ifndef EFFECT_H
#define EFFECT_H

#include <stdbool.h>
#include <stdint.h>

#include "fb.h"
#include "tvsetting.h"

#define EFFECT_TICKS_PER_S 50U  // on PAL and on NTSC

typedef struct {
  uint8_t audc;   // the kind of sound, 0-15
  uint8_t audf;   // how low it is, 0-31
  uint8_t audv;   // its volume, 0-15: 0 is a silence inside the effect
  uint8_t ticks;  // how long, in fiftieths of a second: 1 or more
} EffectStep;

typedef struct {
  const EffectStep* steps;
  uint8_t count;
  uint8_t priority;  // the higher, the more it matters
} Effect;

// An Effect of an array of steps: 255 of them at most.
#define EFFECT(table, importance)               \
  {.steps = (table),                            \
   .count = sizeof(table) / sizeof((table)[0]), \
   .priority = (importance)}

// Read over SWD.
typedef struct {
  uint32_t played;   // effects started
  uint32_t refused;  // not started: a more important one was playing
} EffectState;
extern volatile EffectState vcsromEffect;

// It starts with the next effect_frame(), in place of the one that is playing,
// and says so; or false, and nothing changes, if that one matters more. The
// effect and its steps must stay: it keeps no copy.
bool effect_play(const Effect* effect);

// Silence, whatever is playing.
void effect_stop(void);

// Whether the next effect_frame() has a sound.
bool effect_playing(void);

// The sound of this frame, silence when nothing plays: once in every frame, or
// the effects last longer.
FbSound effect_frame(tv_standard_t standard);

#endif  // EFFECT_H
