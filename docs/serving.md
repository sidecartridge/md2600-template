# Serving a ROM: the bus engine

The app answers every address the 6507 puts on the cartridge bus with a byte of the ROM, from
SRAM, with no CPU on a byte's path. This page is what the engine gives an app, what an app must
do for it, what it costs and how it is checked. The engine's own page, with how it works and how
it was measured, is vcs-rom-emulator's
[The bus engine](https://github.com/sidecartridge/vcs-rom-emulator/blob/154da13/docs/bus-engine.md);
the bus itself is its [The Atari 2600's bus](https://github.com/sidecartridge/vcs-rom-emulator/blob/154da13/docs/2600-bus.md).

## What it is

Two PIO state machines and a DMA chain (`rp/src/romemul.pio`, `rp/src/romemul.c`, taken unchanged
from vcs-rom-emulator): the address state machine reads A0-A11 whenever they change while CE (the
port's A12) is high, a DMA channel turns the address into the ROM byte's place in SRAM, a second
one hands the byte to the data state machine, which drives D0-D7 while CE is high and lets go of
them while it is low. The cores are free for the app.

- **Choose it always**: every 2600 program the app runs is served this way.

## The interface

`rp/src/include/romemul.h`:

- `romemul_start(rom)`: starts serving the 4 KB at `rom` (in SRAM, aligned to its size); false if
  the engine could not start. The ROM can be changed in place while it is served.
- `romemul_watchStart(address)`, `romemul_watchTake(sm)`: a watcher state machine counts the
  6507's reads of one address, the way the app knows [a frame](frame.md) went by.
- `romemul_setClkdiv()`: slows the state machines, for the margin sweep only.

`rp/src/main.c` is the example: the power-on check, then the ROM copied into `romSram` and
`romemul_start()`, then everything else.

## The rules

- **Serve first.** The 6507 reads its reset vector about 15 ms after the board serves, cold, and
  the cartridge port has no reset line: only a power cycle brings it back. Nothing comes between
  the power-on check and `romemul_start()` but the ROM's copy.
- **The ROM in uninitialised SRAM.** `romSram` is `__uninitialized_ram`: crt0 neither zeroes it
  nor copies it, so it costs no time before serving. Every other static variable does: crt0
  zeroes `.bss` and copies `.data` before `main()`, on the boot ROM's slow clock. Keep large
  buffers out of them (uninitialised RAM, or the heap); vcs-rom-emulator measured roughly 50 KB
  in all before serving gets later.
- **Timed code in SRAM.** Code that waits on the bus runs from SRAM
  (`__no_inline_not_in_flash_func`): a flash fetch can stall it for microseconds. `make check`
  checks the names in the `Makefile`'s `SRAM_FUNCTIONS` in both builds.
- **Never halt core 0 while the console runs** a screen the app generates, and read the board only
  with commands that do not halt ([which ones](../tools/dev/README.md#which-commands-halt-the-cores)).

## What it costs

Measured on this firmware on 2026-12-25, v1.0.0's release build with its menu and eight demos:

- **The engine, on the bench** (`swd.py bench --not-in-console`, three runs for each demo): 182 ns mean and 221
  ns at most from an address change to its byte, 188 ns at most from CE raised, D0-D7 let go 79 ns after
  CE falls; some 12,300 lookups a run, none wrong. The console's 6507 needs the byte about 480 ns after the
  address.
- **Serving, warm** (after the hand-over's reboots): 2,058 µs at most after the SDK's timer starts, 325 µs after
  `main()` begins (the power-on check, the 4 KB copy, the engine's start).
- **Serving, cold, in a PAL console**: 394 µs after the SDK's timer starts. The 6507's first reads were the reset
  vector, 15.2 ms after the board served.
- **The image**: `.rodata` grows by the ROM's 4 KB, `.data` by the timed code copied to SRAM;
  the bench's buffers add 5 KB of `.bss`.

## How it is checked

The levels are in [How a change is checked](verification.md).

1. **The emulator**: the ROM alone on emuMD2600's Stella, and the app serving it on emuMD2600, for
   PAL and NTSC, in `make check`. Neither shows whether the app serves in time.
2. **The bench**, the board out of the console: `swd.py bench --not-in-console` (every byte right,
   and how fast); `boot_harness.py --boots 10` (the time to serve); with
   `VCSROM_BOOT_TRACE=1 tools/dev/flash.sh release`, `boottrace.py ELF` (the boot's steps and the
   crystal's start).
3. **The console**, one cold power-on: `swd.py state --elf ELF` with no halt shows whether the
   reset vector came first among the first addresses and how long after serving, and the frame
   marks. The procedure is the `console-test` skill.
