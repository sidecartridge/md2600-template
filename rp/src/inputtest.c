/**
 * File: inputtest.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The input test (see inputtest.h).
 */

#include "include/inputtest.h"

#include <stdio.h>
#include <string.h>

#include "include/input.h"
#include "include/text.h"

#define COLUMNS 32
#define LINE_BYTES (COLUMNS + 1)
// With the longest numbers; text_show() cuts it at COLUMNS.
#define COUNT_BYTES 48
#define LATE_LOOKS 10U  // a second

// InputSet's bits (input.h): 0 is pressed.
#define UP 0x10U  // player 0's; player 1's are 4 bits lower
#define DOWN 0x20U
#define LEFT 0x40U
#define RIGHT 0x80U
#define PLAYER1_SHIFT 4U
#define FIRE_P0 0x80U
#define FIRE_P1 0x40U
#define NONE_HELD 0xFFU  // a joysticks' or switches' byte: 0 is pressed
#define RESET 0x01U
#define SELECT 0x02U
#define COLOUR 0x08U
#define LEFT_A 0x40U
#define RIGHT_A 0x80U

// A press is a button that was up and is down. One that is down is only held.
#ifndef PRESSED
#define PRESSED(before, now) (((before) & FIRE_P0) != 0U && !((now) & FIRE_P0))
#endif

static const uint8_t colours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x0E, 0x2C, 0x5C, 0x9C, 0x0E, 0x0E},
    [TV_NTSC] = {0x0E, 0x1C, 0xCC, 0xAC, 0x0E, 0x0E}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static struct {
  tv_standard_t standard;
  InputSet set;       // the last one seen
  uint32_t sets;      // how many had come by then
  uint32_t lateSets;  // at the last late look
  uint8_t lateFire;   // what it saw
  uint32_t presses;
  uint32_t latePresses;
} test;

// The name of what is held, or a mark as wide.
static const char* held(uint8_t value, uint8_t bit, const char* name,
                        const char* none) {
  return (value & bit) == 0U ? name : none;
}

static void player(char* line, char number, uint8_t stick, uint8_t fire) {
  (void)snprintf(line, LINE_BYTES, "Player %c %s %s %s %s %s", number,
                 held(stick, UP, "up", " -"), held(stick, DOWN, "down", "  - "),
                 held(stick, LEFT, "left", "  - "),
                 held(stick, RIGHT, "right", "  -  "),
                 held(fire, FIRE_P0, "fire", "  - "));
}

static void show(void) {
  const InputSet* const set = &test.set;
  char players[2][LINE_BYTES];
  char buttons[LINE_BYTES];
  char switches[LINE_BYTES];
  char bytes[LINE_BYTES];
  char frames[COUNT_BYTES];
  char presses[COUNT_BYTES];
  char late[COUNT_BYTES];
  player(players[0], '0', set->swcha, set->fire);
  player(players[1], '1', (uint8_t)(set->swcha << PLAYER1_SHIFT),
         (uint8_t)(set->fire << 1U));
  (void)snprintf(buttons, sizeof(buttons), "Console  %s %s",
                 held(set->swchb, RESET, "reset", "  -  "),
                 held(set->swchb, SELECT, "select", "  -"));
  (void)snprintf(switches, sizeof(switches), "Switches %s  left %c  right %c",
                 (set->swchb & COLOUR) != 0U ? "colour" : "b/w   ",
                 (set->swchb & LEFT_A) != 0U ? 'A' : 'B',
                 (set->swchb & RIGHT_A) != 0U ? 'A' : 'B');
  (void)snprintf(bytes, sizeof(bytes), "SWCHA $%02X  FIRE $%02X  SWCHB $%02X",
                 set->swcha, set->fire, set->swchb);
  (void)snprintf(frames, sizeof(frames), "Frames %lu  missed %lu",
                 (unsigned long)test.sets,
                 (unsigned long)vcsromInput.missedFrames);
  (void)snprintf(presses, sizeof(presses), "Fire pressed %lu times",
                 (unsigned long)test.presses);
  (void)snprintf(late, sizeof(late), "Seen 10 times a second: %lu",
                 (unsigned long)test.latePresses);
  TextScreen screen = {
      .lines = {"WHAT YOUR PROGRAM RECEIVES", NULL, players[0], players[1],
                buttons, switches, bytes, "In a byte, a 0 is pressed", frames,
                presses, late, "SELECT, let go: one level up"},
      .background = backgrounds[test.standard],
      .columns = COLUMNS};
  memcpy(screen.colours, colours[test.standard], sizeof(screen.colours));
  (void)text_show(&screen);
}

bool inputtest_start(RomemulEntry* rom, const uint8_t* image,
                     tv_standard_t standard) {
  memset(&test, 0, sizeof(test));
  test.standard = standard;
  // Nothing held, until the first set comes.
  test.set = (InputSet){
      .swcha = NONE_HELD, .fire = FIRE_P0 | FIRE_P1, .swchb = NONE_HELD};
  if (!text_start(rom, image)) return false;
  show();
  return true;
}

void inputtest_poll(void) {
  const uint32_t sets = vcsromInput.sets;
  InputSet now;
  if (sets == test.sets || !input_get(&now)) return;
  // A fire held since the menu is not a press of here.
  const bool first = test.sets == 0U;
  const InputSet before = first ? now : test.set;
  test.set = now;
  test.sets = sets;
  if (PRESSED(before.fire, now.fire)) test.presses++;
  // The mistake: a press that begins and ends between two looks is lost.
  const uint32_t rate = tvFigures[test.standard].framesPerSec;
  if (sets - test.lateSets >= rate / LATE_LOOKS) {
    test.lateSets = sets;
    if (PRESSED(test.lateFire, now.fire)) test.latePresses++;
    test.lateFire = now.fire;
  }
  // Again when an input changes, and the counts once a second.
  if (first || sets % rate == 0U || now.swcha != before.swcha ||
      now.fire != before.fire || now.swchb != before.swchb) {
    show();
  }
}
