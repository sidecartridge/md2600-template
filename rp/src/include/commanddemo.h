/**
 * File: commanddemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The command channel's demo: what the 2600 read of the answer to
 * "hello", and a count of the presses of fire kept in two ways, by a command
 * that is safe to do twice and by one that is not. Its 2600 program is
 * textrom.asm with commanddemo.inc. The page: docs/command-channel.md.
 */

#ifndef COMMANDDEMO_H
#define COMMANDDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

// The demo's commands, a byte of payload each; the answer is the count.
#define COMMANDDEMO_ADD 0x10U    // add the byte: twice, and it is wrong
#define COMMANDDEMO_COUNT 0x11U  // the count is the byte: twice is the same

// The table's start, frame and command (demos.h).
bool commanddemo_start(RomemulEntry* rom, const uint8_t* image,
                       tv_standard_t standard);
void commanddemo_frame(RomemulEntry* rom, tv_standard_t standard);
uint32_t commanddemo_command(uint8_t command, const uint8_t* payload,
                             uint32_t size, uint8_t* reply);

#endif  // COMMANDDEMO_H
