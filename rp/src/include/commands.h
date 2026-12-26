/**
 * File: commands.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: An app's own commands on the command channel. The 2600 program
 * sends a number and some bytes (target/atari2600/src/command.inc); a function
 * of the app's does the work and gives the bytes of the answer. It is the
 * `.command` of the entry in demos.c's table. The page: docs/command-channel.md.
 *
 * channel.c serves echo, hello and log by itself, and stays as it is in its
 * source: a number it does not know comes here.
 */

#ifndef COMMANDS_H
#define COMMANDS_H

#include <stdint.h>

#include "chancore.h"

// The numbers an app may use: COMMANDS_FIRST to $7F are answered; $90 to $FF
// are one-way, with no answer. The rest are the channel's (channel.h).
#define COMMANDS_FIRST 0x10U
#define COMMANDS_FIRST_ONE_WAY 0x90U

// Do `command`, whose payload is `size` bytes, 0 to 255: look at `size` before
// reading any. Write the answer in `reply`, at most CHANCORE_REPLY_MAX bytes,
// and return how many, or CHANCORE_UNKNOWN for a number that is not yours.
//
// With an answer, it must be safe to do twice: when the answer is late, the
// 2600 asks again. It runs in the main loop and never blocks.
typedef uint32_t (*CommandHandler)(uint8_t command, const uint8_t* payload,
                                   uint32_t size, uint8_t* reply);

// Once, after channel_start() and before the first channel_poll(). main.c's.
void commands_start(CommandHandler handler);

#endif  // COMMANDS_H
