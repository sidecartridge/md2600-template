# CLAUDE.md

An app for the SidecarTridge Multi-device for Atari 2600, a cartridge built on an RP2350B: C on
the board, which serves the console its 2600 program and draws what the TV shows. Booster installs
it and starts it. It was started from
[md2600-template](https://github.com/sidecartridge/md2600-template) with
`examples/hello/apply.sh`, which took the template's demos out.

**Say here what your app is.**

## Where things are

| What | Where |
| --- | --- |
| The app's code | `rp/src/game.c`, and its entry in `rp/src/demos.c`, the table of the app's programs |
| What it calls | `fb.h`, `digits.h`, `appsettings.h`, `leds.h`, `budget.h`, `sdcard.h`, `wifi.h`, `fetch.h`, `pmod.h`, `effect.h`, `sample.h`, `text.h`, `textpage.h`, `stream.h`, `bitmap.h`, `input.h`, `commands.h`, `banks.h` in `rp/src/include`: each with its page in `docs/` |
| What starts the app and gets the console back | `rp/src/main.c` and the rest of `rp/src`: leave it as it is |
| The 2600 programs | `target/atari2600`: `fbrom.asm` shows any picture, `fbsoundrom.asm` too with recorded sounds, and `textrom.asm` or `textpagerom.asm` any text, so most apps write none |
| The checks | `tests/host` (the rules, in C), `tests/emu/app_test.py` (the app played on an emulator), `emu/` (the builds that must fail) |

Read the `md2600-app` skill (`.claude/skills/md2600-app/SKILL.md`) before you change the app: it
has the steps and the rules for each thing an app does. [Making your game](docs/your-game.md) is the
way from here to the TV. The pages of `docs/` also describe the template's demos, and those files
are not here: read them in the template's repository.

## Commands

```sh
make -C tests/host test           # the rules, in seconds
make emu-check                    # the app played on emuMD2600, PAL and NTSC
emu/emumd2600/tools/mdfw run --tv pal    # the app in a window; --tv ntsc
make check                        # everything this computer can check
./build.sh sidecartridge_vcs_16mb_rp2350b release <app_uuid>   # what Booster installs, in dist/
```

## Rules

- **PAL and NTSC, always.** Rows, lines and colours from a table for each standard, and both
  checked.
- **Check on the emulator, not on the console**, until the app is ready to be released. The
  emulator says nothing of time: a frame's work is measured on the board.
- **Nothing before the app serves.** `poweronCheck()` stays the first thing in `main()`, and SELECT
  held at power-on always goes to Booster: it is the user's way out of an app that does not work.
- **Never block the main loop.** The game's `frame()` ends in the time that a frame leaves.
- **Never a reboot with the console running but through the hand-over**: leave with
  `demos_goTo()` or `vcsromSelectAsk`.
- **A game's change comes with its check**: the rule in `tests/host`, the picture in
  `tests/emu/app_test.py`, and a build that must fail it.
- A change under `target/atari2600` is followed by `make -C target/atari2600` and `TV=NTSC`: the headers it
  writes in `rp/src/include` go in the same commit.
- A new source goes in `rp/src/CMakeLists.txt` and in `mdfw.ini`.
- Before the board or the console is touched, the rules in
  [How a change is checked](docs/verification.md#the-rules-that-protect-the-console).
