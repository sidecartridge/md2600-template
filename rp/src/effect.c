/**
 * File: effect.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A game's sound effects (see effect.h).
 */

#include "include/effect.h"

#include <stddef.h>

static struct {
  const Effect* effect;  // NULL: nothing plays
  uint32_t step;
  uint32_t ticks;  // of the step, gone
  uint32_t part;   // of a tick, in frames a second
} now;
volatile EffectState vcsromEffect;

bool effect_play(const Effect* effect) {
  if (now.effect != NULL && now.effect->priority > effect->priority) {
    vcsromEffect.refused++;
    return false;
  }
  now.effect = effect;
  now.step = now.ticks = now.part = 0;
  vcsromEffect.played++;
  return true;
}

void effect_stop(void) { now.effect = NULL; }

bool effect_playing(void) { return now.effect != NULL; }

FbSound effect_frame(tv_standard_t standard) {
  if (now.effect == NULL) return (FbSound){0};
  const EffectStep* const step = &now.effect->steps[now.step];
  const FbSound sound = {
      .audc = step->audc, .audf = step->audf, .audv = step->audv};
  // Five ticks in six frames of NTSC, one in each of PAL.
  now.part += EFFECT_TICKS_PER_S;
  if (now.part >= tvFigures[standard].framesPerSec) {
    now.part -= tvFigures[standard].framesPerSec;
    if (++now.ticks >= step->ticks) {
      now.ticks = 0;
      if (++now.step >= now.effect->count) now.effect = NULL;
    }
  }
  return sound;
}
