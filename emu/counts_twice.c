/**
 * File: counts_twice.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: commanddemo.c with one fault, for the build that must fail
 * tests/emu/app_test.py: "the count is N" counts the times it comes, and not
 * what it says, so doing it twice is wrong.
 */

#define commanddemo_command demosCommand
#include "../rp/src/commanddemo.c"
#undef commanddemo_command

uint32_t commanddemo_command(uint8_t command, const uint8_t* payload,
                             uint32_t size, uint8_t* reply) {
  const uint8_t next = (uint8_t)(counted + 1U);
  return demosCommand(command, command == COMMANDDEMO_COUNT ? &next : payload,
                      size, reply);
}
