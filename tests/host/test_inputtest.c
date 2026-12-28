// units: rp/src/inputtest.c rp/src/input.c rp/src/tvsetting.c
// defines: -DVCSROM_INPUT=1
// The input test: each input by its name, the bytes, the frames missed, and
// fire's presses, seen in every frame and ten times a second.
#include "test.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "include/input.h"
#include "include/inputtest.h"
#include "include/text.h"

volatile uint32_t vcsromFrameMarks;  // frame.c's

static bool textStarts;
static uint32_t screens;
static char lines[TEXT_LINES][33];
bool text_start(RomemulEntry* rom, const uint8_t* image) {
  (void)rom;
  (void)image;
  return textStarts;
}
bool text_show(const TextScreen* screen) {
  CHECK_EQ(screen->columns, 32);
  for (int i = 0; i < TEXT_LINES; i++) {
    const char* line = screen->lines[i] != NULL ? screen->lines[i] : "";
    CHECK(strlen(line) <= 32);
    (void)snprintf(lines[i], sizeof(lines[i]), "%s", line);
  }
  screens++;
  return true;
}

#define NONE 0xFFU
#define NO_FIRE 0xC0U
#define FIRE 0x40U
#define FIRE_1 0x80U  // player 1's

static uint8_t counter;
static void frame(uint8_t swcha, uint8_t fire, uint8_t swchb) {
  vcsromFrameMarks++;
  input_take(WINDOW_SWCHA_PAGE, swcha);
  input_take(WINDOW_FIRE_PAGE, fire);
  input_take(WINDOW_SWCHB_PAGE, swchb);
  input_take(WINDOW_FRAME_PAGE, ++counter);
  for (int turn = 0; turn < 3; turn++) inputtest_poll();
}
static void fires(uint8_t fire, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) frame(NONE, fire, NONE);
}
static void line(int number, const char* want) {
  CHECK(strcmp(lines[number], want) == 0);
  if (strcmp(lines[number], want) != 0) {
    printf("line %d: '%s', not '%s'\n", number, lines[number], want);
  }
}

static void begin(tv_standard_t standard) {
  memset((void*)&vcsromInput, 0, sizeof(vcsromInput));
  textStarts = true;
  CHECK(inputtest_start(NULL, NULL, standard));
}

static void names(void) {
  static const struct {
    uint8_t swcha, fire, swchb;
    int line;
    const char* want;
  } alone[] = {{0xEF, NO_FIRE, NONE, 2, "Player 0 up   -    -    -     - "},
               {0xDF, NO_FIRE, NONE, 2, "Player 0  - down   -    -     - "},
               {0xBF, NO_FIRE, NONE, 2, "Player 0  -   -  left   -     - "},
               {0x7F, NO_FIRE, NONE, 2, "Player 0  -   -    -  right   - "},
               {NONE, 0x40, NONE, 2, "Player 0  -   -    -    -   fire"},
               {0xFE, NO_FIRE, NONE, 3, "Player 1 up   -    -    -     - "},
               {0xFD, NO_FIRE, NONE, 3, "Player 1  - down   -    -     - "},
               {0xFB, NO_FIRE, NONE, 3, "Player 1  -   -  left   -     - "},
               {0xF7, NO_FIRE, NONE, 3, "Player 1  -   -    -  right   - "},
               {NONE, 0x80, NONE, 3, "Player 1  -   -    -    -   fire"},
               {NONE, NO_FIRE, 0xFE, 4, "Console  reset   -"},
               {NONE, NO_FIRE, 0xFD, 4, "Console    -   select"},
               {NONE, NO_FIRE, 0xF7, 5, "Switches b/w     left A  right A"},
               {NONE, NO_FIRE, 0xBF, 5, "Switches colour  left B  right A"},
               {NONE, NO_FIRE, 0x7F, 5, "Switches colour  left A  right B"}};
  static const char* const idle[] = {[2] = "Player 0  -   -    -    -     - ",
                                     [3] = "Player 1  -   -    -    -     - ",
                                     [4] = "Console    -     -",
                                     [5] = "Switches colour  left A  right A"};
  for (size_t i = 0; i < sizeof(alone) / sizeof(alone[0]); i++) {
    frame(alone[i].swcha, alone[i].fire, alone[i].swchb);
    for (int n = 2; n < 6; n++) {
      line(n, n == alone[i].line ? alone[i].want : idle[n]);
    }
  }
  frame(0xA5, 0x40, 0x3F);
  line(6, "SWCHA $A5  FIRE $40  SWCHB $3F");
}

static void presses(tv_standard_t standard) {
  const uint32_t rate = tvFigures[standard].framesPerSec;
  const uint32_t look = rate / 10U;
  // Down since the menu: not a press.
  fires(FIRE, 2U * look);
  line(9, "Fire pressed 0 times");
  line(10, "Seen 10 times a second: 0");
  fires(NO_FIRE, look);
  // Long ones: both see them, and once each.
  for (int i = 0; i < 3; i++) {
    fires(FIRE, 2U * look);
    fires(NO_FIRE, 2U * look);
  }
  line(9, "Fire pressed 3 times");
  line(10, "Seen 10 times a second: 3");
  // Player 1's are not player 0's, alone or in the same frame.
  fires(FIRE_1, 2U * look);
  fires(NO_FIRE, 2U * look);
  line(9, "Fire pressed 3 times");
  line(10, "Seen 10 times a second: 3");
  fires(FIRE & FIRE_1, 2U * look);
  fires(NO_FIRE, 2U * look);
  line(9, "Fire pressed 4 times");
  line(10, "Seen 10 times a second: 4");
  // Between two looks: one of them is lost.
  while (vcsromInput.sets % look != 0U) fires(NO_FIRE, 1);
  fires(FIRE, 2);
  fires(NO_FIRE, look);
  line(9, "Fire pressed 5 times");
  line(10, "Seen 10 times a second: 4");
}

static void counts(tv_standard_t standard) {
  const uint32_t rate = tvFigures[standard].framesPerSec;
  const uint32_t before = screens;
  while (vcsromInput.sets % rate != 0U) fires(NO_FIRE, 1);
  CHECK(screens - before <= 1U);
  const uint32_t shown = screens;
  fires(NO_FIRE, rate);
  CHECK_EQ(screens, shown + 1U);  // nothing changes: once a second
  char want[40];
  (void)snprintf(want, sizeof(want), "Frames %lu  missed 0",
                 (unsigned long)vcsromInput.sets);
  line(8, want);
  counter = (uint8_t)(counter + 3U);  // three frames that never came
  frame(0xEF, NO_FIRE, NONE);
  (void)snprintf(want, sizeof(want), "Frames %lu  missed 3",
                 (unsigned long)vcsromInput.sets);
  line(8, want);
}

int main(void) {
  CHECK(!inputtest_start(NULL, NULL, TV_PAL));
  CHECK_EQ(screens, 0);
  for (tv_standard_t standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    begin(standard);
    line(0, "WHAT YOUR PROGRAM RECEIVES");
    line(2, "Player 0  -   -    -    -     - ");
    line(8, "Frames 0  missed 0");
    presses(standard);
    counts(standard);
    begin(standard);
    names();
  }
  TEST_END();
}
