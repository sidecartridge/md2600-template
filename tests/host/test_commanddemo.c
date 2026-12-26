// units: rp/src/commanddemo.c rp/src/commands.c rp/src/chancore.c
// defines: -include pico.h
// The command channel's demo: its two counts when a command comes twice, and
// what it shows.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "include/commanddemo.h"
#include "include/commands.h"
#include "include/text.h"
#include "commands_sim.h"
#include "test.h"

// channel.c's.
#define LOG_SIZE 256U
volatile uint8_t vcsromChannelLog[LOG_SIZE];
volatile uint32_t vcsromChannelLogCount;

static uint32_t channels(void* ctx, uint8_t command, const uint8_t* payload,
                         uint32_t size, uint8_t* reply) {
  (void)ctx;
  (void)command;
  (void)payload;
  (void)size;
  (void)reply;
  return CHANCORE_UNKNOWN;
}

static bool starts = true;
static uint32_t screens;
static char lines[TEXT_LINES][33];
static uint8_t countsColour;
bool text_start(RomemulEntry* rom, const uint8_t* image) {
  (void)rom;
  (void)image;
  return starts;
}
bool text_show(const TextScreen* screen) {
  for (int i = 0; i < TEXT_LINES; i++) {
    CHECK(strlen(screen->lines[i]) <= 32);
    (void)snprintf(lines[i], sizeof(lines[i]), "%s", screen->lines[i]);
  }
  countsColour = screen->colours[3];
  screens++;
  return true;
}

static void checkDemo(void) {
  chancore_init(&vcsromChannel, channels, writeReply, NULL, 1);
  commands_start(commanddemo_command);
  starts = false;
  CHECK(!commanddemo_start(NULL, NULL, TV_PAL));
  starts = true;
  CHECK(commanddemo_start(NULL, NULL, TV_PAL));
  CHECK_EQ(screens, 1);
  CHECK(strcmp(lines[3], "") == 0);
  commanddemo_frame(NULL, TV_PAL);
  CHECK_EQ(screens, 1);  // nothing new to show

  // A press, each command once: the counts agree.
  CHECK_EQ(ask(COMMANDDEMO_ADD, "\1", 1), 1);
  CHECK_EQ(ask(COMMANDDEMO_COUNT, "\1", 1), 1);
  CHECK_EQ(page[CHANCORE_REPLY_DATA], 1);
  commanddemo_frame(NULL, TV_PAL);
  CHECK_EQ(screens, 2);
  CHECK(strcmp(lines[6], "  Add 1:             1") == 0);
  CHECK(strcmp(lines[7], "  The count is N:    1") == 0);
  CHECK(strcmp(lines[10], "Answers sent: 2") == 0);
  const uint8_t agree = countsColour;

  // Another, each command twice: only one of them is right.
  for (int i = 0; i < 2; i++) (void)ask(COMMANDDEMO_ADD, "\1", 1);
  CHECK_EQ(page[CHANCORE_REPLY_DATA], 3);
  for (int i = 0; i < 2; i++) (void)ask(COMMANDDEMO_COUNT, "\2", 1);
  CHECK_EQ(page[CHANCORE_REPLY_DATA], 2);
  commanddemo_frame(NULL, TV_PAL);
  CHECK(strcmp(lines[6], "  Add 1:             3") == 0);
  CHECK(strcmp(lines[7], "  The count is N:    2") == 0);
  CHECK(countsColour != agree);

  // A number that is nobody's.
  const uint32_t unknown = vcsromChannel.stats.unknown;
  CHECK_EQ(ask(0x12, "x", 1), 0);
  CHECK_EQ(vcsromChannel.stats.unknown, unknown + 1U);

  // A payload of another size changes nothing.
  CHECK_EQ(ask(COMMANDDEMO_ADD, "", 0), 0);
  CHECK_EQ(ask(COMMANDDEMO_COUNT, "\7\7", 2), 0);
  commanddemo_frame(NULL, TV_PAL);
  CHECK(strcmp(lines[6], "  Add 1:             3") == 0);
  CHECK(strcmp(lines[7], "  The count is N:    2") == 0);

  // More in the log than a line has, and than the log has.
  for (uint32_t i = 0; i < LOG_SIZE; i++) vcsromChannelLog[i] = 'a';
  vcsromChannelLogCount = LOG_SIZE + 10U;
  commanddemo_frame(NULL, TV_PAL);
  CHECK(strcmp(lines[3], "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") == 0);
}

int main(void) {
  checkDemo();
  TEST_END();
}
