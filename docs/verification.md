# How a change is checked

A change is checked at four levels, each showing what the others cannot: on the host, on the
emulator, on the bench and in the console. Every sample of this template is checked the same
way. How to build, flash and read the board is in [the developer tools](../tools/dev/README.md).

## The levels

| Level | What runs | What a pass shows | What it cannot show |
| --- | --- | --- | --- |
| The host | The firmware's pure logic compiled for this computer, under the address and undefined-behaviour sanitizers, and the tools' Python tests (`make -C tests/host test known-bugs`) | The logic: every case handled, no write past a buffer | Anything on the RP: timing, PIO, DMA, the cores |
| The emulator | Every 2600 program on Gopher2600, for PAL and NTSC, and the builds that must fail (`make -C target/atari2600 check`, then with `TV=NTSC`) | The 2600 program: its frames, its checks, its timing, on both standards | The board, and the 6507's real bus |
| The bench | The board out of the console, read and driven through the Debug Probe (`flash.sh`, `swd.py`, the harnesses) | The firmware builds, flashes, runs and answers, with figures | The 6507: its lines settling, the console's load on the bus, the power-on race |
| The console | The board in the PAL console, read over SWD with commands that do not halt the cores | The real thing, on one console | Another console, and NTSC's timing: the console here is PAL |

`make check` runs the host and the emulator levels, both firmware builds, their lint and the
documents' check, with one exit code.

## A sample's checks

Every sample comes with:

- **its emulator check, for both standards**, run by `make check`;
- **a build that must fail that check**, for its own reason, so the check is shown to catch what
  it is for;
- **its bench run**, with figures before and after when it touches memory or timing;
- **its console run**, planned as below, with what the TV showed.

A change to anything that faces the cartridge bus (the bus engine, DMA, the linker, any timing)
is benched before and after, and run in the console before it is committed.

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
