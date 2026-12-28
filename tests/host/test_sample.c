// units: rp/src/sample.c rp/src/fb.c rp/src/fbconv.c rp/src/tvsetting.c
// The samples: where each line's goes and when, for PAL and NTSC, and how the
// clips that sound together are mixed.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "include/fb.h"
#include "include/frame.h"
#include "include/markpage.h"
#include "include/sample.h"
#include "include/sample_layout.h"
#include "include/sample_ntsc_layout.h"
#include "test.h"

#define EMPTY 0xEEU
#define LONG 1000U

volatile uint32_t vcsromFrameMarks;
uint32_t time_us_32(void) { return 0; }

static RomemulEntry rom[ROMEMUL_ROM_SIZE];
static uint8_t setAtBarrier;
// The samples are in, and the byte that shows them is still the old one.
void __dmb(void) { setAtBarrier = rom[MARKPAGE_SAMPLES]; }

static int8_t ramp[LONG];  // no two lines in a row the same level
static int8_t loud[LONG];
static int8_t low[LONG];
static const Clip rampClip = CLIP(ramp);
static const Clip loudClip = CLIP(loud);
static const Clip lowClip = CLIP(low);
static const int8_t shortSamples[] = {127, -127, 16};
static const Clip shortClip = CLIP(shortSamples);
static const int8_t onePal[312] = {[311] = 127};
static const Clip onePalClip = CLIP(onePal);
static const int8_t loopSamples[] = {16, 32, 48, 64, 80};
static const Clip loopClip = CLIP(loopSamples);

static uint32_t rampLevel(uint32_t i) { return i * 7U % 16U; }

static bool all(const uint8_t* levels, uint32_t count, uint32_t level) {
  for (uint32_t i = 0; i < count; i++) {
    if (levels[i] != level) return false;
  }
  return true;
}

static void places(tv_standard_t standard) {
  const uint32_t lines = tvFigures[standard].lines;
  const uint32_t rows = fb_rows();
  const uint32_t blank =
      standard == TV_PAL ? SAMPLE_BLANK_LINES : SAMPLE_NTSC_BLANK_LINES;
  const uint32_t vblank =
      standard == TV_PAL ? SAMPLE_VBLANK_LINES : SAMPLE_NTSC_VBLANK_LINES;
  CHECK_EQ((2U * rows) + blank + vblank, lines);
  sample_play(&rampClip);
  for (uint32_t frame = 0; frame < 2U; frame++) {
    memset(rom, EMPTY, sizeof(rom));
    const uint8_t old = frame == 0U ? 0U : SAMPLE_SET;
    rom[MARKPAGE_SAMPLES] = old;
    const uint8_t* const levels = sample_frame();
    CHECK_EQ(setAtBarrier, old);
    CHECK_EQ(rom[MARKPAGE_SAMPLES], frame == 0U ? SAMPLE_SET : 0U);
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < lines; i++) {
      const uint32_t level = rampLevel((frame * lines) + i);
      wrong += levels[i] != level;
      uint32_t at = 0;
      if (i < 2U * rows) {
        at = (i % 2U == 0U ? SAMPLE_A_OFFSET : SAMPLE_B_OFFSET) + (i / 2U);
      } else if (i < (2U * rows) + blank) {
        at = SAMPLE_BLANK_OFFSET + i - (2U * rows);
      } else {
        at = SAMPLE_VBLANK_OFFSET + rom[MARKPAGE_SAMPLES] + i - (2U * rows) -
             blank;
      }
      wrong += rom[at] != level;
    }
    CHECK_EQ(wrong, 0);
    uint32_t written = 0;
    for (uint32_t i = 0; i < ROMEMUL_ROM_SIZE; i++) written += rom[i] != EMPTY;
    CHECK_EQ(written, lines + 1U);  // and not a byte more
  }
  sample_stop();
}

int main(void) {
  for (uint32_t i = 0; i < LONG; i++) {
    ramp[i] = (int8_t)(((int)rampLevel(i) - 8) * 16);
    loud[i] = 100;
    low[i] = -100;
  }
  for (tv_standard_t standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    const uint32_t lines = tvFigures[standard].lines;
    memset(rom, EMPTY, sizeof(rom));
    fb_start(rom, standard);
    rom[MARKPAGE_SAMPLES] = 0;
    sample_start(rom, standard);
    CHECK_EQ(rom[SAMPLE_A_OFFSET], SAMPLE_SILENCE);
    CHECK_EQ(rom[SAMPLE_BLANK_OFFSET], SAMPLE_SILENCE);
    CHECK(all(sample_frame(), lines, SAMPLE_SILENCE));
    places(standard);
    CHECK(all(sample_frame(), lines, SAMPLE_SILENCE));

    // The nearest level, and silence after its end.
    sample_play(&shortClip);
    const uint8_t* levels = sample_frame();
    CHECK_EQ(levels[0], 15);
    CHECK_EQ(levels[1], 0);
    CHECK_EQ(levels[2], 9);
    CHECK(all(levels + 3, lines - 3U, SAMPLE_SILENCE));
    // One of a frame of PAL: on NTSC its end is in the next one.
    sample_play(&onePalClip);
    levels = sample_frame();
    CHECK_EQ(levels[lines - 1U], standard == TV_PAL ? 15 : 8);
    levels = sample_frame();
    CHECK_EQ(levels[49], standard == TV_PAL ? 8 : 15);

    // Together: added, and too loud is the last level, both ways.
    sample_play(&loudClip);
    CHECK_EQ(sample_frame()[0], 14);
    sample_play(&loudClip);
    CHECK_EQ(sample_frame()[0], 15);
    sample_play(&lowClip);
    CHECK_EQ(sample_frame()[0], 14);
    sample_stop();
    sample_play(&lowClip);
    sample_play(&lowClip);
    CHECK_EQ(sample_frame()[0], 0);
    // A fifth one, in place of the first that started: a low one of four.
    sample_play(&loudClip);
    sample_play(&loudClip);
    const uint32_t cut = vcsromSample.cut;
    CHECK_EQ(sample_frame()[0], 8);
    sample_play(&loudClip);
    CHECK_EQ(vcsromSample.cut, cut + 1U);
    CHECK_EQ(sample_frame()[0], 15);
    // It is what was started that counts, not its place: the other low one
    // next, and then the loud ones, in their order.
    sample_play(&loudClip);
    CHECK_EQ(vcsromSample.cut, cut + 2U);
    sample_play(&lowClip);
    CHECK_EQ(sample_frame()[0], 15);
    sample_play(&lowClip);
    CHECK_EQ(sample_frame()[0], 8);
    sample_play(&lowClip);
    CHECK_EQ(sample_frame()[0], 0);
    sample_stop();
    CHECK(all(sample_frame(), lines, SAMPLE_SILENCE));

    // The music: on and on, with no hole at its end, whatever starts over it.
    sample_loop(&loopClip);
    uint32_t wrong = 0;
    for (uint32_t frame = 0; frame < 3U; frame++) {
      levels = sample_frame();
      for (uint32_t i = 0; i < lines; i++) {
        wrong += levels[i] != 9U + (((frame * lines) + i) % 5U);
      }
    }
    CHECK_EQ(wrong, 0);
    const uint32_t cuts = vcsromSample.cut;
    for (uint32_t i = 0; i < SAMPLE_VOICES; i++) sample_play(&shortClip);
    CHECK_EQ(vcsromSample.cut, cuts);
    sample_play(&shortClip);
    CHECK_EQ(vcsromSample.cut, cuts + 1U);
    levels = sample_frame();
    CHECK_EQ(levels[1], 0);  // four of them, over the music's
    CHECK_EQ(levels[3], 9U + (((3U * lines) + 3U) % 5U));
    sample_loop(&loopClip);  // another: from its beginning
    CHECK_EQ(sample_frame()[0], 9);
    sample_stop();
    CHECK(all(sample_frame(), lines, SAMPLE_SILENCE));

    // A frame with no samples of its own is counted, once for each.
    const uint32_t late = vcsromSample.late;
    vcsromFrameMarks++;
    (void)sample_frame();
    CHECK_EQ(vcsromSample.late, late);
    vcsromFrameMarks += 3;
    (void)sample_frame();
    CHECK_EQ(vcsromSample.late, late + 2U);
  }
  TEST_END();
}
