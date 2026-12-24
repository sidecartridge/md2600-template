// units: rp/src/commands.c rp/src/commanddemo.c rp/src/chancore.c
// defines: -include pico.h
// An app's own commands, sent as the 6507 sends them: which function gets
// each number, and the demo's two counts when a command comes twice.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "include/chancore.h"
#include "include/commanddemo.h"
#include "include/commands.h"
#include "include/text.h"
#include "test.h"

// channel.c's, which needs the board's pins.
#define LOG_SIZE 256U
Chancore vcsromChannel;
volatile uint8_t vcsromChannelLog[LOG_SIZE];
volatile uint32_t vcsromChannelLogCount;

static uint8_t page[CHANCORE_PAGE_SIZE];
static void writeReply(void* ctx, uint32_t offset, uint8_t byte) {
  (void)ctx;
  page[offset] = byte;
}
static uint32_t channels(void* ctx, uint8_t command, const uint8_t* payload,
                         uint32_t size, uint8_t* reply) {
  (void)ctx;
  (void)payload;
  (void)size;
  if (command != 0x02U) return CHANCORE_UNKNOWN;
  reply[0] = 0x5A;
  return 1;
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

// A command from the 6507; the size of its answer.
static uint32_t ask(uint8_t command, const char* payload, uint32_t size) {
  const uint8_t token = page[CHANCORE_REPLY_SEED];
  uint8_t sum = (uint8_t)(token + command + size);
  const uint8_t head[] = {0xAB, 0xCD, token, command, (uint8_t)size};
  for (size_t i = 0; i < sizeof(head); i++) {
    chancore_take(&vcsromChannel, head[i], 0);
  }
  for (uint32_t i = 0; i < size; i++) {
    sum = (uint8_t)(sum + (uint8_t)payload[i]);
    chancore_take(&vcsromChannel, (uint8_t)payload[i], 0);
  }
  chancore_take(&vcsromChannel, sum, 0);
  if (command < CHANCORE_ONE_WAY) {
    CHECK_EQ(page[CHANCORE_REPLY_TOKEN], token);
    CHECK(page[CHANCORE_REPLY_SEED] != token);
  }
  return page[CHANCORE_REPLY_SIZE];
}

static uint32_t seen;
static uint32_t apps(uint8_t command, const uint8_t* payload, uint32_t size,
                     uint8_t* reply) {
  seen++;
  if (command == 0x7FU) {
    memset(reply, payload[0], CHANCORE_REPLY_MAX);
    return CHANCORE_REPLY_MAX;
  }
  return command == 0x90U && size == 2 ? 0 : CHANCORE_UNKNOWN;
}

static void start(CommandHandler handler) {
  chancore_init(&vcsromChannel, channels, writeReply, NULL, 1);
  commands_start(handler);
}

static void checkNumbers(void) {
  start(apps);
  CHECK_EQ(ask(0x02, "", 0), 1);  // the channel's own never gets here
  CHECK_EQ(page[CHANCORE_REPLY_DATA], 0x5A);
  CHECK_EQ(seen, 0);
  CHECK_EQ(ask(0x7F, "x", 1), CHANCORE_REPLY_MAX);
  CHECK_EQ(page[CHANCORE_PAGE_SIZE - 1U], 'x');
  CHECK_EQ(seen, 1);
  CHECK_EQ(vcsromChannel.stats.unknown, 0);
  CHECK_EQ(ask(0x10, "", 0), 0);  // nobody's: answered, with nothing
  CHECK_EQ(vcsromChannel.stats.unknown, 1);
  const uint32_t answered = vcsromChannel.stats.answered;
  (void)ask(0x90, "ab", 2);
  CHECK_EQ(vcsromChannel.stats.oneWay, 1);
  CHECK_EQ(vcsromChannel.stats.unknown, 1);
  CHECK_EQ(vcsromChannel.stats.answered, answered);
}

static void checkDemo(void) {
  start(commanddemo_command);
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
  checkNumbers();
  checkDemo();
  TEST_END();
}
