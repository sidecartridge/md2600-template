# A frame: the frame mark and the mark page

The 2600 has no frame buffer: its 6507 writes the video chip's registers as the beam draws each
line. So whatever the board puts on the screen must be ready when the 2600 program reads it, and
the board needs to know where in the frame the program is. The program tells it once a frame, with
the frame mark. This page is that beat, the page of the ROM where the two sides signal each other,
and when the board may change what the program reads.

## What it is

The TV's beam draws a frame as scanlines, one under the other. A scanline is 76 cycles of the 6507,
3 pixels a cycle, 160 pixels visible. The program makes a frame out of four stretches of them:

- **VSYNC**: the signal that starts a frame.
- **VBLANK**: the beam is on its way back to the top and nothing shows. The program does its own
  work here: the inputs, the positions, the hand-over's check.
- **The visible lines**: the program runs the screen's **kernel**, code timed to the cycle that
  gives the video chip each line's picture.
- **Overscan**: lines below the picture, blank again.

```text
 VSYNC     VBLANK: the program's own code         the visible lines: the kernel     overscan
 3 lines   45 lines on PAL, 37 on NTSC            228 on PAL, 192 on NTSC           36, 30
         ▲
         the frame mark: the program reads $FE10, $FE20, $FE30
         └─ the board: puts in the frame it drew last, then draws the next one
```

1. **The program reads the mark** on the scanline where VSYNC ends, at the same cycle every frame:

   ```asm
        lda #0
        sta VSYNC
        bit $FE10
        bit $FE20
        bit $FE30
   ```

   The byte read does not matter, the address does. A watcher of the bus engine counts the read; no
   core waits for it. `target/atari2600/src/handrom.asm` is a whole program around it.
2. **The board's main loop asks** `frame_poll()`. When it says yes, the 6507 has just entered VBLANK
   and runs code the board does not touch: what the visible lines read or run can change now.
3. **The time for that change is VBLANK**: 2.89 ms on PAL, 2.36 ms on NTSC. Drawing the next frame,
   aside, has the rest of the frame.

The board can put a frame in four ways: copy data it drew aside, write a page of code in place,
stream code while the 6507 runs through it, or drive the bus as the 6507 writes the video chip.
The screens built on each, what each costs the board a frame and how to choose are in
vcs-rom-emulator's [The 2600's screens](https://github.com/sidecartridge/vcs-rom-emulator/blob/b2e657c/docs/screens/README.md);
the video chip's facts they rely on (the playfield, the players, positions, the 48-pixel trick)
are in its [The TIA for these pages](https://github.com/sidecartridge/vcs-rom-emulator/blob/b2e657c/docs/screens/tia.md).
That repository is private: both links need access to it.

- **Choose it always**: every ROM the app serves reads the mark, also one that shows a still
  picture. It is how the board knows a console runs, and how long its frame is.

### The mark page

`$FE00`-`$FEFF` of every ROM holds no code. `rp/src/include/markpage.h` is the list of its bytes in
use:

| Address | Who | What |
| --- | --- | --- |
| `$FE10`, `$FE20`, `$FE30` | The program reads | The frame mark, in this order, once a frame. The board watches the first; the check on the emulator, all three |
| `$FE40`, `$FE50`, `$FE60` | The program reads | The fail mark: a ROM that checks itself has failed |
| `$FEF0`-`$FEF2` | The board writes, the program reads | [The framebuffer's](framebuffer.md) sound |
| `$FEF3`, `$FEF8`-`$FEFF` | The board writes, the program reads | [The text's](text.md) background and players, in twelve lines and in five; [the bitmap's](bitmap.md) |
| `$FEF5` | The board writes, the program reads | Which of VBLANK's [samples](samples.md) are next |
| `$FEF4` | The board writes, the program reads | The go word ([the hand-over](hand-over.md)) |

## The interface

`rp/src/include/frame.h`:

- `frame_start()`: once, after `romemul_start()`. It takes two of the four state machines of the
  engine's address PIO.
- `frame_poll()`: once on every turn of the main loop. True: a frame has just begun, put in the next
  one now. A mark that may have waited `FRAME_LATE_US` (500 µs) or more, because the loop was away
  that long, is a missed frame, and the answer is false: the screen keeps what it had.
- `frame_consoleRunning()`: a mark in the last 100 ms.

```c
while (true) {
  if (frame_poll()) {
    // put in the frame drawn last, then draw the next
  }
  // everything else, in pieces shorter than FRAME_LATE_US
}
```

Read over SWD with `swd.py word NAME --elf ELF`, with the console running:

| Name | What |
| --- | --- |
| `vcsromFrameMarks` | Frames since the watch began |
| `vcsromFramesMissed` | Frames the loop found too late |
| `vcsromFrameRate` | Frames in the last second |
| `vcsromFrameUs` | A frame's mean length in that second |
| `vcsromFailMarks` | Fail marks |

`rp/src/main.c` is the example. The hand-over test ROM's screen is still, so its loop has no work
at the mark; it shows the count.

## The rules

- **Never block the main loop.** A long print, the microSD card or a wait that meets a mark loses
  that frame. Split the work into pieces under 500 µs, or give it to core 1. `vcsromFramesMissed`
  counts what was lost. A debug build prints a line every second, which takes longer than that, so
  it can lose a frame now and then.
- **Put the frame in first, then draw.** Only the wait before the answer is checked: what the app
  does between the answer and the write is its own.
- **Never put a frame in while the lines are drawn.** Late data shows the last frame again or a torn
  one. Late code is worse: the 6507 runs a half-written page and can jam until the console is
  power-cycled. For the same reason, never halt core 0 while the board writes code.
- **The ROM's image holds a valid first frame.** The 6507 draws before the board's first work at a
  mark.
- **Write for NTSC's VBLANK**, the shorter one: 2.36 ms, less the 500 µs a mark may have waited,
  leave 1.8 ms for the write.
- **Nothing else on the mark page**: no code and no data, and no indexed read that can cross into
  it. The 6507 then reads an address the program does not name, and on `$FE10` that is a second
  frame. A new shared byte gets its name in `markpage.h` first: `MARKPAGE_X` for the ROM's `MARK_X`.
- **The counts are a lower bound after a long stop.** The watcher holds four marks; the rest are not
  counted.
- **`vcsromFrameUs` is a diagnostic.** It is taken where the loop finds the mark, not where the
  6507 read it. It does not decide the console's standard ([PAL and NTSC](pal-and-ntsc.md)).

## What it costs

- **The image**, clean release builds on 2026-12-23, against the same app before `frame.c`: `.text`
  10,560 to 10,752 bytes, `.data` 4,788 to 4,796, `.bss` 6,368 to 6,400, `.rodata` the same 8,808.
- **Before serving**: nothing; it starts after the ROM is served.
- **On the 6507**: three `bit` instructions a frame, 12 cycles.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **The host**: `tests/host/test_frame.c` runs `frame.c` on simulated marks and time: each standard's
   frames, the loop away for part of a frame, for one, for several and for more than the watcher
   holds, the limit to the microsecond, an interrupt inside the call, a console switched
   off and on, the timer's wrap.
2. **The ROM alone, on Stella**: `markpage_check.py check`: the ROM's names against `markpage.h`; no code or data on
   the page; over 90 frames, every read of it, the ones an index makes included; the mark where
   VSYNC ends, at the same cycle. `selftest` puts eight faults into the ROM, and each must be caught for its own reason.
3. **The app on emuMD2600** counts as many frames as the ROM did in its own RAM, misses none and
   measures the standard's length (20,056 µs on PAL, 16,688 on NTSC). A build whose loop stops for
   25 ms at each mark (`emu/blocking_loop.c`) must fail, on its missed frames.

What the computer cannot show, that the work ends in time, is checked on the board before a release
([how a change is checked](verification.md)).
