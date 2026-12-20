---
name: console-test
description: >-
  Use when a change must be tried on the real Atari 2600 with the SidecarTridge VCS board
  (RP2350B) in it: planning the session, the bench before it, flashing, the power-ons, and
  reading the result over SWD without halting the board. Triggers on "test it on the console",
  "run it on the 2600", "a console session", "cold boot test", "flash and power-cycle".
---

<!-- Copied from vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator),
.claude/skills/console-test/SKILL.md at commit e8574f6, unchanged. -->

# A console test session

The console is a PAL Atari 2600 over 40 years old, powered by its own switch; it has no reset
but its power. The board is in its cartridge port, the Raspberry Pi Debug Probe on the board's
SWD and UART pins. Only the console's owner has hands: everything else is done through the
probe. The procedure is `docs/verification.md`'s "A console test, step by step"
([at 2405d42](https://github.com/sidecartridge/vcs-rom-emulator/blob/2405d426ca0a244a9be4182887e7589aa5ce35c8/docs/verification.md));
which commands halt the cores is `docs/tools.md`'s table. Followed as written on 2026-12-07
with the bus test ROM, one power-on: it passed with nothing changed; and on 2026-12-19 with
the hand-over build, one power-on and ten hand-overs asked with `swd.py handover --ask`.
When a session differs from it, fix the page and this skill.

## Before asking for anything

1. **Ask where the board is and what it runs** (in the console or on USB, the console on or
   off) before any `swd.py` command. A command that finds the ELF itself reads the flash, and
   every flash read halts core 0: with a generated or streamed screen running in the console
   that can jam the 6507.
2. **Pass what needs no hands first:** `make -C target/atari2600 check` (PAL and NTSC for a
   change to a 2600 program), and the build.
3. **Plan the session and say it in one message:** how many power-ons, why each, what each
   should show. Never a series of power cycles; ask before going beyond the plan.

## The session

Ask for **one physical action per message**, and wait for it to be done before the next.

1. **The bench**, the board out of the console on its own USB (power only):
   `tools/dev/flash.sh release [OPTIONS]`, then `python3 tools/dev/swd.py bench --not-in-console`
   (never with the board in the console). Keep the ELF path `flash.sh` printed.
2. **Into the console** (one action each): unplug the board's USB; with the console off, plug
   the board in; switch the console on. It powers the board, which boots and serves before the
   6507's reset vector. If it must go off again, off for ~10 s: a quick off and on can jam the
   6507.
3. **Read with no halt**, the ELF given:

   ```sh
   ELF="tools/dev/builds/elf/vcsrom-release-<build id>.elf"   # the path flash.sh printed
   python3 tools/dev/swd.py state --elf $ELF
   python3 tools/dev/swd.py word vcsromFrameMarks --elf $ELF
   python3 tools/dev/swd.py word vcsromFailMarks --elf $ELF
   ```

   A pass with the bus test ROM: served, the reset vector the first addresses, frame marks
   rising ~50 a second, 0 fail marks over several checksum passes, the band green on the TV. A
   feature's test ROM has its own counters on its page.
4. **Another build in the console** (a build that changes the bus is benched first, step 1):
   flash with the console on, powering the board (its program crashes, which is expected),
   then one power cycle: off ~10 s, on. No USB needed.

## Never

- `swd.py bench` with the board in the console, even switched off, nor `swd.py trigger
  --period-us` or `swd.py handover --pulse-ns` or `--sweep` (they drive the address lines
  too); `swd.py margin` with the console off (it needs it running, and usually ends with the
  console's program stopped).
- With the console running, any `swd.py` command but these: `state`, `load`, `crash`, `heap`,
  `handover` (its record, and `--ask` in a `--handover` build: the board then reboots itself
  once the 6507 has left for its RAM) with `--elf ELF` (the ELF `flash.sh` printed); `word SYMBOL --elf ELF` for a symbol in SRAM (a
  symbol in flash, such as `release_build_id` or a ROM array, halts core 0 even so);
  `word ADDRESS` or `read` in SRAM; `running`, `pio`, `clock`; `mdstate.py`, `boottrace.py`,
  `dpctrace.py`; and `margin --elf ELF` when the margin sweep is the test. In particular
  `postmortem` and `gdb` halt both cores even with `--elf`; `board`, `build-id` and `verify`
  read the flash, which halts core 0; `program` and `reset` take the ROM off the bus (flash only
  as step 4 says). A halt of core 0 while a generated or streamed screen's page is being
  written jams the 6507 until a power cycle.
- OpenOCD's own `reset` (only `swd.py reset`); a second program on the probe or the UART.
- An NTSC ROM on the PAL console unless asked for.

## After

Record each power-on's result with its date and build ID where the change is described, and
the count of power-ons used against the plan.
