/**
 * File: snake.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Snake (see snake.h). The joystick steers; each food is a point,
 * makes the snake longer and, every few, faster; a wall or its own body ends
 * the game. Fire or the joystick starts it, and RESET starts it again at any
 * moment.
 *
 * After vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/game.c at commit 644535f, written again for the two standards on this
 * template's framebuffer.
 */

#include "include/snake.h"

#include <string.h>

#include "include/digits.h"
#include "include/effect.h"
#include "include/fb.h"
#include "include/input.h"
#include "pico/stdlib.h"

// InputSet's bits (input.h): 0 is pressed.
#define P0_RIGHT 0x80U
#define P0_LEFT 0x40U
#define P0_DOWN 0x20U
#define P0_UP 0x10U
#define P0_STICK 0xF0U
#define P0_FIRE 0x80U
#define RESET 0x01U
#define NOTHING_HELD 0xFFU
#define STALE_FRAMES 2U  // an older set is not the player's any more

// The screen: rows and columns a TV may hide, the score, the grid. A place in
// the grid is a cell across by 3 rows, nearly a square.
#define MARGIN_COLUMNS 1U
#define MARGIN_ROWS 5U
#define SCORE_DIGITS 3U
#define SCORE_ROWS DIGITS_ROWS(DIGITS_TALL)
#define GRID_ROW (MARGIN_ROWS + SCORE_ROWS + 1U)
#define PLACE_ROWS 3U
#define GRID_WIDTH (FB_COLUMNS - (2U * MARGIN_COLUMNS))
#define GRID_MAX_HEIGHT ((FB_MAX_ROWS - GRID_ROW - MARGIN_ROWS) / PLACE_ROWS)
#define PLACES_MAX (GRID_WIDTH * GRID_MAX_HEIGHT)

static const Digits scorePlace = {.row = MARGIN_ROWS,
                                  .column = MARGIN_COLUMNS,
                                  .count = SCORE_DIGITS,
                                  .dotRows = DIGITS_TALL};

// How often things happen, in times a second: the same on PAL and on NTSC.
#define STEPS_AT_START 6U
#define STEPS_AT_MOST 16U
#define FLASHES 4U

#define LENGTH_AT_START 4U
#define GROWTH 3U
#define FOODS_PER_SPEEDUP 4U

// The sounds, each going away: a step's kind, how low, how loud, how long. The
// one of the snake's step never cuts another.
// clang-format off
static const EffectStep stepSound[] = {
    {12, 24, 3, 3}, {12, 24, 2, 3}, {12, 24, 1, 3}};
static const EffectStep eatSound[] = {
    {4, 6, 12, 3}, {4, 6, 11, 3}, {4, 6, 10, 3}, {4, 6, 9, 3}, {4, 6, 8, 3},
    {4, 6, 7, 3}, {4, 6, 6, 3}, {4, 6, 5, 3}, {4, 6, 4, 3}, {4, 6, 3, 3},
    {4, 6, 2, 3}, {4, 6, 1, 3}};
static const EffectStep crashSound[] = {
    {8, 20, 15, 3}, {8, 20, 14, 3}, {8, 20, 13, 3}, {8, 20, 12, 3},
    {8, 20, 11, 3}, {8, 20, 10, 3}, {8, 20, 9, 3}, {8, 20, 8, 3},
    {8, 20, 7, 3}, {8, 20, 6, 3}, {8, 20, 5, 3}, {8, 20, 4, 3},
    {8, 20, 3, 3}, {8, 20, 2, 3}, {8, 20, 1, 3}};
// clang-format on
static const Effect tick = EFFECT(stepSound, 0);
static const Effect eat = EFFECT(eatSound, 1);
static const Effect crash = EFFECT(crashSound, 2);

#define HUES 8U
typedef struct {
  uint8_t hues[HUES];  // of the grid, from the top
  uint8_t score;
  uint8_t over[2];  // the two of its flash
} Look;
static const Look looks[TV_STANDARDS] = {
    [TV_PAL] = {.hues = {0x2A, 0x4A, 0x6A, 0x8A, 0xCA, 0xBA, 0x9A, 0x5A},
                .score = 0x2E,
                .over = {0x66, 0x62}},
    [TV_NTSC] = {.hues = {0x1A, 0x2A, 0x4A, 0x5A, 0x7A, 0x8A, 0xAA, 0xCA},
                 .score = 0x1E,
                 .over = {0x46, 0x42}},
};

typedef enum { WAITING = 0, PLAYING = 1, OVER = 2 } State;
static struct {
  State state;
  uint32_t score;
  uint32_t height;     // the grid's: PAL has more
  uint32_t tail;       // in `body`
  uint32_t length;     // in places
  uint32_t growing;    // places still to grow
  uint32_t direction;  // of the last step, as what it adds to a place
  uint32_t wanted;     // the player's, for the next step
  uint32_t food;
  uint32_t random;     // never 0
  uint32_t stepCount;  // due()'s
  uint32_t flashCount;
  uint32_t flash;
  bool released;  // nothing held since the crash
} game;
// A place is its row times GRID_WIDTH, and its column. Not cleared before the
// app serves: begin() does it.
static uint16_t __uninitialized_ram(body)[PLACES_MAX];  // a ring, tail first
// What is in each place, as how many of its rows are lit. The snake's last one
// is black, to see it apart from itself when it runs beside.
static uint8_t __uninitialized_ram(taken)[PLACES_MAX];
#define FREE 0U
#define SNAKE 2U
#define WALL PLACE_ROWS
#define FOOD PLACE_ROWS

#define RIGHT 1U
#define LEFT (0U - RIGHT)
#define DOWN GRID_WIDTH
#define UP (0U - DOWN)

volatile uint32_t vcsromSnakeMaxUs;

// Called once a frame, true `perSecond` times a second on any standard.
static bool due(uint32_t* count, uint32_t perSecond, uint32_t framesPerSec) {
  *count += perSecond;
  if (*count < framesPerSec) return false;
  *count -= framesPerSec;
  return true;
}

// Xorshift. It runs on while the game waits for the player: where the food is
// comes from how long that took.
#define SHIFT_1 13U
#define SHIFT_2 17U
#define SHIFT_3 5U
static uint32_t chance(void) {
  game.random ^= game.random << SHIFT_1;
  game.random ^= game.random >> SHIFT_2;
  game.random ^= game.random << SHIFT_3;
  return game.random;
}

// One of the free places, each as likely. It looks at the whole grid once: to
// try places until one is free takes longer the longer the snake is, and a
// frame's work must end in time however well the player does.
static bool placeFood(void) {
  const uint32_t inside = (GRID_WIDTH - 2U) * (game.height - 2U);
  if (game.length >= inside) return false;
  uint32_t skip = chance() % (inside - game.length);
  for (uint32_t place = 0; place < GRID_WIDTH * game.height; place++) {
    if (taken[place] == FREE && skip-- == 0U) game.food = place;
  }
  return true;
}

// The snake where it starts, still, and no food yet.
static void begin(void) {
  for (uint32_t place = 0; place < GRID_WIDTH * game.height; place++) {
    const uint32_t column = place % GRID_WIDTH;
    const uint32_t row = place / GRID_WIDTH;
    const bool wall = column == 0U || column == GRID_WIDTH - 1U || row == 0U ||
                      row == game.height - 1U;
    taken[place] = wall ? WALL : FREE;
  }
  const uint32_t first = (game.height / 2U * GRID_WIDTH) + (GRID_WIDTH / 4U);
  for (uint32_t i = 0; i < LENGTH_AT_START; i++) {
    body[i] = (uint16_t)(first + i);
    taken[first + i] = SNAKE;
  }
  game.score = game.tail = game.growing = game.stepCount = 0;
  game.length = LENGTH_AT_START;
  game.direction = game.wanted = RIGHT;
  game.state = WAITING;
}

static void newGame(void) {
  effect_stop();  // RESET may come in the middle of the crash
  begin();
  (void)placeFood();
  game.state = PLAYING;
}

static void end(void) {
  game.state = OVER;
  game.released = false;
  (void)effect_play(&crash);
}

static void step(void) {
  game.direction = game.wanted;
  const uint32_t head = body[(game.tail + game.length - 1U) % PLACES_MAX];
  const uint32_t next = head + game.direction;
  const uint32_t last = body[game.tail];
  // The end of the tail moves on in this step, unless the snake grows.
  const bool grows = game.growing != 0U;
  if (taken[next] != FREE && (grows || next != last)) {
    end();
    return;
  }
  if (grows) {
    game.growing--;
    game.length++;
  } else {
    taken[last] = FREE;
    game.tail = (game.tail + 1U) % PLACES_MAX;
  }
  body[(game.tail + game.length - 1U) % PLACES_MAX] = (uint16_t)next;
  taken[next] = SNAKE;
  if (next == game.food) {
    game.score++;
    game.growing += GROWTH;
    (void)effect_play(&eat);
    if (!placeFood()) end();       // the whole grid is snake
  } else if (!effect_playing()) {  // or a fast snake would only hum
    (void)effect_play(&tick);
  }
}

// The stick's direction, if it is held in one. Not back over the snake's own
// neck: that is where it came from in the last step, not what was wanted since.
static void steer(uint8_t swcha) {
  uint32_t held = game.wanted;
  if ((swcha & P0_UP) == 0U) {
    held = UP;
  } else if ((swcha & P0_DOWN) == 0U) {
    held = DOWN;
  } else if ((swcha & P0_LEFT) == 0U) {
    held = LEFT;
  } else if ((swcha & P0_RIGHT) == 0U) {
    held = RIGHT;
  }
  if (held + game.direction != 0U) game.wanted = held;
}

// One frame of the game.
static void play(uint32_t framesPerSec) {
  // Before the first set, or when the 2600 stops sending, nothing moves the
  // snake; but nobody has let go of anything either.
  InputSet set;
  const bool known = input_get(&set) && input_staleFrames() <= STALE_FRAMES;
  if (!known) {
    set = (InputSet){
        .swcha = NOTHING_HELD, .fire = NOTHING_HELD, .swchb = NOTHING_HELD};
  }
  const bool held =
      (set.swcha & P0_STICK) != P0_STICK || (set.fire & P0_FIRE) == 0U;
  if (due(&game.flashCount, FLASHES, framesPerSec)) game.flash ^= 1U;

  if ((set.swchb & RESET) == 0U) {
    newGame();
  } else if (game.state == PLAYING) {
    steer(set.swcha);
    uint32_t steps = STEPS_AT_START + (game.score / FOODS_PER_SPEEDUP);
    if (steps > STEPS_AT_MOST) steps = STEPS_AT_MOST;
    if (due(&game.stepCount, steps, framesPerSec)) step();
  } else {
    (void)chance();
    // After a crash the stick is still held: it is no new game until let go,
    // and the crash has been heard.
    if (known && !held && !effect_playing()) game.released = true;
    if (held && game.released) {
      newGame();
      steer(set.swcha);
    }
  }
}

static void lightPlace(uint32_t place, uint32_t rows) {
  const uint32_t column = MARGIN_COLUMNS + (place % GRID_WIDTH);
  const uint32_t top = GRID_ROW + (place / GRID_WIDTH * PLACE_ROWS);
  for (uint32_t i = 0; i < rows; i++) fbPicture.cells[top + i][column] = 1;
}

// The whole picture, every frame: the longest it can take is with the grid full
// of snake, a little more than with a short one.
static void draw(const Look* look) {
  memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
  for (uint32_t place = 0; place < GRID_WIDTH * game.height; place++) {
    lightPlace(place, taken[place]);
  }
  if (game.state == PLAYING) lightPlace(game.food, FOOD);
  const uint32_t rows = game.height * PLACE_ROWS;
  for (uint32_t row = 0; row < rows; row++) {
    fbPicture.colours[GRID_ROW + row] = game.state == OVER
                                            ? look->over[game.flash]
                                            : look->hues[row * HUES / rows];
  }
  digits_draw(&scorePlace, game.score, look->score);
}

bool snake_start(RomemulEntry* rom, const uint8_t* image,
                 tv_standard_t standard) {
  (void)image;
  fb_start(rom, standard);
  effect_stop();
  memset(&game, 0, sizeof(game));  // a button held since the menu is no start
  game.height = (fb_rows() - GRID_ROW - MARGIN_ROWS) / PLACE_ROWS;
  game.random = 1;
  begin();
  draw(&looks[standard]);
  fb_show();
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void snake_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  const uint32_t start = time_us_32();
  fb_copy();  // first: the picture drawn in the last frame
  play(tvFigures[standard].framesPerSec);
  fbPicture.sound = effect_frame(standard);
  draw(&looks[standard]);
  fb_show();
  const uint32_t took = time_us_32() - start;
  if (took > vcsromSnakeMaxUs) vcsromSnakeMaxUs = took;
}
