/**
 * File: appsettings.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's own settings: a list of names and values that stays
 * when the console is off, in the 4 KB of flash that Booster gives each app it
 * installs. In the demo's start(), and when the player changes one:
 *
 *   static const SettingsConfigEntry defaults[] = {
 *       {"COLOUR", SETTINGS_TYPE_INT, "3"},
 *       {"SOUND", SETTINGS_TYPE_BOOL, "true"},
 *   };
 *   appsettings_start(defaults, 2);
 *   hue = appsettings_int("COLOUR");
 *   ...
 *   appsettings_putInt("COLOUR", hue);
 *   appsettings_save();  // the main loop stops for some 64 ms
 *
 * Booster's settings, the console's TV standard among them, are only read:
 * poweronSettingValue("TV_STANDARD") (poweron.h). The page: docs/settings.md.
 *
 * After md-microfirmware-template's rp/src/aconfig.c, an Atari ST app's, at
 * commit cd3f930. The library is Booster's (settings/settings.h).
 */

#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#include "settings/settings.h"

// Stored settings of another version are ignored, and the defaults load:
// change it when a value that is stored would now mean something else.
#define APPSETTINGS_VERSION 1U
#define APPSETTINGS_MAX 31U  // in the sector, after the library's own entry

// Read over SWD.
typedef struct {
  int32_t sector;   // the app's, of Booster's 1,013; -1 when it has none
  uint32_t loaded;  // 1 when the sector had settings of this version
  uint32_t writes;  // since the start
  uint32_t same;    // saves with nothing new: the flash was not written
  uint32_t failed;
  uint32_t writeUs;  // the last write, in microseconds
} AppSettings;
extern volatile AppSettings vcsromAppSettings;

// Load them, once the ROM is served and never before: what is stored, and the
// default of what is not. False when the app has no sector: Booster gives it
// one when it launches it, and with none the defaults are there and
// appsettings_save() does nothing. A name has capitals, digits and _, 29 at
// most, and a value 95 characters. Add new ones at the end and never take one
// out: the library reads only as many as `count`.
bool appsettings_start(const SettingsConfigEntry* defaults, uint32_t count);

// A setting by its name: 0, false or "" for a name that is not in the list.
int appsettings_int(const char* key);
bool appsettings_bool(const char* key);
const char* appsettings_text(const char* key);

// Change one, in RAM. False when the name is not in the list.
bool appsettings_putInt(const char* key, int value);
bool appsettings_putBool(const char* key, bool value);
bool appsettings_putText(const char* key, const char* value);

// Write them all, from the main loop: the console is served meanwhile, but this
// core waits, its interrupts off, and nothing in flash can be read. When
// nothing changed it writes nothing: a sector lasts some 100,000 writes, so
// save when the player is done, never in every frame. False when it could not.
// A power cut in the middle loses them all, and the defaults load.
bool appsettings_save(void);

#endif  // APPSETTINGS_H
