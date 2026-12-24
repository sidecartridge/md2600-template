// units: rp/src/joystick.c
/* From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
 * tests/host/test_joystick.c at commit a0dd028. Changed: the source's path. */
/* joystick.c: the 2600's joystick as Booster's five inputs, from the sets the
 * menu ROM sends once a frame: a press told once, a direction held repeating
 * after a delay at a pace counted in the console's frames, the button never
 * repeating; nothing told before the first set or for a button held when the
 * sets start; everything released when they stop. */
#include "include/joystick.h"
#include "test.h"

// SWCHA and the fire buttons as the 6507 reads them: 0 pressed.
enum {
  NONE_SWCHA = 0xFF,
  UP_SWCHA = 0xEF,     // bit 4 low
  DOWN_SWCHA = 0xDF,   // bit 5 low
  LEFT_SWCHA = 0xBF,   // bit 6 low
  RIGHT_SWCHA = 0x7F,  // bit 7 low
  P1_UP_SWCHA = 0xFE,  // player 1's up: not Booster's
  NONE_FIRE = 0xC0,
  FIRE_P0 = 0x40,  // bit 7 low
  FIRE_P1 = 0x80,  // bit 6 low: player 1's button
};

static int told(joystick_t *joy) {
  int count = 0;
  while (joystick_next(joy) != 0) count++;
  return count;
}

int main(void) {
  joystick_t joy;
  uint8_t frame = 10;

  // Before any set: nothing
  joystick_init(&joy);
  CHECK_EQ(joystick_next(&joy), 0);

  // A button held when the sets start is not a press
  joystick_set(&joy, UP_SWCHA, FIRE_P0, frame++);
  CHECK_EQ(joystick_next(&joy), 0);
  joystick_set(&joy, UP_SWCHA, FIRE_P0, frame++);
  CHECK_EQ(joystick_next(&joy), 0);
  // released, then pushed again: a press each
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, frame++);
  CHECK_EQ(joystick_next(&joy), 0);
  joystick_set(&joy, UP_SWCHA, NONE_FIRE, frame++);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_UP);
  CHECK_EQ(joystick_next(&joy), 0);
  joystick_set(&joy, NONE_SWCHA, FIRE_P0, frame++);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_FIRE);
  CHECK_EQ(joystick_next(&joy), 0);

  // The same set twice (the same frame): told once
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, frame++);
  joystick_set(&joy, DOWN_SWCHA, NONE_FIRE, frame);
  joystick_set(&joy, DOWN_SWCHA, NONE_FIRE, frame);
  CHECK_EQ(told(&joy), 1);

  // The button held: no repeat, however long
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, ++frame);
  joystick_set(&joy, NONE_SWCHA, FIRE_P0, ++frame);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_FIRE);
  for (int i = 0; i < 100; i++) joystick_set(&joy, NONE_SWCHA, FIRE_P0, ++frame);
  CHECK_EQ(joystick_next(&joy), 0);

  // A direction held: one press, then after the delay one every few frames
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, ++frame);
  joystick_set(&joy, RIGHT_SWCHA, NONE_FIRE, ++frame);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_RIGHT);
  int repeats = 0;
  for (int i = 1; i < JOYSTICK_REPEAT_DELAY; i++) {
    joystick_set(&joy, RIGHT_SWCHA, NONE_FIRE, ++frame);
    repeats += told(&joy);
  }
  CHECK_EQ(repeats, 0);  // nothing before the delay
  for (int i = 0; i < 10 * JOYSTICK_REPEAT_EVERY; i++) {
    joystick_set(&joy, RIGHT_SWCHA, NONE_FIRE, ++frame);
    repeats += told(&joy);
  }
  CHECK(repeats >= 9 && repeats <= 11);  // one every REPEAT_EVERY frames

  // Sets that skip frames (a slow turn of the loop): at most one repeat a set
  for (int i = 0; i < 5; i++) {
    frame = (uint8_t)(frame + 30);
    joystick_set(&joy, RIGHT_SWCHA, NONE_FIRE, frame);
    CHECK_EQ(told(&joy), 1);
  }

  // Two directions at once: both told, up first
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, ++frame);
  joystick_set(&joy, (uint8_t)(LEFT_SWCHA & UP_SWCHA), NONE_FIRE, ++frame);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_UP);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_LEFT);
  CHECK_EQ(joystick_next(&joy), 0);

  // Player 1 is not Booster's
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, ++frame);
  joystick_set(&joy, P1_UP_SWCHA, FIRE_P1, ++frame);
  CHECK_EQ(joystick_next(&joy), 0);

  // The frame counter wraps from 255 to 0: still a new set
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, 255);
  joystick_set(&joy, UP_SWCHA, NONE_FIRE, 0);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_UP);

  // The sets stop: released, and a button held when they start again is not
  // a press
  joystick_set(&joy, DOWN_SWCHA, NONE_FIRE, 1);
  joystick_stop(&joy);
  CHECK_EQ(joystick_next(&joy), 0);
  joystick_set(&joy, DOWN_SWCHA, NONE_FIRE, 50);
  joystick_set(&joy, DOWN_SWCHA, NONE_FIRE, 51);
  CHECK_EQ(joystick_next(&joy), 0);
  joystick_set(&joy, NONE_SWCHA, NONE_FIRE, 52);
  joystick_set(&joy, DOWN_SWCHA, NONE_FIRE, 53);
  CHECK_EQ(joystick_next(&joy), JOYSTICK_DOWN);

  TEST_END();
}
