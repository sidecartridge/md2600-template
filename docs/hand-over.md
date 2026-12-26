# The hand-over: changing image with the console running

The cartridge port has no reset line: once the 6507 runs, only its program decides what it reads
next, and the board cannot restart it. So before the board reboots, into Booster or into the app
itself with another program to serve, the ROM's program leaves the cartridge and waits in the
console's RAM. This page is how an app does it, what it costs and how it is checked. The contract's
own page is vcs-rom-emulator's
[The hand-over](https://github.com/sidecartridge/vcs-rom-emulator/blob/154da13/docs/handover.md).

## What it is

1. The board writes **the go word** (`$A5` at `$FEF4`) in the ROM it serves.
2. The ROM's program reads it once a frame, in VBLANK. On "go" it silences the sound, blanks the
   screen, copies a 16-byte routine to the console's RAM at `$E0` and jumps there.
3. The routine reads **the trigger**, `$1FF0`, once. The board watches for that read (A0-A11 =
   `$FF0` with CE high, held 300 ns) and reboots at once.
4. The routine counts in RAM for 329,221 cycles (276 ms on NTSC, 278 on PAL), then jumps through
   the reset vector: the ROM the board serves by then answers it, as at a power-on.

- **Choose it** whenever the board reboots while a console runs one of the app's ROMs: back to
  Booster, or to change program. Without it the console crashes and only a power cycle brings it
  back.

## The interface

The contract, taken unchanged from vcs-rom-emulator: `rp/src/include/handover.h` (the board's
side: `handover_go()`, `handover_waitTrigger()`) and `target/atari2600/src/handover.inc` (the
6507's side: `HANDOVER_CHECK`, `HANDOVER_PREPARE`, `HANDOVER_LEAVE`, `HANDOVER_ROUTINE`).

`rp/src/main.c` composes it:

- `leave(next, choice)`: call this one. The hand-over when a console runs the ROM (its frame marks
  came in the last 100 ms), the reboot at once when none does. `next` is what starts then:
  `NEXT_APP`, the app with `choice` kept, a number in [the demos' table](menu.md); `NEXT_BOOSTER`; `NEXT_SETUP`, Booster after a factory
  reset.
- `handOverAndReboot(next, choice)`, which it calls: the go word, the watch for the trigger, then
  Booster's flag or the kept word, and the reboot. With no trigger in 1.3 s the go word goes back
  and it returns: this page's demo reads the go word from its frame 60 only, 1.2 s on PAL.
- **The kept word** (`rp/src/include/keptword.h`): which program to serve at the next start, in
  SRAM a watchdog reboot keeps, with a mark against a power-on's noise, and which one was left. `keptword_set()` before the
  reboot, `keptword_take()` after the power-on check and before serving (it clears the word).
- **Who asks**: SELECT ([the buttons](buttons.md)), and [the menu](menu.md), where "The hand-over" is
  a green screen and nothing else. Over SWD,
  `vcsromNextChoice` and `vcsromHandoverAsk` (`swd.py handover --ask`) change program, and
  `vcsromBackToBooster` goes back to Booster.

## The rules

- **With a console running, never a reboot without the hand-over.**
- **The board's side:** finish everything before writing the go word (the trigger comes within a
  frame); watch for the trigger only after writing it (at a power-on the address lines wander);
  reboot at once on the trigger (every microsecond comes out of the 276 ms wait); decide what a
  missing trigger means (here: nothing changes).
- **A ROM that hands over keeps**: the go word free in the bank its program checks from; the check
  in VBLANK, after the frame's sends; its stack and RAM off `$E0`-`$EF`; nothing at the trigger's
  address (no reset code at `$FFF0`, no hotspot: not JANE, F0 or E0); the routine's bytes in one
  page. `handover_check.py` checks a ROM's side (`stay`, `go`) and the two sides' agreement
  (`agree`).

## What it costs

Measured in a PAL console:

- **No ROM served for about 6.9 ms** per reboot into itself on 2026-12-20, twice, of the 6507's 278.5 ms wait, which
  comes back through its reset vector 271.5 ms after serving. The reboots of 2026-12-25 have the same 271.5 ms.
- **The trigger** came 0.5 to 18.8 ms after the go word: the ROM checks once a frame. In the hand-over's demo, which
  checks from its frame 60 on, 991 ms after a SELECT 6 frames from its start.
- **In the ROM**: one read of the go word a frame (9 cycles when it says "stay") and 16 bytes of
  routine.

## How it is checked

1. **The emulator**: `make check` runs `handover_check.py` for PAL and NTSC: the ROM stays, goes,
   comes back through its reset vector, and three broken builds fail for their own reason; the
   board's header agrees with the ROM's include.
2. **The host**: `tests/host/test_handover.c` runs the wait for the trigger on simulated pins (the
   trigger seen once it has held, an address passed over, another address, no trigger);
   `tests/host/test_keptword.c` (the kept word's mark, range and default).
3. **emuMD2600**: `make emu-check` asks the app for it in a PAL and an NTSC console: the reboot into
   the app serves the kept word's demo, and the way back jumps to Booster. `handover.c`'s wait
   is not run there: emuMD2600's model sees the trigger, and its times are not the board's.
4. **The bench**, the board out of the console: `swd.py handover --not-in-console --pulse-ns 400
   --ask` makes the board read the trigger's address itself; the kept word must come through the
   reboot.
5. **The console**: one power-on, then `swd.py handover --ask` for each change, read with no halt:
   the outcome, the time from the go word to the trigger, the gap with no ROM; the TV changes with
   no power cycle.
