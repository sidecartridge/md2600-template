// Commands sent to an app's function as the 6507 sends them (commands.h), and
// the page with their answers, for the tests of an app's commands.
#ifndef COMMANDS_SIM_H
#define COMMANDS_SIM_H

#include <stddef.h>
#include <stdint.h>

#include "include/chancore.h"
#include "test.h"

Chancore vcsromChannel;  // channel.c's, which needs the board's pins

static uint8_t page[CHANCORE_PAGE_SIZE];
static void writeReply(void* ctx, uint32_t offset, uint8_t byte) {
  (void)ctx;
  page[offset] = byte;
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

#endif  // COMMANDS_SIM_H
