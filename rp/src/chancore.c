/**
 * File: chancore.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The command channel's protocol (chancore.h), after the
 * Multi-device's tprotocol and chandler (md-microfirmware-template) with 8
 * bits a read: the frame parsed byte by byte, the command handed to one
 * handler, the reply written into the transport's page with the token last.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/chancore.c at commit b2e657c, unchanged.
 */

#include "include/chancore.h"

#include <stddef.h>

enum {
  WAIT_FIRST,  // the header's first byte
  WAIT_SECOND,
  TOKEN,
  COMMAND,
  SIZE,
  PAYLOAD,
  CHECKSUM
};

void chancore_init(Chancore* core, ChancoreHandler handler, ChancoreWrite write,
                   void* ctx, uint8_t seed) {
  ChancoreStats cleared = {0};
  core->stats = cleared;
  core->handler = handler;
  core->write = write;
  core->ctx = ctx;
  core->state = WAIT_FIRST;
  core->received = 0;
  core->lastByteUs = 0;
  core->seed = seed;
  core->lastToken = 0;
  core->answeredOnce = false;
  // The token field anything but the seed, so a host never takes the page
  // as answered before the first reply.
  write(ctx, CHANCORE_REPLY_SIZE, 0);
  write(ctx, CHANCORE_REPLY_SEED, seed);
  write(ctx, CHANCORE_REPLY_TOKEN, (uint8_t)(seed - 1U));
}

void chancore_resync(Chancore* core) { core->state = WAIT_FIRST; }

void chancore_overrun(Chancore* core) {
  core->stats.overruns++;
  core->state = WAIT_FIRST;
}

// The reply page: `count` bytes, the size, the next seed, the token last.
static void answer(Chancore* core, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    core->write(core->ctx, CHANCORE_REPLY_DATA + i, core->reply[i]);
  }
  core->write(core->ctx, CHANCORE_REPLY_SIZE, (uint8_t)count);
  core->seed = (uint8_t)(core->seed + 1U);
  core->write(core->ctx, CHANCORE_REPLY_SEED, core->seed);
  core->write(core->ctx, CHANCORE_REPLY_TOKEN, core->token);
  core->stats.answered++;
}

static void dispatch(Chancore* core) {
  core->stats.frames++;
  uint32_t count = core->handler(core->ctx, core->command, core->payload,
                                 core->size, core->reply);
  if (count == CHANCORE_UNKNOWN) {
    core->stats.unknown++;
    count = 0;
  }
  if (core->command >= CHANCORE_ONE_WAY) {
    core->stats.oneWay++;
    return;
  }
  if (core->answeredOnce && core->token == core->lastToken) {
    core->stats.repeated++;
  }
  answer(core, count < CHANCORE_REPLY_MAX ? count : CHANCORE_REPLY_MAX);
  core->lastToken = core->token;
  core->answeredOnce = true;
}

static void afterSecond(Chancore* core, uint8_t byte) {
  if (byte == CHANCORE_HEADER_SECOND) {
    core->state = TOKEN;
  } else if (byte != CHANCORE_HEADER_FIRST) {
    core->state = WAIT_FIRST;
  }
}

void chancore_take(Chancore* core, uint8_t byte, uint32_t nowUs) {
  core->stats.bytes++;
  if (core->state != WAIT_FIRST && nowUs - core->lastByteUs > CHANCORE_GAP_US) {
    core->stats.gaps++;
    core->state = WAIT_FIRST;
  }
  core->lastByteUs = nowUs;
  switch (core->state) {
    case WAIT_FIRST:
      if (byte == CHANCORE_HEADER_FIRST) core->state = WAIT_SECOND;
      break;
    case WAIT_SECOND:
      afterSecond(core, byte);
      break;
    case TOKEN:
      core->token = byte;
      core->sum = byte;
      core->state = COMMAND;
      break;
    case COMMAND:
      core->command = byte;
      core->sum = (uint8_t)(core->sum + byte);
      core->state = SIZE;
      break;
    case SIZE:
      core->size = byte;
      core->sum = (uint8_t)(core->sum + byte);
      core->received = 0;
      core->state = byte != 0 ? PAYLOAD : CHECKSUM;
      break;
    case PAYLOAD:
      core->payload[core->received++] = byte;
      core->sum = (uint8_t)(core->sum + byte);
      if (core->received == core->size) core->state = CHECKSUM;
      break;
    default:  // CHECKSUM
      if (byte == core->sum) {
        dispatch(core);
      } else {
        core->stats.checksum++;
      }
      core->state = WAIT_FIRST;
      break;
  }
}
