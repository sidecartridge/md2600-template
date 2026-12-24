/**
 * File: commanddemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The command channel's demo (see commanddemo.h).
 */

#include "include/commanddemo.h"

#include <stdio.h>

#include "include/channel.h"
#include "include/text.h"

#define COLUMNS 32
#define LINE_BYTES (COLUMNS + 1)
#define COUNTS_PAIR 3  // the counts' lines are 6 and 7

// Each standard's colours, in pairs of lines; the counts' when they differ;
// and the background.
static const uint8_t colours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x2C, 0x5C, 0x0E, 0x5C, 0x0E, 0x9C},
    [TV_NTSC] = {0x1C, 0xCC, 0x0E, 0xCC, 0x0E, 0xAC}};
static const uint8_t wrong[TV_STANDARDS] = {[TV_PAL] = 0x6A, [TV_NTSC] = 0x4A};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static uint8_t added;    // by "add 1"
static uint8_t counted;  // by "the count is N"
static uint32_t shownAnswers;
static uint32_t shownLogged;

static void show(tv_standard_t standard) {
  shownAnswers = vcsromChannel.stats.answered;
  shownLogged = vcsromChannelLogCount;
  char read[LINE_BYTES] = "";
  for (uint32_t i = 0; i < shownLogged && i < COLUMNS; i++) {
    read[i] = (char)vcsromChannelLog[i];
  }
  char add[LINE_BYTES];
  char count[LINE_BYTES];
  char answers[LINE_BYTES];
  (void)snprintf(add, sizeof(add), "  Add 1:           %3u", added);
  (void)snprintf(count, sizeof(count), "  The count is N:  %3u", counted);
  (void)snprintf(answers, sizeof(answers), "Answers sent: %lu",
                 (unsigned long)shownAnswers);
  TextScreen screen = {
      .lines = {"THE COMMAND CHANNEL", "The 2600 asks, the board answers",
                "The 2600 read, as its answer:", read,
                "Fire: the 2600 tells the board", "of the press with 2 commands",
                add, count, "Down and fire: it takes the", "answers as late, and asks again",
                answers, "SELECT: one level up"},
      .background = backgrounds[standard],
      .columns = COLUMNS};
  for (int i = 0; i < TEXT_COLOURS; i++) {
    screen.colours[i] = colours[standard][i];
  }
  if (added != counted) screen.colours[COUNTS_PAIR] = wrong[standard];
  (void)text_show(&screen);
}

bool commanddemo_start(RomemulEntry* rom, const uint8_t* image,
                       tv_standard_t standard) {
  if (!text_start(rom, image)) return false;
  show(standard);
  return true;
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
void commanddemo_frame(RomemulEntry* rom, tv_standard_t standard) {
  (void)rom;
  if (vcsromChannel.stats.answered != shownAnswers ||
      vcsromChannelLogCount != shownLogged) {
    show(standard);
  }
}

uint32_t commanddemo_command(uint8_t command, const uint8_t* payload,
                             uint32_t size, uint8_t* reply) {
  if (size != 1U) return CHANCORE_UNKNOWN;
  switch (command) {
    case COMMANDDEMO_ADD:
      added = (uint8_t)(added + payload[0]);
      reply[0] = added;
      return 1;
    case COMMANDDEMO_COUNT:
      counted = payload[0];
      reply[0] = counted;
      return 1;
    default:
      return CHANCORE_UNKNOWN;
  }
}
