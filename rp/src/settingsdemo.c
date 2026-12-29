/**
 * File: settingsdemo.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The settings' demo (see settingsdemo.h).
 */

#include "include/settingsdemo.h"

#include <stdio.h>
#include <string.h>

#include "include/appsettings.h"
#include "include/input.h"
#include "include/joystick.h"
#include "include/poweron.h"
#include "include/text.h"

#define COLUMNS 32
#define LINE_BYTES 48  // with any value; text_show() cuts it at COLUMNS
#define LEVEL_MAX 9
#define US_PER_MS 1000U
#define NO_DIRECTION 0xF0U  // SWCHA's bits of player 0: 0 is pressed
#define STALE_FRAMES 2U

// The app's list. Add new ones at the end; never take one out.
static const SettingsConfigEntry defaults[] = {
    {"COLOUR", SETTINGS_TYPE_STRING, "white"},
    {"LEVEL", SETTINGS_TYPE_INT, "1"},
    {"SOUND", SETTINGS_TYPE_BOOL, "true"},
};
enum { COLOUR, LEVEL, SOUND, SETTINGS };

// COLOUR's values, and what each is on the TV.
static const struct {
  const char* name;
  uint8_t hue[TV_STANDARDS];
} colours[] = {
    {"white", {[TV_PAL] = 0x0E, [TV_NTSC] = 0x0E}},
    {"gold", {[TV_PAL] = 0x2C, [TV_NTSC] = 0x1C}},
    {"green", {[TV_PAL] = 0x5C, [TV_NTSC] = 0xCC}},
    {"blue", {[TV_PAL] = 0x9C, [TV_NTSC] = 0xAC}},
};
#define COLOURS (sizeof(colours) / sizeof(colours[0]))

static const uint8_t backgrounds[TV_STANDARDS] = {[TV_PAL] = 0xD0,
                                                  [TV_NTSC] = 0x80};

static struct {
  tv_standard_t standard;
  joystick_t joystick;
  bool centred;  // the stick, once: it may be held from the menu
  uint32_t cursor;
  const char* said;
} demo;

// The stored name's place in the list, or the first one's.
static uint32_t colour(void) {
  for (uint32_t i = 0; i < COLOURS; i++) {
    if (strcmp(appsettings_text("COLOUR"), colours[i].name) == 0) return i;
  }
  return 0;
}

static void show(void) {
  char lines[SETTINGS][LINE_BYTES];
  char sector[LINE_BYTES];
  char booster[LINE_BYTES];
  const uint32_t hue = colour();
  const volatile AppSettings* const app = &vcsromAppSettings;
  (void)snprintf(lines[COLOUR], LINE_BYTES, "%c Colour: %s",
                 demo.cursor == COLOUR ? '>' : ' ', colours[hue].name);
  (void)snprintf(lines[LEVEL], LINE_BYTES, "%c Level:  %d",
                 demo.cursor == LEVEL ? '>' : ' ', appsettings_int("LEVEL"));
  (void)snprintf(lines[SOUND], LINE_BYTES, "%c Sound:  %s",
                 demo.cursor == SOUND ? '>' : ' ',
                 appsettings_bool("SOUND") ? "on" : "off");
  if (app->sector < 0) {
    (void)snprintf(sector, sizeof(sector), "No sector: Booster gives it");
  } else if (app->writes == 0U) {
    (void)snprintf(sector, sizeof(sector), "In flash, the sector %ld",
                   (long)app->sector);
  } else {
    (void)snprintf(sector, sizeof(sector), "Sector %ld, in %lu ms",
                   (long)app->sector,
                   (unsigned long)(app->writeUs / US_PER_MS));
  }
  const char* const standard = poweronSettingValue("TV_STANDARD");
  (void)snprintf(booster, sizeof(booster), "Booster's TV_STANDARD: %.4s",
                 standard != NULL ? standard : "none");
  const uint8_t chosen = colours[hue].hue[demo.standard];
  const TextScreen screen = {
      .lines = {"SETTINGS THAT STAY", NULL, lines[COLOUR], lines[LEVEL],
                lines[SOUND], NULL, "Left, right: change  Fire: save",
                demo.said, sector, NULL, booster,
                "SELECT, let go: one level up"},
      .colours = {chosen, chosen, chosen, 0x0E, 0x0E, 0x0E},
      .background = backgrounds[demo.standard],
      .columns = COLUMNS};
  (void)text_show(&screen);
}

// The chosen setting, one step up or down: in RAM only.
static void change(bool more) {
  if (demo.cursor == COLOUR) {
    const uint32_t next = colour() + (more ? 1U : COLOURS - 1U);
    (void)appsettings_putText("COLOUR", colours[next % COLOURS].name);
  } else if (demo.cursor == LEVEL) {
    const int level = appsettings_int("LEVEL") + (more ? 1 : -1);
    if (level < 1 || level > LEVEL_MAX) return;
    (void)appsettings_putInt("LEVEL", level);
  } else {
    (void)appsettings_putBool("SOUND", !appsettings_bool("SOUND"));
  }
  demo.said = "Changed, not saved";
}

bool settingsdemo_start(RomemulEntry* rom, const uint8_t* image,
                        tv_standard_t standard) {
  memset(&demo, 0, sizeof(demo));
  demo.standard = standard;
  joystick_init(&demo.joystick);
  if (!text_start(rom, image)) return false;
  (void)appsettings_start(defaults, SETTINGS);
  demo.said = vcsromAppSettings.loaded != 0U ? "Read from flash"
                                             : "Nothing stored: the defaults";
  show();
  return true;
}

void settingsdemo_poll(void) {
  InputSet set;
  if (input_get(&set) && input_staleFrames() <= STALE_FRAMES) {
    if ((set.swcha & NO_DIRECTION) == NO_DIRECTION) demo.centred = true;
    joystick_set(&demo.joystick, demo.centred ? set.swcha : NO_DIRECTION,
                 set.fire, set.frame);
  } else {
    joystick_stop(&demo.joystick);
  }
  switch (joystick_next(&demo.joystick)) {
    case JOYSTICK_UP:
      demo.cursor = (demo.cursor + SETTINGS - 1U) % SETTINGS;
      break;
    case JOYSTICK_DOWN:
      demo.cursor = (demo.cursor + 1U) % SETTINGS;
      break;
    case JOYSTICK_LEFT:
      change(false);
      break;
    case JOYSTICK_RIGHT:
      change(true);
      break;
    case JOYSTICK_FIRE:
      // Only here, when the player says so: not at every change.
      demo.said =
          appsettings_save() ? "Saved: switch off, and look" : "Not saved";
      break;
    default:
      return;
  }
  show();
}
