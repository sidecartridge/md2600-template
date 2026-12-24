/**
 * File: commands.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: An app's own commands on the command channel (see commands.h).
 */

#include "include/commands.h"

#include "include/channel.h"

static ChancoreHandler channels;  // channel.c's: echo, hello and log
static CommandHandler apps;

static uint32_t handle(void* ctx, uint8_t command, const uint8_t* payload,
                       uint32_t size, uint8_t* reply) {
  const uint32_t count = channels(ctx, command, payload, size, reply);
  return count == CHANCORE_UNKNOWN ? apps(command, payload, size, reply)
                                   : count;
}

void commands_start(CommandHandler handler) {
  apps = handler;
  channels = vcsromChannel.handler;
  vcsromChannel.handler = handle;
}
