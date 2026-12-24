/**
 * File: textdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The banked text's demo (see textdemo.h).
 */

#include "include/textdemo.h"

#include <stdio.h>

#include "include/frame.h"
#include "include/input.h"
#include "include/text.h"

#define WIDE 32
#define NARROW 12
#define WIDTH_SECONDS 4U  // each width stays this long
#define NOTHING_HELD 0xFFU
#define STALE_FRAMES 2U  // an older set is not the player's any more
#define PLAYER0_SHIFT 4U
#define FIRE_BIT 0x80U

// Six pairs of lines, from the top, and the background: each standard's hues.
static const uint8_t colours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x0E, 0x2C, 0x5C, 0x9C, 0x6C, 0x0E},
    [TV_NTSC] = {0x0E, 0x1C, 0xCC, 0xAC, 0x3C, 0x0E}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static tv_standard_t console;
static uint32_t shownSeconds;
static uint8_t shownStick;

// Player 0's joystick and button, a bit each, 0 is pressed: right, left, down
// and up in bits 3-0, fire in bit 7.
static uint8_t readStick(void) {
  InputSet set;
  if (!input_get(&set) || input_staleFrames() > STALE_FRAMES) {
    return NOTHING_HELD;
  }
  return (uint8_t)((NOTHING_HELD & ~(FIRE_BIT | (NOTHING_HELD >>
                                                 PLAYER0_SHIFT))) |
                   (set.fire & FIRE_BIT) | (set.swcha >> PLAYER0_SHIFT));
}

static void show(uint32_t seconds, uint8_t stick) {
  static const struct {
    uint8_t bit;
    const char* name;
    const char* initial;  // 12 columns hold two directions and fire
  } parts[] = {{0x01U, " up", " U"},
               {0x02U, " down", " D"},
               {0x04U, " left", " L"},
               {0x08U, " right", " R"},
               {FIRE_BIT, " fire", " F"}};
  const bool wide = (seconds / WIDTH_SECONDS) % 2U == 0U;
  char held[WIDE + 1] = "";
  int used = 0;
  for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
    if ((stick & parts[i].bit) == 0U) {
      used += snprintf(held + used, sizeof(held) - (size_t)used, "%s",
                       wide ? parts[i].name : parts[i].initial);
    }
  }
  char time[WIDE + 1];
  char built[WIDE + 1];
  char player[WIDE + 1];
  (void)snprintf(time, sizeof(time), wide ? "Seconds: %lu" : "%lu s",
                 (unsigned long)seconds);
  // The writing of the screen before this one.
  (void)snprintf(built, sizeof(built),
                 wide ? "The last screen took %lu us" : "%lu us",
                 (unsigned long)vcsromText.buildUs);
  (void)snprintf(player, sizeof(player), wide ? "Joystick:%.22s" : "Joy%.9s",
                 used > 0 ? held : " -");
  const TextScreen wideScreen = {
      .lines = {"TWELVE LINES OF 32 COLUMNS", "The board writes them as code",
                "Each pair of lines has a colour,", "and the screen a background",
                "Each frame draws half of every", "letter: that is the flicker",
                "Core 1 keeps this on the TV", "while the app does other work",
                time, built, player, "SELECT: one level up"},
      .background = backgrounds[console],
      .columns = WIDE};
  const TextScreen narrowScreen = {
      .lines = {"12 COLUMNS", "No flicker", "Colours", "by the pair",
                "Short lines,", "but steady", "Core 1 keeps", "it on the TV",
                time, built, player, "SELECT: up"},
      .background = backgrounds[console],
      .columns = NARROW};
  TextScreen screen = wide ? wideScreen : narrowScreen;
  for (int i = 0; i < TEXT_COLOURS; i++) screen.colours[i] = colours[console][i];
  (void)text_show(&screen);
  shownSeconds = seconds;
  shownStick = stick;
}

bool textdemo_start(RomemulEntry* rom, const uint8_t* image,
                    tv_standard_t standard) {
  if (!text_start(rom, image)) return false;
  console = standard;
  show(0, NOTHING_HELD);
  return true;
}

void textdemo_poll(void) {
  const uint32_t seconds = vcsromFrameMarks / tvFigures[console].framesPerSec;
  const uint8_t stick = readStick();
  if (seconds != shownSeconds || stick != shownStick) show(seconds, stick);
}
