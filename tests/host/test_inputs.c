// units: rp/src/input.c
// defines: -DVCSROM_INPUT=1
// The input windows: which reads make a set, and its age.
#include <stdbool.h>
#include <stdint.h>

#include "include/input.h"
#include "test.h"

volatile uint32_t vcsromFrameMarks;  // frame.c's

#define NONE 0xFFU
#define NO_FIRE 0xC0U

static uint8_t counter;

// A frame of the 2600's: the mark, then the four reads.
static void frame(uint8_t swcha, uint8_t fire, uint8_t swchb) {
  vcsromFrameMarks++;
  input_take(WINDOW_SWCHA_PAGE, swcha);
  input_take(WINDOW_FIRE_PAGE, fire);
  input_take(WINDOW_SWCHB_PAGE, swchb);
  input_take(WINDOW_FRAME_PAGE, ++counter);
}

static void sets(void) {
  InputSet in;
  CHECK(!input_get(&in));

  // Nothing is published before FRAME, and then all of it.
  input_take(WINDOW_SWCHA_PAGE, 0x7F);
  input_take(WINDOW_FIRE_PAGE, 0x40);
  input_take(WINDOW_SWCHB_PAGE, 0x0A);
  CHECK(!input_get(&in));
  input_take(WINDOW_FRAME_PAGE, 0xFE);
  CHECK(input_get(&in));
  CHECK_EQ(in.swcha, 0x7F);
  CHECK_EQ(in.fire, 0x40);
  CHECK_EQ(in.swchb, 0x0A);
  CHECK_EQ(in.frame, 0xFE);

  // A set with a value missing leaves the last one, and nothing of it stays
  // for the next.
  input_take(WINDOW_SWCHA_PAGE, 0x00);
  input_take(WINDOW_FIRE_PAGE, 0x00);
  input_take(WINDOW_FRAME_PAGE, 0xFF);
  input_take(WINDOW_SWCHB_PAGE, 0x00);
  input_take(WINDOW_FRAME_PAGE, 0x00);
  CHECK_EQ(vcsromInput.partial, 2);
  CHECK_EQ(vcsromInput.sets, 1);
  CHECK(input_get(&in));
  CHECK_EQ(in.swcha, 0x7F);

  // The two frames above are counted when the next set comes, across the
  // counter's wrap.
  counter = 0x00;
  frame(NONE, NO_FIRE, NONE);
  CHECK_EQ(vcsromInput.missedFrames, 2);
  CHECK_EQ(vcsromInput.sets, 2);

  // A page that is no window's is not taken.
  input_take(0xCU, 0x00);
  input_take(0x7U, 0x00);
  CHECK_EQ(vcsromInput.reads[0] + vcsromInput.reads[1] + vcsromInput.reads[2] +
               vcsromInput.reads[3],
           13);

  // Its age, in the console's frames.
  CHECK_EQ(input_staleFrames(), 0);
  vcsromFrameMarks += 3;
  CHECK_EQ(input_staleFrames(), 3);
}

int main(void) {
  sets();
  TEST_END();
}
