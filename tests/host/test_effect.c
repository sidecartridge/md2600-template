// units: rp/src/effect.c rp/src/tvsetting.c
// The sound effects: how long each step is on PAL and on NTSC, and which effect
// stays when two want the channel.
#include <stdbool.h>
#include <stdint.h>

#include "include/effect.h"
#include "test.h"

static tv_standard_t standard;

static const EffectStep steps[] = {
    {4, 10, 12, 1}, {8, 20, 0, 3}, {12, 31, 5, 6}};
static const Effect effect = EFFECT(steps, 1);
static const EffectStep shortSteps[] = {{12, 24, 3, 1}};
static const Effect lesser = EFFECT(shortSteps, 0);
static const Effect equal = EFFECT(shortSteps, 1);
static const Effect greater = EFFECT(shortSteps, 255);
static EffectStep manySteps[255];

// How many frames in a row have this sound.
static uint32_t hold(const EffectStep* step) {
  for (uint32_t frames = 0;; frames++) {
    if (!effect_playing()) return frames;
    const FbSound sound = effect_frame(standard);
    if (sound.audc != step->audc || sound.audf != step->audf ||
        sound.audv != step->audv) {
      return frames;
    }
  }
}
static bool silent(void) {
  const FbSound sound = effect_frame(standard);
  return !effect_playing() && sound.audv == 0U && sound.audc == 0U &&
         sound.audf == 0U;
}
// All the frames of what plays.
static uint32_t length(void) {
  uint32_t frames = 0;
  for (; effect_playing() && frames < 100000U; frames++) {
    (void)effect_frame(standard);
  }
  return frames;
}

int main(void) {
  CHECK_EQ(effect.count, 3);
  for (standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    const bool pal = standard == TV_PAL;
    effect_stop();
    CHECK(silent());
    // Its steps in order. hold() takes the next one's first frame with it.
    CHECK(effect_play(&effect));
    CHECK_EQ(hold(&steps[0]), pal ? 1 : 2);
    CHECK_EQ(hold(&steps[1]) + 1U, 3);
    CHECK_EQ(hold(&steps[2]) + 1U, pal ? 6 : 7);
    CHECK(silent());
    // A second is a second: 10 ticks, 200 ms; and the longest there can be.
    CHECK(effect_play(&effect));
    CHECK_EQ(length(), pal ? 10 : 12);
    for (uint32_t i = 0; i < 255U; i++) {
      manySteps[i] = (EffectStep){4, 1, 1, 255};
    }
    static const Effect longest = EFFECT(manySteps, 0);
    CHECK_EQ(longest.count, 255);
    CHECK(effect_play(&longest));
    CHECK_EQ(length(), pal ? 65025 : 78030);
    CHECK(silent());

    // A lesser one does not cut it, nor moves it; an equal one starts at once,
    // and so does itself, again.
    CHECK(effect_play(&effect));
    (void)effect_frame(standard);
    (void)effect_frame(standard);
    const uint32_t played = vcsromEffect.played;
    const uint32_t refused = vcsromEffect.refused;
    CHECK(!effect_play(&lesser));
    CHECK_EQ(vcsromEffect.refused, refused + 1U);
    CHECK_EQ(vcsromEffect.played, played);
    CHECK_EQ(length(), pal ? 8 : 10);
    CHECK(effect_play(&effect));
    (void)effect_frame(standard);
    CHECK(effect_play(&effect));
    CHECK_EQ(length(), pal ? 10 : 12);
    CHECK(effect_play(&effect));
    CHECK(effect_play(&equal));
    CHECK_EQ(effect_frame(standard).audc, 12);
    CHECK(effect_play(&effect));
    CHECK(effect_play(&greater));
    CHECK(!effect_play(&effect));
    // What is over is in nobody's way.
    (void)length();
    CHECK(effect_play(&lesser));
    effect_stop();
    CHECK(silent());
  }
  TEST_END();
}
