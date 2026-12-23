# How a change is checked

A change is checked on this computer while it is developed: on the host and on
emuMD2600, all in `make check`. The board and the console are for what those cannot show, before a
release. Every sample of this template is checked the same way. How to build, flash and read the
board is in [the developer tools](../tools/dev/README.md).

## The levels

| Level | What runs | What a pass shows | What it cannot show |
| --- | --- | --- | --- |
| The host | The firmware's pure logic compiled for this computer, under the address and undefined-behaviour sanitizers, and the tools' Python tests (`make -C tests/host test known-bugs`) | The logic: every case handled, no write past a buffer | Anything on the RP: timing, PIO, DMA, the cores |
| Stella | Every 2600 program alone, with no board, on emuMD2600's Stella, for PAL and NTSC, and the builds that must fail (`make -C target/atari2600 check`, then with `TV=NTSC`) | The 2600 program: its frames, its checks, its timing, on both standards, and every access of the 6507, the reads it makes and does not use included | The app, the board, and the 6507's real bus |
| emuMD2600 | The app's own C, its `main()` included, as the cartridge of a console in Stella, for PAL and NTSC, and a build that must fail (`make emu-check`) | The app and its ROM together: what it serves, the buttons, the settings, the hand-over and its reboot, the picture | Timing: the firmware takes no time there, and the 6507 waits for the board, so an app that serves too late passes. The ARM build; the bus engine, PIO and DMA (a model); `handover.c`'s wait, also a model (the host tests run the real one, on simulated pins); the radio |
| The bench | The board out of the console, read and driven through the Debug Probe (`flash.sh`, `swd.py`, the harnesses) | The firmware builds, flashes, runs and answers, with figures | The 6507: its lines settling, the console's load on the bus, the power-on race |
| The console | The board in the PAL console, read over SWD with commands that do not halt the cores | The real thing, on one console | Another console, and NTSC's timing: the console here is PAL |

`make check` runs the first three, both firmware builds, their lint and the documents' check, with
one exit code. Two of them stand on one emulator: a fault of Stella's own shows on neither, only on
the console.

## A sample's checks

While it is developed, all in `make check`:

- **the check of its 2600 program alone on Stella, for both standards**;
- **the check of the app serving it on emuMD2600, for both standards**: the counts and states of
  the run's report, its picture, and a script of what is pressed in place of a hand;
- **a build that must fail in each of the two**, for its own reason, so the check is shown to catch
  what it is for.

The firmware's sizes are measured before and after a change to memory.

Before a release, on the hardware:

- **the bench**, with figures before and after for whatever touches the cartridge bus (the bus
  engine, DMA, the linker, any timing), and the time to serve;
- **the console**, one session planned as below for everything the release changed, read and driven
  over SWD.

## The rules that protect the console

The console is a PAL Atari 2600 over 40 years old, with no reset but its power switch.

- **Serve first.** The 6507 reads its reset vector as soon as it is powered: the firmware serves
  its ROM before anything else.
- **Only power resets the 6507.** Every console power-on is a power cycle: plan them, count
  them, say why before the first, never a series.
- **One board, one Debug Probe, one UART**, shared: ask where the board is, what it runs and who
  holds the probe before using them.
- **With the console running, read the board only with commands that do not halt the cores**
  ([which ones](../tools/dev/README.md#which-commands-halt-the-cores)).
- **Read the EMUL LED first**: on and steady, the app started; blinking a code, it could not
  ([the codes](booster.md#the-start-on-the-emul-led)).
- **One physical action at a time** (a power cycle, moving the board, BOOTSEL, a cable), then
  look at the result before the next.

The step-by-step procedure of a console session is the `console-test` skill
(`.claude/skills/console-test/SKILL.md`), taken from the firmware this one builds on; its
reference page, with the margin sweep and the cold boots, is that repository's
[verification page](https://github.com/sidecartridge/vcs-rom-emulator/blob/e8574f6/docs/verification.md).
