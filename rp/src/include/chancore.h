/**
 * File: chancore.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The command channel's protocol for a host that can only
 * read, 8 bits a read: plain C, no SDK, so any transport (the 2600's
 * cartridge port, channel.c) and the host test share it.
 *
 * A frame, in bytes: $AB $CD, the token, the command, the payload's size
 * (0-255), the payload, a checksum (the 8-bit sum of token, command, size
 * and payload). A byte after a gap of more than CHANCORE_GAP_US in a frame
 * starts over. The reply page, written by the transport: the seed (the
 * token for the next command) at CHANCORE_REPLY_SEED, the token answered at
 * CHANCORE_REPLY_TOKEN, the reply's size and up to CHANCORE_REPLY_MAX bytes;
 * the reply first, then the size, the seed, and the token last, which
 * releases the host. The host sends the seed it read as its token and waits
 * until the token answered equals it and the seed has moved. Commands from
 * CHANCORE_ONE_WAY get no reply.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/chancore.h at commit 154da13, unchanged. Here for the
 * bench's results (benchtest.h), until the command channel comes.
 */

#ifndef CHANCORE_H
#define CHANCORE_H

#include <stdbool.h>
#include <stdint.h>

#define CHANCORE_HEADER_FIRST 0xABU
#define CHANCORE_HEADER_SECOND 0xCDU
#define CHANCORE_ONE_WAY 0x80U  // commands from here on get no reply
#define CHANCORE_PAYLOAD_MAX 255U
#define CHANCORE_GAP_US 50000U
#define CHANCORE_PAGE_SIZE 256U

// The reply page's layout.
#define CHANCORE_REPLY_SEED 0U
#define CHANCORE_REPLY_TOKEN 1U
#define CHANCORE_REPLY_SIZE 2U
#define CHANCORE_REPLY_DATA 3U
#define CHANCORE_REPLY_MAX (CHANCORE_PAGE_SIZE - CHANCORE_REPLY_DATA)

// A handler's answer for a command it does not serve.
#define CHANCORE_UNKNOWN 0xFFFFFFFFU

// What a command does: `reply` takes up to CHANCORE_REPLY_MAX bytes; it
// returns how many it wrote (one-way commands: any number, ignored), or
// CHANCORE_UNKNOWN.
typedef uint32_t (*ChancoreHandler)(void* ctx, uint8_t command,
                                    const uint8_t* payload, uint32_t size,
                                    uint8_t* reply);

// The transport's reply page: the byte at `offset`. Called for the reply's
// bytes, the size, the seed, then the token: before the token the
// transport makes the earlier writes visible to the host.
typedef void (*ChancoreWrite)(void* ctx, uint32_t offset, uint8_t byte);

typedef struct {
  uint32_t bytes;     // bytes taken
  uint32_t frames;    // frames with a good checksum
  uint32_t answered;  // replies written
  uint32_t oneWay;    // one-way commands taken
  uint32_t unknown;   // commands no handler serves (answered with none)
  uint32_t checksum;  // frames with a bad checksum
  uint32_t gaps;      // frames cut by a gap
  uint32_t repeated;  // a frame with the token answered last (a retry)
  uint32_t overruns;  // bytes lost by the transport (chancore_overrun)
} ChancoreStats;

typedef struct {
  ChancoreStats stats;  // first: the firmware's counters over SWD
  ChancoreHandler handler;
  ChancoreWrite write;
  void* ctx;
  uint32_t state;
  uint32_t received;
  uint32_t lastByteUs;
  uint8_t token;
  uint8_t command;
  uint8_t size;
  uint8_t sum;
  uint8_t seed;
  uint8_t lastToken;
  bool answeredOnce;
  uint8_t payload[CHANCORE_PAYLOAD_MAX];
  uint8_t reply[CHANCORE_REPLY_MAX];
} Chancore;

// Start: counters cleared, waiting for a header; writes the reply page's
// first seed, `seed` (any value: the host only needs it to move).
void chancore_init(Chancore* core, ChancoreHandler handler, ChancoreWrite write,
                   void* ctx, uint8_t seed);

// One byte the host sent, at `nowUs` (a microsecond clock that wraps).
void chancore_take(Chancore* core, uint8_t byte, uint32_t nowUs);

// The transport lost bytes: counted, and any frame in progress dropped.
void chancore_overrun(Chancore* core);

// Any frame in progress dropped, nothing counted.
void chancore_resync(Chancore* core);

#endif  // CHANCORE_H
