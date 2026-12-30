/**
 * File: radiodemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The radio's demo (see radiodemo.h).
 */

#include "include/radiodemo.h"

#include <stdio.h>
#include <string.h>

#include "include/frame.h"
#include "include/text.h"
#include "include/wifi.h"

#define WIDE 32
#define BYTE_BITS 8U
#define BYTE_MASK 0xFFU

static const uint8_t colours[TV_STANDARDS][TEXT_COLOURS] = {
    [TV_PAL] = {0x2C, 0x0E, 0x0E, 0x0E, 0x9C, 0x2C},
    [TV_NTSC] = {0x1C, 0x0E, 0x0E, 0x0E, 0xAC, 0x1C}};
static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static struct {
  tv_standard_t standard;
  bool started;
  WifiState state;
  uint32_t second;
} radio;

static const char* const states[] = {
    [WIFI_OFF] = "Starting the radio",
    [WIFI_NO_FIRMWARE] = "No firmware: install Booster",
    [WIFI_NO_RADIO] = "The radio does not start",
    [WIFI_NOT_SET_UP] = "No network: set it up in Booster",
    [WIFI_JOINING] = "Joining",
    [WIFI_JOINED] = "Joined",
    [WIFI_NOT_FOUND] = "Not found: trying again",
    [WIFI_BAD_PASSWORD] = "Wrong password: trying again",
    [WIFI_FAILED] = "It failed: trying again",
    [WIFI_NO_ANSWER] = "No answer: trying again"};

// A network's name may have any byte: the TV has letters for ASCII.
static void nameLine(char line[WIDE + 1]) {
  (void)snprintf(line, WIDE + 1, "%s", wifi_name());
  for (char* at = line; *at != '\0'; at++) {
    if (*at < ' ' || *at > '~') *at = '?';
  }
}

static void show(void) {
  char name[WIDE + 1];
  char address[WIDE + 1] = "";
  char signal[WIDE + 1] = "";
  char took[WIDE + 1] = "";
  char tries[WIDE + 1];
  char time[WIDE + 1];
  nameLine(name);
  if (radio.state == WIFI_JOINED) {
    const uint32_t bytes = vcsromWifi.address;
    (void)snprintf(address, sizeof(address), "Address: %lu.%lu.%lu.%lu",
                   (unsigned long)(bytes & BYTE_MASK),
                   (unsigned long)((bytes >> BYTE_BITS) & BYTE_MASK),
                   (unsigned long)((bytes >> (2U * BYTE_BITS)) & BYTE_MASK),
                   (unsigned long)(bytes >> (3U * BYTE_BITS)));
    (void)snprintf(signal, sizeof(signal), "Signal: %ld dBm",
                   (long)vcsromWifi.signal);
    (void)snprintf(took, sizeof(took), "Joined in %lu ms",
                   (unsigned long)vcsromWifi.joinMs);
  }
  (void)snprintf(tries, sizeof(tries), "Joins tried: %lu",
                 (unsigned long)vcsromWifi.joins);
  (void)snprintf(time, sizeof(time), "The app goes on: %lu s",
                 (unsigned long)radio.second);
  TextScreen screen = {.lines = {"THE NETWORK SET UP IN BOOSTER", "", name,
                                 states[radio.state], address, signal, took,
                                 tries, time, "", "", "SELECT: one level up"},
                       .background = backgrounds[radio.standard],
                       .columns = WIDE};
  memcpy(screen.colours, colours[radio.standard], sizeof(screen.colours));
  (void)text_show(&screen);
}

bool radiodemo_start(RomemulEntry* rom, const uint8_t* image,
                     tv_standard_t standard) {
  if (!text_start(rom, image)) return false;
  memset(&radio, 0, sizeof(radio));
  radio.standard = standard;
  show();
  return true;
}

void radiodemo_poll(void) {
  if (!radio.started) {
    // Here and not in the start: it takes a second, and the text is on the TV.
    radio.started = true;
    wifi_start();
  }
  const WifiState state = wifi_poll();
  const uint32_t second =
      vcsromFrameMarks / tvFigures[radio.standard].framesPerSec;
  if (state == radio.state && second == radio.second) return;
  radio.state = state;
  radio.second = second;
  show();
}
