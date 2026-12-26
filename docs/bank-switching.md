# Bank switching: a program larger than 4 KB

The 2600 sees 4 KB of cartridge at a time, `$F000`-`$FFFF`. A larger program is cut into **banks** of
4 KB, and the program itself chooses which one is there: a read of a special address, a **hotspot**,
maps another bank from the next instruction on. This page is how an app serves such a program, and the
one moment each frame when the board can safely rewrite it: the **page work**.

## What it is

The app uses the scheme called F4: 8 banks, 32 KB. A read of `$FFF4` maps bank 0, `$FFF5` bank 1, and so
on to `$FFFB`, bank 7.

1. **The program reads a hotspot**: `bit $FFF5`. The value read means nothing.
2. **Core 1 switches.** It does nothing but wait for those reads, and gives the bus engine the new
   bank's address. The 6507 reads its next instruction from the new bank 838 ns later.
3. **The page work.** After each switch to bank 0, core 1 calls one function of yours. If the program
   comes back to bank 0 once a frame, that is a call a frame, at a moment the program chose.

The next instruction comes from the new bank, so the code around a hotspot must be the same, at the same
address, in both banks. `banksrom.asm` calls it a **hop**: `bit $FFF4+k`, then a `jmp`, repeated at the
end of every bank. 10 cycles.

- **Choose banks** when 4 KB is not enough: more code, more graphics, or a screen drawn by code the
  board writes.
- **Choose the page work** when the board must change many bytes in step with the program, and core 0
  may be busy. For a few bytes a frame, [`frame_poll()`](frame.md) on core 0 is simpler.
- **Do not choose them** for a program that fits: they take core 1 and 28 KB more of SRAM.

## The demo

`target/atari2600/src/banksrom.asm` and `rp/src/banksdemo.c`: eight bands of colour, each drawn by the
code of its own bank. The page work rewrites one byte of every bank's code, the band's colour, and the
bands move up. Bands in the wrong order mean a bank mapped late; bands that stand still mean the page
work does not run.

In [the menu](menu.md) it is "Bank switching", demo 4. With no board, from the repository's root:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 4\n60 set vcsromHandoverAsk 1\n' > build/emu/banks.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --script build/emu/banks.txt --screenshot build/emu/banks.png build/emu/app.mdfw
```

On the board, with the console running: `swd.py word vcsromNextChoice --set 4 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

**To start your own** from it: banks 1 to 7 have 3.5 KB free each, from their band to `$FE00`. Replace a
band by your code, end it with a `jmp` to the next hop, and leave `BANK_END` as it is. In `romSram` the
byte that the 6507 reads at `$F012` in bank 3 is number `3 * 4096 + 0x012`; the `.lst` and `.sym`
that the assembler leaves beside the ROM say where each of yours is. The demo's test compares its exact
picture: change the figures at the top of `tests/emu/app_test.py` with it.

## The interface

`rp/src/include/banks.h`; `banksdemo_start()` is all of it in ten lines:

- Serve bank 0 with `romemul_start()`, then copy the other banks after it in `romSram`, one after the
  other. `main.c` sizes `romSram` for 8.
- `banks_setPageWork(work)`: your function, `void work(void)`. Without it, nothing is called. It runs on
  core 1: to give it data from the main loop, finish the data first, then `__dmb()`, then write one word,
  a pointer or a number, that says it is there.
- `banks_start(romSram, &banksF4)`: before the 6507's first hotspot, which comes a few microseconds after
  its reset vector. False when it could not start: the app stops with
  [error 3](booster.md#the-start-on-the-emul-led).
- With [the capture](capture.md) or [the inputs](input-windows.md) in the same program, also
  `channel_start(romSram, 8, false)`: the switching loop takes the bytes too. Every bank then keeps
  `$F800`-`$FDFF` free. [The text's demo](text.md) does it.

`banks_start()` also takes F8 (2 banks), F6 (4) and others, but the rest of this app is F4's: `main.c`,
the bench and `banks_check.py`. Use F4, and leave the banks you do not need empty.

With the console running, `swd.py trigger --elf ELF`, with no other option, only reads the counts: the
switches; the **strays**, reads that matched no bank; and the page work's runs, its longest and its last,
and the **late** ones, not over when the program switched again.

## The rules

- **A hotspot is read, never written.** `sta $FFF5` switches too, but the ROM drives the bus at the same
  time as the 6507.
- **Any read of a hotspot switches**: no code and no data on `$FFF4`-`$FFFB` in any bank, and no index that
  can reach them. The 6507 makes reads the program does not name ([the capture](capture.md#the-rules)).
- **The program is quiet during the page work**: from its switch to bank 0 until the work is over it
  reads no hotspot and sends the board nothing. Core 1 is busy and would answer late. The demo leaves 7.4
  ms on PAL and 6 on NTSC; `banks_check.py` says how long yours is.
- **The page work never blocks**, and is short: the late runs must not grow. A power-on may count a few before
  the 6507 starts, from what is on the bus while the console powers up: 4 on ours. After a hand-over, 0.
- **The page work lives in SRAM: its code, what it calls and what it reads.** A `const` table is in flash
  unless you say otherwise (`__not_in_flash`), and a factory reset
  ([the buttons](buttons.md#the-rules)) erases flash while core 1 goes on. Name your functions in the
  `Makefile`'s `SRAM_ONLY` and your tables in its `SRAM_DATA`: `make sram-check` then checks them, and
  only them.
- **Write only what the 6507 is not running.** During the page work that is every band's code, since the
  program waits in bank 0's own.
- **The mark page, `$FE00`-`$FEFF`, is empty in every bank**, and only bank 0's program reads it: the
  board counts a frame at each read of `$FE10`, whichever bank is mapped. Leave from bank 0 too
  ([the hand-over](hand-over.md)).
- **Every bank has the reset's code**, at the same address: which bank is mapped at a reset is not the
  program's choice.
- **No two banks the same**: the board's bench tells them apart by a byte that differs, below the
  hotspots; with none, it never ends. In this demo each bank's first byte is its number.
- **Core 1 belongs to the switching** while it runs, and so do two state machines of pio2.

## What it costs

- **The image**, release builds on 2026-12-24, against the same app before it: `.text` 15,084 to 17,340
  bytes, `.rodata` 25,312 to 91,156 (the demo's two 32 KB ROMs), `.data` 7,436 to 8,388, `.bss` 10,440 to
  10,680. `romSram` goes from 4 to 32 KB, in SRAM that is not cleared at the start.
- **Before serving**: 952 more bytes of `.data` copied and 240 more of `.bss` cleared, whatever is
  served. After it, 28 KB copied before the switching is ready: 0.9 ms on vcs-rom-emulator's board, and
  the 6507's first read comes about 15 ms after the board serves ([serving](serving.md)).
- **On the board**, 2026-12-25: every switch in time with 200 ns or more from the hotspot to the next address, and
  the 6507 gives 838; at 150 ns some were late. The demo's page work, 0.4 µs at most.
- **On the 6507**: 4 cycles a switch, 10 with the jump.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **The ROM alone, on Stella**: `banks_check.py check` looks at each bank's bytes, reset and mark page,
   then at every access to the hotspots: reads only, and at least 1 ms of quiet after each switch to
   bank 0. With `--sends`, what the program sends counts too. `selftest` puts seven faults into the ROM, and each must be caught for its own reason.
2. **The app on emuMD2600** (`banked()` in `tests/emu/app_test.py`): eight switches a frame, the page
   work once a frame and never late, and a band from each bank in the colours the board wrote. Two builds
   must fail: one writes a hotspot (`emu/written_hotspot.c`), one has a page work of 9 ms
   (`emu/slow_page_work.c`).
3. **The build**: `make sram-check`.

**On the board**, before a release: whether a switch is in time, and how long
the page work takes. The emulator has a model of core 1's loop in place of the real one. The bench measures
both with the board out of the console, once the demo is served there ([the hand-over's
pulses](hand-over.md#how-it-is-checked) stand for the console): `swd.py trigger --period-us
19968 --not-in-console` runs the page work once a PAL frame until `--off`, and `swd.py bench
--not-in-console` counts the late switches. Take the page work away before `bench`, with `swd.py word
pageWork --set 0 --elf ELF`: it rewrites bytes that the bench compares.

vcs-rom-emulator's pages, with the 21 schemes and their measurements:
[Bank-switching schemes](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/schemes/README.md)
and [the page work](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/schemes/hotspots.md#the-page-work).
That repository is private: the links need access to it.
