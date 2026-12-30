/**
 * File: netdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The network's two demos (see netdemo.h).
 */

#include "include/netdemo.h"

#include <stdio.h>
#include <string.h>

#include "include/bitmap.h"
#include "include/cardtext.h"
#include "include/fetch.h"
#include "include/input.h"
#include "include/joystick.h"
#include "include/text.h"
#include "include/wifi.h"
#include "pico/stdlib.h"

// Where the files are, and the room for one: the checks have others
// (emu/local_net.c).
#ifndef NETDEMO_BASE
#define NETDEMO_BASE                                                 \
  "https://raw.githubusercontent.com/sidecartridge/md2600-template/" \
  "main/examples/network/"
#define NETDEMO_ROOM sizeof(body)
#define NETDEMO_BODY 4096U
#endif

#define URL_MAX 256U
#define RETRY_MS 10000U
#define WIDE CARDTEXT_COLUMNS

// The picture's file: its background, its pixels and its colours
// (tools/dev/picture.py).
#define PIXELS ((size_t)BITMAP_ROWS * BITMAP_ROW_BYTES)
#define COLOURS ((size_t)BITMAP_ROWS * BITMAP_GROUPS)
#define PICTURE_BYTES (1U + PIXELS + COLOURS)

#define BAR_TOP 44U  // rows
#define BAR_BOTTOM 52U
#define WHITE 0x0EU

static const uint8_t textColours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x2C, 0x0E, 0x0E, 0x0E, 0x0E, 0x9C},
    [TV_NTSC] = {0x1C, 0x0E, 0x0E, 0x0E, 0x0E, 0xAC}};
static const uint8_t textBackgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                      [TV_NTSC] = 0x80};
static const uint8_t red[TV_STANDARDS] = {[TV_PAL] = 0x66, [TV_NTSC] = 0x46};

static uint8_t __uninitialized_ram(body)[NETDEMO_BODY];

static struct {
  tv_standard_t standard;
  bool started;
  bool asked;
  WifiState wifi;
  FetchState fetch;
  uint32_t bar;
  absolute_time_t retry;
  joystick_t joystick;
} net;

// The join, then `file` once there is a network, again ten seconds after it
// failed. True when there is something else to say.
static bool go(const char* file) {
  if (!net.started) {
    // Here and not in the start: it takes a second, and the screen is on.
    net.started = true;
    wifi_start();
  }
  const WifiState wifi = wifi_poll();
  if (net.fetch > FETCH_DONE && time_reached(net.retry)) net.asked = false;
  const bool asking = wifi == WIFI_JOINED && !net.asked;
  if (asking) {
    char url[URL_MAX];
    (void)snprintf(url, sizeof(url), "%s%s", NETDEMO_BASE, file);
    net.asked = fetch_start(url, body, NETDEMO_ROOM);
  }
  const FetchState fetch = fetch_poll();
  const bool changed = wifi != net.wifi || fetch != net.fetch;
  if (asking || fetch != net.fetch) net.retry = make_timeout_time_ms(RETRY_MS);
  net.wifi = wifi;
  net.fetch = fetch;
  return changed;
}

static void showText(void) {
  static CardLine lines[TEXT_LINES];
  memset(lines, 0, sizeof(lines));
  if (net.fetch == FETCH_REFUSED) {
    (void)snprintf(lines[0], sizeof(lines[0]), "%s: %lu", fetch_says(net.fetch),
                   (unsigned long)vcsromFetch.status);
  } else {
    (void)snprintf(lines[0], sizeof(lines[0]), "%s",
                   net.asked ? fetch_says(net.fetch) : wifi_says(net.wifi));
  }
  if (net.fetch == FETCH_DONE) {
    (void)cardtext_page((const char*)body, vcsromFetch.bytes, lines + 1);
  }
  (void)snprintf(lines[TEXT_LINES - 1], sizeof(lines[0]),
                 "FIRE: again  SELECT: up a level");
  TextScreen screen = {.background = textBackgrounds[net.standard],
                       .columns = WIDE};
  for (uint32_t i = 0; i < TEXT_LINES; i++) screen.lines[i] = lines[i];
  memcpy(screen.colours, textColours[net.standard], sizeof(screen.colours));
  (void)text_show(&screen);
}

bool nettext_start(RomemulEntry* rom, const uint8_t* image,
                   tv_standard_t standard) {
  if (!text_start(rom, image)) return false;
  memset(&net, 0, sizeof(net));
  net.standard = standard;
  joystick_init(&net.joystick);
  showText();
  return true;
}

void nettext_poll(void) {
  InputSet set;
  if (input_get(&set)) {
    joystick_set(&net.joystick, set.swcha, set.fire, set.frame);
  }
  if (joystick_next(&net.joystick) == JOYSTICK_FIRE &&
      net.fetch != FETCH_GOING) {
    net.asked = false;
  }
  if (go("hello.txt")) showText();
}

// How much of it is here; red when it does not come.
static void showBar(uint32_t columns, uint8_t colour) {
  static uint8_t __uninitialized_ram(pixels)[PIXELS];
  static uint8_t __uninitialized_ram(colours)[COLOURS];
  memset(pixels, 0, sizeof(pixels));
  memset(colours, colour, sizeof(colours));
  for (uint32_t row = BAR_TOP; row < BAR_BOTTOM; row++) {
    const bool edge = row == BAR_TOP || row == BAR_BOTTOM - 1U;
    for (uint32_t col = 0; col < BITMAP_WIDTH; col++) {
      if (edge || col < columns) bitmap_set(pixels, col, row);
    }
  }
  const BitmapPicture picture = {.pixels = pixels, .colours = colours};
  bitmap_show(&picture);
}

// The table's signature.
// NOLINTNEXTLINE(readability-non-const-parameter)
bool netpicture_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard) {
  (void)image;
  if (!bitmap_start(rom, standard)) return false;
  memset(&net, 0, sizeof(net));
  net.standard = standard;
  showBar(0, WHITE);
  return true;
}

void netpicture_poll(void) {
  const bool changed =
      go(net.standard == TV_PAL ? "planet-pal.bin" : "planet-ntsc.bin");
  const bool whole =
      net.fetch == FETCH_DONE && vcsromFetch.bytes == PICTURE_BYTES;
  if (whole) {
    const BitmapPicture picture = {.pixels = body + 1,
                                   .colours = body + 1 + PIXELS,
                                   .background = body[0]};
    if (changed) bitmap_show(&picture);
    return;
  }
  const uint32_t bar =
      vcsromFetch.total != 0U
          ? vcsromFetch.bytes * BITMAP_WIDTH / vcsromFetch.total
          : 0U;
  if (!changed && bar == net.bar) return;
  net.bar = bar;
  const bool wrong = net.fetch >= FETCH_DONE ||
                     (net.wifi != WIFI_OFF && net.wifi != WIFI_JOINING &&
                      net.wifi != WIFI_JOINED);
  showBar(bar, wrong ? red[net.standard] : WHITE);
}
