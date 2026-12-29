// units: rp/src/digits.c rp/src/fb.c rp/src/fbconv.c rp/src/effect.c rp/src/tvsetting.c
// Snake's rules, with no console, for PAL and NTSC: the game itself is in here,
// to see its state, and is played to its end by itself.
#include <stdbool.h>
#include <stdint.h>

#include "../../rp/src/snake.c"
#include "test.h"

static RomemulEntry rom[ROMEMUL_ROM_SIZE];
uint32_t time_us_32(void) { return 0; }

#define STICK_UP 0xEFU
#define STICK_DOWN 0xDFU
#define STICK_LEFT 0xBFU
#define STICK_RIGHT 0x7FU
#define NONE 0xFFU
static InputSet held = {.swcha = NONE, .fire = NONE, .swchb = NONE};
static uint32_t stale;
static bool sending = true;     // the 2600 has sent a set
static uint32_t copiedAtInput;  // the pictures copied when the rules began
bool input_get(InputSet* set) {
  copiedAtInput = vcsromFb.copied;
  if (sending) *set = held;
  return sending;
}
uint32_t input_staleFrames(void) { return stale; }

static tv_standard_t standard;
static void frames(uint8_t swcha, uint32_t count) {
  held.swcha = swcha;
  while (count-- > 0) snake_frame(rom, standard);
}
static uint32_t head(void) {
  return body[(game.tail + game.length - 1U) % PLACES_MAX];
}
// A step with the stick held so, and the food where it is told.
static void stepTo(uint8_t swcha, uint32_t food) {
  const uint32_t before = head();
  game.food = food;
  for (uint32_t i = 0; i < 20 && head() == before && game.state == PLAYING;
       i++) {
    frames(swcha, 1);
  }
}
static void start(void) {
  held = (InputSet){.swcha = NONE, .fire = NONE, .swchb = NONE};
  CHECK(snake_start(rom, NULL, standard));
  frames(NONE, 5);
  held.fire = 0x7FU;
  frames(NONE, 1);
  held.fire = NONE;
  CHECK_EQ(game.state, PLAYING);
}

// The picture against the state: the score, the walls, the snake and the food
// in their cells, and nothing else.
static uint32_t wrongCells(void) {
  static const Digits place = {
      .row = 5, .column = 1, .count = 3, .dotRows = DIGITS_TALL};
  static FbPicture now;
  static FbPicture score;  // by itself: its digits are test_digits.c's
  now = fbPicture;
  memset(&fbPicture, 0, sizeof(fbPicture));
  digits_draw(&place, game.score, 1);
  score = fbPicture;
  fbPicture = now;
  uint32_t wrong = 0;
  for (uint32_t row = 0; row < fb_rows(); row++) {
    for (uint32_t column = 0; column < FB_COLUMNS; column++) {
      bool lit = score.cells[row][column] != 0;
      if (row >= 21 && row < 21 + (game.height * 3) && column >= 1 &&
          column < 39) {
        const uint32_t down = (row - 21) / 3;
        const uint32_t place = (down * 38) + column - 1;
        lit =
            column == 1 || column == 38 || down == 0 || down == game.height - 1;
        for (uint32_t i = 0; i < game.length; i++) {
          lit |= body[(game.tail + i) % PLACES_MAX] == place &&
                 (row - 21) % 3 != 2;
        }
        lit |= game.state == PLAYING && game.food == place;
      }
      wrong += (fbPicture.cells[row][column] != 0) != lit;
    }
  }
  return wrong;
}

static void rules(uint32_t framesPerSec) {
  const bool pal = standard == TV_PAL;
  // It waits, and a button held since the menu does not start it.
  held.fire = 0x7FU;
  CHECK(snake_start(rom, NULL, standard));
  sending = false;  // as in the first frame
  frames(NONE, 1);
  sending = true;
  frames(NONE, 50);
  CHECK_EQ(game.state, WAITING);
  CHECK_EQ(wrongCells(), 0);
  CHECK_EQ(game.height, pal ? 29 : 23);
  CHECK_EQ(fbPicture.colours[5], pal ? 0x2E : 0x1E);
  CHECK_EQ(fbPicture.colours[21], pal ? 0x2A : 0x1A);
  CHECK_EQ(fbPicture.colours[fb_rows() - 6U], pal ? 0x5A : 0xCA);
  held.fire = NONE;
  frames(NONE, 1);
  frames(STICK_UP, 1);
  CHECK_EQ(game.state, PLAYING);
  CHECK_EQ(game.wanted, UP);

  // The last picture goes in before the rules: later, the screen tears.
  const uint32_t copied = vcsromFb.copied;
  frames(NONE, 1);
  CHECK_EQ(copiedAtInput, copied + 1U);

  // As many steps in 2 seconds on any standard, and their sound.
  start();
  uint32_t first = head();
  game.food = 0;
  frames(NONE, framesPerSec * 2);
  CHECK_EQ(head() - first, 12);
  CHECK_EQ(fbPicture.sound.audc, 12);

  // Faster by one step a second for every four foods, up to 16.
  start();
  first = head();
  game.score = 7;
  frames(NONE, framesPerSec);
  CHECK_EQ(head() - first, 7);
  start();
  first = head();
  game.score = 1000;
  frames(NONE, framesPerSec);
  CHECK_EQ(head() - first, 16);

  // Not back over its neck, nor by two turns between two steps.
  start();
  first = head();
  stepTo(STICK_LEFT, 0);
  CHECK_EQ(head() - first, 1);
  frames(STICK_UP, 1);
  stepTo(STICK_LEFT, 0);
  CHECK_EQ(head(), first + 1U - 38U);
  CHECK_EQ(game.state, PLAYING);

  // A food: a point, its sound, and three longer in as many steps.
  start();
  stepTo(NONE, head() + 1U);
  CHECK_EQ(game.score, 1);
  CHECK_EQ(fbPicture.sound.audc, 4);
  CHECK_EQ(game.length, 4);
  CHECK(!taken[game.food]);
  for (uint32_t i = 0; i < 5; i++) stepTo(NONE, 0);
  CHECK_EQ(game.length, 7);
  CHECK_EQ(wrongCells(), 0);

  // Into itself: the crash, the picture still, and no new game while the stick
  // is held.
  stepTo(STICK_UP, 0);
  stepTo(STICK_LEFT, 0);
  stepTo(STICK_DOWN, 0);
  CHECK_EQ(game.state, OVER);
  CHECK_EQ(fbPicture.sound.audv, 15);
  CHECK_EQ(fbPicture.colours[21] >> 4U, pal ? 6 : 4);
  CHECK_EQ(game.length, 7);
  frames(STICK_DOWN, framesPerSec * 5);
  CHECK_EQ(game.state, OVER);
  CHECK_EQ(fbPicture.sound.audv, 0);
  CHECK_EQ(wrongCells(), 0);
  frames(NONE, 1);
  frames(STICK_DOWN, 1);
  CHECK_EQ(game.state, PLAYING);
  CHECK_EQ(game.score, 0);
  CHECK_EQ(game.length, 4);

  // No new game either while the crash is still heard.
  start();
  end();
  frames(NONE, 5);
  frames(STICK_UP, 1);
  CHECK_EQ(game.state, OVER);
  // It flashes, in this standard's two colours.
  uint32_t seen = 0;
  for (uint32_t i = 0; i < framesPerSec; i++) {
    frames(NONE, 1);
    if (fbPicture.colours[21] == (pal ? 0x66 : 0x46)) seen |= 1U;
    if (fbPicture.colours[21] == (pal ? 0x62 : 0x42)) seen |= 2U;
  }
  CHECK_EQ(seen, 3);

  // Its tail is no wall: it moves on in the same step.
  start();
  stepTo(STICK_UP, 0);
  stepTo(STICK_LEFT, 0);
  for (uint32_t i = 0; i < 9; i++) {
    stepTo(STICK_DOWN, 0);
    stepTo(STICK_RIGHT, 0);
    stepTo(STICK_UP, 0);
    stepTo(STICK_LEFT, 0);
  }
  CHECK_EQ(game.state, PLAYING);
  // But it is one while the snake grows: the tail stays.
  game.growing = 1;
  stepTo(STICK_DOWN, 0);
  CHECK_EQ(game.state, OVER);

  // A wall; and the 2600 that stops sending holds nothing.
  start();
  stale = 3;
  frames(STICK_UP, 10);
  CHECK_EQ(game.wanted, RIGHT);
  stale = 0;
  frames(NONE, framesPerSec * 6);
  CHECK_EQ(game.state, OVER);
  CHECK_EQ(head() % 38U, 36);

  // At its fastest each step's sound still goes away before the next one.
  start();
  game.score = 1000;
  uint32_t volumes = 0;
  for (uint32_t i = 0; i < framesPerSec / 2U; i++) {
    frames(NONE, 1);
    CHECK_EQ(fbPicture.sound.audc, fbPicture.sound.audv == 0U ? 0 : 12);
    volumes |= 1U << fbPicture.sound.audv;
  }
  CHECK_EQ(volumes & 0xEU, 0xE);
  // RESET stops the crash's sound: the first food is heard.
  start();
  end();
  frames(NONE, 2);
  CHECK_EQ(fbPicture.sound.audc, 8);
  held.swchb = 0xFEU;
  frames(NONE, 1);
  held.swchb = NONE;
  CHECK_EQ(fbPicture.sound.audv, 0);
  stepTo(NONE, head() + 1U);
  CHECK_EQ(game.score, 1);
  CHECK_EQ(fbPicture.sound.audc, 4);

  // RESET, at once: after a crash, and in the middle of a game.
  held.swchb = 0xFEU;
  frames(NONE, 1);
  held.swchb = NONE;
  CHECK_EQ(game.state, PLAYING);
  CHECK_EQ(game.length, 4);
  stepTo(NONE, head() + 1U);
  CHECK_EQ(game.score, 1);
  held.swchb = 0xFEU;
  frames(NONE, 1);
  held.swchb = NONE;
  CHECK_EQ(game.state, PLAYING);
  CHECK_EQ(game.score, 0);

  // The last free place eaten: the game ends, and does not look for another.
  start();
  game.length = (36U * (game.height - 2U)) - 1U;
  game.growing = 1;
  stepTo(NONE, head() + 1U);
  CHECK_EQ(game.state, OVER);
  // The food's sound and the crash's, in one step: the crash is heard.
  CHECK_EQ(fbPicture.sound.audc, 8);
}

// A way that goes round the whole grid and comes back, so the snake can follow
// it until it fills it: down one column and up the next, and back to the first
// along the top row.
static uint8_t tour(uint32_t place) {
  const uint32_t column = (place % 38U) - 1U;  // 0 to 35
  const uint32_t row = (place / 38U) - 1U;
  const uint32_t bottom = game.height - 3U;
  if (row == 0) return column == 0 ? STICK_DOWN : STICK_LEFT;
  if (column % 2U == 0) return row < bottom ? STICK_DOWN : STICK_RIGHT;
  if (column == 35) return STICK_UP;
  return row > 1 ? STICK_UP : STICK_RIGHT;
}

// A whole game, to the last place. Every food was free, and the speed goes up
// to its most and no further.
static void longGame(void) {
  start();
  uint32_t eaten = 0;
  uint32_t steps = 0;
  while (game.state == PLAYING && steps < 1000000U) {
    steer(tour(head()));
    step();
    steps++;
    if (game.score != eaten) {
      eaten = game.score;
      if (game.state == PLAYING) CHECK(!taken[game.food]);
    }
  }
  CHECK_EQ(game.state, OVER);
  CHECK_EQ(game.length + game.growing, 4U + (3U * game.score));
  CHECK(game.length > 36U * (game.height - 2U) - 3U);
  frames(NONE, 1);
  CHECK_EQ(wrongCells(), 0);
}

// Where the food falls: everywhere inside, and as often.
static void foods(void) {
  static uint32_t times[PLACES_MAX];
  memset(times, 0, sizeof(times));
  start();
  for (uint32_t i = 0; i < 60000U; i++) {
    CHECK(placeFood());
    times[game.food]++;
  }
  const uint32_t mean = 60000U / ((36U * (game.height - 2U)) - 4U);
  for (uint32_t place = 0; place < 38U * game.height; place++) {
    if (taken[place]) {
      CHECK_EQ(times[place], 0);
    } else {
      CHECK(times[place] > mean / 3U && times[place] < mean * 3U);
    }
  }
}

int main(void) {
  for (standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    rules(tvFigures[standard].framesPerSec);
    foods();
    longGame();
  }
  TEST_END();
}
