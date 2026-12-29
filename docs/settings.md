# Settings: what stays when the console is off

A best score, a level, the player's colours: a list of names and values in the board's flash, for your app alone. Booster gives
each app it installs 4 KB for that.

- **Use it** for what the player chose or won, up to 31 values of 95 characters.
- **Do not** for what changes in every frame, or for more than 4 KB.
- Booster's own settings, as the console's TV standard, are there too, only to be read.

## The demo

`rp/src/settingsdemo.c`: a colour, a level and the sound, a text, a number and a yes or no. Up and down choose one, left and
right change it, and fire saves. Switch the console off and on, come back, and they are as you left them. The last lines have the
app's sector and a setting of Booster's.

In [the menu](menu.md) it is "Settings", demo 16. If you put the app on the board with a probe and Booster never installed it, it
has no sector: the demo says so, and saves nothing.

## The interface

`rp/src/include/appsettings.h`:

```c
static const SettingsConfigEntry defaults[] = {
    {"BEST", SETTINGS_TYPE_INT, "0"},
    {"SOUND", SETTINGS_TYPE_BOOL, "true"},
};

appsettings_start(defaults, 2);         // in the demo's start()
best = appsettings_int("BEST");

appsettings_putInt("BEST", score);      // in RAM
appsettings_save();                     // in flash
```

Booster's, with nothing to start: `poweronSettingValue("TV_STANDARD")` (`poweron.h`), its text or `NULL`. For the standard,
[`tvsetting.h`](pal-and-ntsc.md) has it done.

## The rules

- **Never before the app serves.** A write takes 64 ms and the 2600 waits 15: the console would not start. A demo's `start()` is
  called after that.
- **Save when the player is done**: at the end of a game, or when they press fire on a page of settings. A sector of flash lasts
  some 100,000 writes: at one a frame, half an hour. A save with nothing new writes nothing.
- **The main loop stops for those 64 ms**, three or four frames; an erase may take longer as the flash gets old. The console goes on: the bus engine and core 1 run from SRAM, so
  text, banks and streaming do not notice. What the main loop feeds in every frame does: the framebuffer keeps its last picture,
  a sound its last note, and [the samples](samples.md) repeat a frame. Save where that is not seen, as when the game is over.
- **Code that core 1 runs meanwhile, and what it reads, is in SRAM**: nothing in flash can be read during a write.
  For a loop of yours, put its functions in the `Makefile`'s `SRAM_ONLY`, and
  `make sram-check` looks at them.
- **A power cut during a write loses all the settings**: the next start sees that the write did not get to its end, and has the
  defaults. No check here shows what a cut inside the erase leaves on the real flash. Nothing outside the sector is lost.
- **Add new settings at the end of the list, and never take one out**: the library reads only as many as the list has. When a
  value would mean something else, change `APPSETTINGS_VERSION`: all the old ones are ignored.
- **Write nowhere else.** Booster's settings, its table and the other apps' sectors are not yours; the one thing an app erases of
  Booster's is [the factory reset](buttons.md). After that one, an app has no sector until Booster launches it again.

## In your game's host test

`tests/host/test_game.c` builds your game with no board, so it gives the settings' functions that the game calls, as it gives
`input_get()`:

```c
#include "include/appsettings.h"

static int best;
bool appsettings_start(const SettingsConfigEntry* defaults, uint32_t count) { return defaults != NULL && count > 0; }
int appsettings_int(const char* key) { return key != NULL ? best : 0; }
bool appsettings_putInt(const char* key, int value) { best = value; return key != NULL; }
bool appsettings_save(void) { return true; }
```

## Where it is

| In the flash | Size | What |
| --- | --- | --- |
| `0x10000000` | 8 MB | Your app |
| `0x10800000` | 3.75 MB | Booster |
| `0x10BC0000` | 256 KB | The radio's firmware |
| `0x10C00000` | 4,052 KB | The apps' settings: 1,013 sectors of 4 KB |
| `0x10FF5000` | 40 KB | The table that says which sector is whose, by the app's UUID |
| `0x10FFF000` | 4 KB | Booster's settings |

The library that lays a sector out is Booster's, unchanged, in `rp/src/settings/`: the same that the Atari ST's apps have.

## What it costs

- **The image**, release builds on 2026-12-29, with the demo, against the same app before it: `.text` 33,452 to 39,436 bytes,
  `.rodata` 420,236 to 421,464, `.data` 9,316 to 10,976, `.bss` 12,096 to 12,508. And 4 KB of the heap, 8 KB for a moment at the
  start.
- **A write**: 64 ms by Booster's measure on this board; `vcsromAppSettings.writeUs` has the last one's. Not measured from here yet.

## How it is checked

All in `make check`:

1. **On the host**: `tests/host/test_appsettings.c` has a table with no end, a sector there is not, a damaged one, a flash that does
   not take the write, and that no other byte changes. `test_settings.c` is Booster's test of the library.
2. **On emuMD2600**, for PAL and NTSC (`settings_kept()` in `tests/emu/app_test.py`): three settings changed and saved, the
   flash compared byte by byte, and the same settings after a power-on; the power cut before the write, inside it, and before its last page. Two builds
   must fail: one that writes in its neighbour's sector (`emu/wrong_sector.c`), and one that writes at every change
   (`emu/saves_every_change.c`).
