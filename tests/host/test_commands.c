// units: rp/src/commands.c rp/src/chancore.c
// defines: -include pico.h
// An app's own commands, sent as the 6507 sends them: which function gets
// each number.
#include <stdint.h>
#include <string.h>

#include "include/chancore.h"
#include "include/commands.h"
#include "commands_sim.h"
#include "test.h"

static uint32_t channels(void* ctx, uint8_t command, const uint8_t* payload,
                         uint32_t size, uint8_t* reply) {
  (void)ctx;
  (void)payload;
  (void)size;
  if (command != 0x02U) return CHANCORE_UNKNOWN;
  reply[0] = 0x5A;
  return 1;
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

int main(void) {
  checkNumbers();
  TEST_END();
}
