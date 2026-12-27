// units: rp/src/stream.c
// The streaming of a frame's code: which piece is written at each thing that
// the 6507 does. Core 1's loop runs on a list of them, and ends with the list.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hardware/pio.h"
#include "include/markpage.h"
#include "include/romemul.h"
#include "include/stream.h"
#include "pico/multicore.h"
#include "test.h"

#define REGION_B 0x700U
#define PIECES 6U

// The watchers, in the order they are started: A, B and the frame mark.
static uint32_t watched[4];
static int watchers;
static int available = 4;
static const char* events;  // 'A', 'B', and 'm' for the mark
static char written[64];
static bool something;
static uint32_t now;
static jmp_buf over;

int romemul_hotspotStart(uint32_t first) {
  if (watchers == available) return -1;
  watched[watchers] = first;
  return watchers++;
}
bool pio_sm_is_rx_fifo_empty(PIO pio, uint machine) {
  CHECK_EQ(pio, ROMEMUL_HOTSPOT_PIO);
  if (*events == '\0') longjmp(over, 1);
  return *events != "ABm"[machine];
}
uint32_t pio_sm_get(PIO pio, uint machine) {
  (void)pio;
  events++;
  return watched[machine];
}
uint32_t time_us_32(void) { return now += 5U; }
void multicore_launch_core1(void (*entry)(void)) {
  if (setjmp(over) == 0) entry();
}
static bool write(uint32_t piece) {
  if (piece == 0U && !something) return false;
  const size_t at = strlen(written);
  written[at] = (char)('0' + piece);
  written[at + 1U] = '\0';
  return true;
}

// The pieces written for a list of events.
static const char* pieces(const char* list, bool some) {
  events = list;
  something = some;
  written[0] = '\0';
  watchers = 0;
  memset((void*)&vcsromStream, 0, sizeof(vcsromStream));
  CHECK(stream_start(REGION_B, PIECES, write));
  return written;
}

int main(void) {
  CHECK(strcmp(pieces("mABABAB", true), "012345") == 0);
  CHECK_EQ(watched[0], 0);
  CHECK_EQ(watched[1], REGION_B);
  CHECK_EQ(watched[2], MARKPAGE_FRAME_1);
  CHECK_EQ(vcsromStream.entries, 6);
  CHECK_EQ(vcsromStream.pieces, 6);
  CHECK_EQ(vcsromStream.incomplete, 0);
  CHECK_EQ(vcsromStream.writeMaxUs, 5);
  // Frame after frame.
  CHECK(strcmp(pieces("mABABABmABABABm", true), "01234501234501") == 0);
  CHECK_EQ(vcsromStream.frames, 3);
  CHECK_EQ(vcsromStream.incomplete, 0);
  // Started in the middle of a frame: nothing until its end.
  CHECK(strcmp(pieces("BABmAB", true), "012") == 0);
  // Nothing to show: nothing written, and no frame is counted or cut.
  CHECK(strcmp(pieces("mABmAB", false), "") == 0);
  CHECK_EQ(vcsromStream.frames, 0);
  CHECK_EQ(vcsromStream.incomplete, 0);
  // Never in the region that the 6507 has just entered.
  CHECK(strcmp(pieces("mAAAB", true), "012") == 0);
  CHECK(strcmp(pieces("mABBBA", true), "0123") == 0);
  // More entries than pieces, and fewer.
  CHECK(strcmp(pieces("mABABABABAB", true), "012345") == 0);
  CHECK(strcmp(pieces("mABAmAB", true), "0123012") == 0);
  CHECK_EQ(vcsromStream.incomplete, 1);
  // A watcher short: it does not start.
  available = 2;
  watchers = 0;
  CHECK(!stream_start(REGION_B, PIECES, write));
  TEST_END();
}
