#!/usr/bin/env python3
"""chancore_test — the command channel's protocol (rp/src/chancore.c),
compiled for the host and fed frames: echoes of every size and byte value,
the reply page written with the token last, the header found again after
garbage, a bad checksum, a gap (and a timer that wraps), one-way and unknown
commands, a repeated token, an overrun, the seed wrapping.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/chancore_test.py at commit b2e657c, unchanged.

    python3 tools/dev/chancore_test.py

Needs a host C compiler (`cc`). Exits 0 when every case passes. Standard
library only.
"""

import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(REPO, "rp", "src")

DRIVER = r"""
#include <stdio.h>
#include <string.h>
#include "chancore.h"

#define ECHO 0x01
#define LOG 0x80
static uint8_t page[CHANCORE_PAGE_SIZE];
static uint32_t writes, lastOffset;
static uint8_t logged[4096];
static uint32_t loggedCount;
static int failures;

static void write(void* ctx, uint32_t offset, uint8_t byte) {
  (void)ctx;
  page[offset] = byte;
  writes++;
  lastOffset = offset;
}

static uint32_t handle(void* ctx, uint8_t command, const uint8_t* payload,
                       uint32_t size, uint8_t* reply) {
  (void)ctx;
  if (command == ECHO) {
    memcpy(reply, payload, size < CHANCORE_REPLY_MAX ? size
                                                    : CHANCORE_REPLY_MAX);
    return size;
  }
  if (command == LOG) {
    memcpy(logged + loggedCount, payload, size);
    loggedCount += size;
    return 0;
  }
  return CHANCORE_UNKNOWN;
}

#define CHECK(cond, ...)                         \
  do {                                           \
    if (!(cond)) {                               \
      failures++;                                \
      printf("FAIL line %d: ", __LINE__);        \
      printf(__VA_ARGS__);                       \
      printf("\n");                              \
    }                                            \
  } while (0)

static Chancore core;
static uint32_t now = 1000;

static void send(const uint8_t* bytes, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    chancore_take(&core, bytes[i], now);
    now += 4;  /* a read every 4 us */
  }
}

/* A frame into `out`: its length. */
static uint32_t frame(uint8_t* out, uint8_t token, uint8_t command,
                      const uint8_t* payload, uint32_t size, uint8_t delta) {
  uint32_t n = 0;
  uint8_t sum = (uint8_t)(token + command + size);
  out[n++] = 0xAB;
  out[n++] = 0xCD;
  out[n++] = token;
  out[n++] = command;
  out[n++] = (uint8_t)size;
  for (uint32_t i = 0; i < size; i++) {
    out[n++] = payload[i];
    sum = (uint8_t)(sum + payload[i]);
  }
  out[n++] = (uint8_t)(sum + delta);
  return n;
}

/* Send an echo with the page's seed as its token; check the reply. */
static int echo(const uint8_t* payload, uint32_t size) {
  static uint8_t buf[300];
  const uint8_t token = page[CHANCORE_REPLY_SEED];
  const uint32_t answered = core.stats.answered;
  send(buf, frame(buf, token, ECHO, payload, size, 0));
  const uint32_t want = size < CHANCORE_REPLY_MAX ? size : CHANCORE_REPLY_MAX;
  int ok = core.stats.answered == answered + 1 &&
           page[CHANCORE_REPLY_TOKEN] == token &&
           page[CHANCORE_REPLY_SEED] == (uint8_t)(token + 1) &&
           page[CHANCORE_REPLY_SIZE] == want &&
           memcmp(page + CHANCORE_REPLY_DATA, payload, want) == 0 &&
           lastOffset == CHANCORE_REPLY_TOKEN;
  CHECK(ok, "echo of %u bytes, token %u", size, token);
  return ok;
}

int main(void) {
  uint8_t payload[256], buf[600];
  chancore_init(&core, handle, write, NULL, 7);
  CHECK(page[CHANCORE_REPLY_SEED] == 7 && page[CHANCORE_REPLY_TOKEN] == 6 &&
        page[CHANCORE_REPLY_SIZE] == 0, "the first page");

  /* Every size, every byte value; every 4th payload one value repeated. */
  for (uint32_t n = 0; n < 256; n++) {
    uint32_t size = (n * 37) % 256;
    for (uint32_t i = 0; i < size; i++) {
      payload[i] = n % 4 == 0 ? (uint8_t)n : (uint8_t)(n * 31 + i * 7);
    }
    echo(payload, size);
  }
  CHECK(core.stats.frames == 256 && core.stats.checksum == 0,
        "256 frames: %u, %u bad", core.stats.frames, core.stats.checksum);

  /* Garbage, a doubled first header byte, the header inside a payload. */
  const uint8_t junk[] = {0x00, 0xCD, 0xAB, 0x12, 0xAB, 0xAB};
  send(junk, sizeof junk);
  /* Now waiting for $CD after $AB $AB: the frame's own header follows,
     so $AB $CD arrives: still a header. */
  const uint8_t inner[] = {0xAB, 0xCD, 0xAB, 0xCD};
  echo(inner, sizeof inner);

  /* A bad checksum: counted, not answered; the next one is. */
  uint8_t seed = page[CHANCORE_REPLY_SEED];
  uint32_t answered = core.stats.answered;
  send(buf, frame(buf, seed, ECHO, inner, 4, 1));
  CHECK(core.stats.checksum == 1 && core.stats.answered == answered &&
        page[CHANCORE_REPLY_SEED] == seed, "a bad checksum");
  echo(inner, 4);

  /* A gap inside a frame: counted, the frame dropped; then one answered. */
  seed = page[CHANCORE_REPLY_SEED];
  answered = core.stats.answered;
  uint32_t n = frame(buf, seed, ECHO, payload, 10, 0);
  send(buf, 6);
  now += CHANCORE_GAP_US + 1;
  send(buf + 6, n - 6);
  CHECK(core.stats.gaps == 1 && core.stats.answered == answered,
        "a gap: %u gaps", core.stats.gaps);
  echo(payload, 10);
  /* A pause of exactly the gap is not one. */
  seed = page[CHANCORE_REPLY_SEED];
  n = frame(buf, seed, ECHO, payload, 10, 0);
  send(buf, 6);
  now += CHANCORE_GAP_US - 4;
  send(buf + 6, n - 6);
  CHECK(core.stats.gaps == 1 && page[CHANCORE_REPLY_TOKEN] == seed,
        "a pause of the gap");
  /* The microsecond timer wrapping inside a frame. */
  now = 0xFFFFFFF0U;
  echo(payload, 20);
  CHECK(core.stats.gaps == 1, "the timer wrapping");

  /* One-way: taken, not answered; an unknown one counted too. */
  seed = page[CHANCORE_REPLY_SEED];
  answered = core.stats.answered;
  const uint32_t writesBefore = writes;
  send(buf, frame(buf, seed, LOG, payload, 40, 0));
  send(buf, frame(buf, seed, 0x99, payload, 3, 0));
  CHECK(core.stats.oneWay == 2 && core.stats.unknown == 1 &&
        core.stats.answered == answered && writes == writesBefore &&
        loggedCount == 40 && memcmp(logged, payload, 40) == 0,
        "one-way");

  /* An unknown command with a reply: answered with none. */
  seed = page[CHANCORE_REPLY_SEED];
  send(buf, frame(buf, seed, 0x42, payload, 2, 0));
  CHECK(core.stats.unknown == 2 && page[CHANCORE_REPLY_TOKEN] == seed &&
        page[CHANCORE_REPLY_SIZE] == 0, "an unknown command");

  /* The same token twice (a retry): both answered, counted. */
  seed = page[CHANCORE_REPLY_SEED];
  send(buf, frame(buf, seed, ECHO, payload, 5, 0));
  send(buf, frame(buf, seed, ECHO, payload, 5, 0));
  CHECK(core.stats.repeated == 1 && page[CHANCORE_REPLY_TOKEN] == seed,
        "a repeated token: %u", core.stats.repeated);

  /* An overrun in a frame: counted, the frame dropped, the next taken. */
  seed = page[CHANCORE_REPLY_SEED];
  answered = core.stats.answered;
  n = frame(buf, seed, ECHO, payload, 30, 0);
  send(buf, 12);
  chancore_overrun(&core);
  send(buf + 12, n - 12);
  CHECK(core.stats.overruns == 1 && core.stats.answered == answered,
        "an overrun");
  echo(payload, 30);

  /* The seed wrapping through 255 and 0. */
  for (int i = 0; i < 300; i++) echo(payload, 1);

  if (failures == 0) {
    printf("ok: %u frames, %u answered, %u bytes\n", core.stats.frames,
           core.stats.answered, core.stats.bytes);
  }
  return failures != 0;
}
"""


def main():
    cc = shutil.which("cc")
    if not cc:
        sys.exit("needs a host C compiler (cc)")
    with tempfile.TemporaryDirectory() as tmp:
        driver = os.path.join(tmp, "driver.c")
        exe = os.path.join(tmp, "chancore_test")
        with open(driver, "w") as f:
            f.write(DRIVER)
        subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1",
                        "-I", os.path.join(SRC, "include"),
                        os.path.join(SRC, "chancore.c"), driver, "-o", exe],
                       check=True)
        run = subprocess.run([exe], capture_output=True, text=True)
        print(run.stdout, end="")
        if run.returncode != 0:
            print("chancore_test: FAILED")
            sys.exit(1)
        print("chancore_test: OK")


if __name__ == "__main__":
    main()
