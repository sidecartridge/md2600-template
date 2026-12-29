# PAL and NTSC: one app for both consoles

A 2600 program draws every line of its frame itself, so its frame is a property of the program,
not of the console: a PAL console needs 312 lines at 50 Hz, an NTSC one 262 lines at 60 Hz, and the
two standards' colour numbers give different hues. A ROM is built for one standard. This page is
how the app holds both builds in one image, serves the one for the console, and how each is
checked. The ROMs' side, the `TV=NTSC` build and its timers, is vcs-rom-emulator's
[The test ROMs](https://github.com/sidecartridge/vcs-rom-emulator/blob/154da13/docs/test-roms.md#the-6502-side).

## What it is

1. **Every ROM is built twice.** `make -C target/atari2600` builds the PAL ROMs and writes their
   headers in `rp/src/include`; `make -C target/atari2600 TV=NTSC` builds the NTSC ROMs and writes
   their own (`hand_firmware.h` with `hand_rom`, and `hand_ntsc_firmware.h` with `hand_ntsc_rom`).
   The firmware links both.
2. **Booster says which standard to serve**, in its global settings, by the key `TV_STANDARD`: `PAL` or `NTSC`. It is
   the one the user forces in Booster's web pages, or else the one of the console it last ran on.
3. **The app reads it before serving**, after the power-on check, and copies that standard's ROM
   into the bus engine's SRAM, a few tens of microseconds before serving (see
   [what it costs](#what-it-costs)).

The figures below are the template's ROMs' (312 and 262 lines). The frame's time is the lines at
76 cycles each, at the standard's 6507 clock.

| | PAL | NTSC |
| --- | --- | --- |
| Lines a frame | 312: VSYNC 3, VBLANK 45, visible 228, overscan 36 | 262: VSYNC 3, VBLANK 37, visible 192, overscan 30 |
| Frames a second | 49.86 (50 marks a second on the test console) | 59.92 |
| A frame | 20.06 ms | 16.69 ms |
| The 6507's clock | 1,182,298 Hz | 1,193,182 Hz |
| The hand-over test ROM's green | `$56` | `$C6` |

- **Choose it** in every app: the template's ROMs and the board's side are written for both
  standards from the start. Adding NTSC to a game written for PAL only means finding every frame
  count, timer and colour again.

## The colours

A colour is a byte: the hue in its high four bits, how light it is in the low four, even numbers only, from `0` (dark) to
`E` (light). `$56` on PAL is a green, and on NTSC a magenta. These are the hues as emuMD2600 shows them; a TV's own
are near.

| Hue | PAL | NTSC |
| --- | --- | --- |
| `$0x` | grey | grey |
| `$1x` | grey | yellow |
| `$2x` | yellow | orange, brown when dark |
| `$3x` | yellow-green | red-orange |
| `$4x` | orange | red |
| `$5x` | green | magenta |
| `$6x` | red, pink when light | purple |
| `$7x` | green-blue | violet |
| `$8x` | magenta | blue |
| `$9x` | light blue | light blue |
| `$Ax` | purple | cyan |
| `$Bx` | blue | green-blue |
| `$Cx` | violet | green |
| `$Dx` | blue-violet | yellow-green |
| `$Ex` | grey | olive |
| `$Fx` | grey | brown |

## The interface

- `rp/src/include/tvsetting.h`: `tv_standard_t` (`TV_PAL`, `TV_NTSC`); `tvFigures[standard]`, each
  standard's figures as data (its setting's value, lines, frames a second, the 6507's clock);
  `tvsetting_standard(measured)`, which gives `TV_NTSC` for `POWERON_TV_NTSC` and `TV_PAL` otherwise.
- `rp/src/include/poweron.h` (Booster's, taken unchanged): `poweronTvStandard()` reads the global
  setting `TV_STANDARD` in place and answers `POWERON_TV_PAL`, `POWERON_TV_NTSC` or
  `POWERON_TV_UNKNOWN` (neither forced nor measured, or no settings); `poweronSettingValue(key)` reads any other
  global setting the same way. Their SDK-free forms, `poweronTvStandardIn(sector)` and
  `poweronSettingValueIn(sector, key)`, take the sector as an argument, for the host tests.
- `rp/src/main.c` composes them: `demo->rom[standard]` is the ROM served, and every value the board
  writes into a ROM is indexed by the standard too (`hues[standard]` in `banksdemo.c`).
- `vcsromTvStandard` holds the standard served (0 PAL, 1 NTSC), read over SWD with
  `swd.py word vcsromTvStandard --elf ELF`.

## The rules

- **Write for NTSC's tighter frame, then check both.** NTSC's VBLANK has 37 lines and its overscan
  30, against PAL's 45 and 36: work that fits PAL's VBLANK can overrun NTSC's, and the frame grows
  past 262 lines. A frame's timer values (`TIM64T`) are the standard's, never shared.
- **No PAL constant on the board's side.** Lines, frame rates, frame counts, colours and the 6507's
  clock come from `tvFigures` or a table indexed by the standard; a value that differs between the
  builds of one ROM is read from that standard's header, never written in C.
- **Absent, empty or unknown means PAL.** The setting is written by Booster; an older Booster, a
  factory reset or a board that never ran Booster in a console leaves it absent or empty.
- **A user may force it**: the standard is then the one they chose, whatever the console is. An app does nothing for it.
- **Not forced, the value is the console Booster last ran on**, not necessarily this one: at a power-on with
  the app selected, Booster does not run. A board moved to a console of the other standard serves
  the old standard until Booster runs once in the new console.
- **The app never measures the standard itself.** Booster measures it when it starts, or has the user's choice, and
  writes the setting; the app takes that value as it is.
- **Never save the global settings.** A save writes the app's own list of keys and drops every key
  it does not know (Booster's slot, this one). Read in place only.
- **Two values, no more.** The timing tells the crystal, not the TV: no PAL-60 and no SECAM.

## What it costs

Against the same app with the PAL ROM only, release builds. The sizes were measured on this code
on 2026-12-22, the times on 2026-12-20 with the template's earlier settings reader, before Booster's
`poweron.c` replaced it. With Booster's: [serving](serving.md#what-it-costs).

- **Flash and SRAM**: `.rodata` +4,124 bytes (the second 4 KB ROM), `.text` +128, `.bss` +4. Only
  one ROM is in the bus engine's SRAM at a time.
- **Time before serving**: about 25 µs, the earlier reader's scan of Booster's settings sector. Cold in
  a PAL console, serving at 382 µs after the SDK's timer starts (354 and 361 µs before), and the
  6507 read its reset vector 14.7 ms after that. Warm on the bench, after a reset through the
  probe: 2,752 and 2,758 µs (2,725 to 2,738 µs before, ten boots).
- **The ROMs**: the hand-over test ROM's two builds differ in 4 bytes (`$F024`, `$F04E`, `$F052`,
  `$F05D`: the timers, the visible lines and the colour).

## How it is checked

1. **The ROM alone**: `make check` runs every ROM on Stella for PAL and for NTSC: every frame has
   the standard's lines. A copy of each build with the other standard's VBLANK timer must fail on
   its line count: 270 lines on NTSC with PAL's timer, 304 on PAL with NTSC's.
2. **The host**: `tests/host/test_tvsetting.c` (Booster's reading and the app's choice: erased
   flash, a wrong magic, `TV_STANDARD` NTSC, PAL, empty and unknown, random entries after the last
   key) and `tests/host/test_tvfigures.py` (the
   board's line counts against the ROM's).
3. **The app on emuMD2600**: `make emu-check` runs it in a console of each standard: the standard served
   is the setting's, also when it is not the console's, and PAL when it is absent, empty or unknown;
   the lines and the picture are those of the ROM run alone. A build that always serves PAL must
   fail. It shows no timing.
4. **The bench**, the board out of the console, with the earlier settings reader: the release build
   serves the PAL ROM when the setting is absent (`vcsromTvStandard` 0, the served 4 KB read back
   over SWD equals `hand_rom`); a temporary build forcing NTSC serves `hand_ntsc_rom`.
5. **The console**: a cold power-on in a PAL console with each reader, `TV_STANDARD` set to PAL by Booster in the
   second: 50 frame marks a second, no fail mark, `vcsromTvStandard` 0. **NTSC is checked on the emulator
   and the bench only**: no NTSC console has run this app yet.
