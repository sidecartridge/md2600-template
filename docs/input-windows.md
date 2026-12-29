# The input windows: the joysticks and the console's switches

The player's joystick is wired to the console, not to the cartridge, so the board cannot see it. The
2600 program reads it and tells the board, once a frame, with [the capture](capture.md)'s one read a
byte. The board then has the frame's inputs in C, as a game needs them. The words of a 2600 frame are
explained in [The frame](frame.md).

## What it is

Four pages of the cartridge, one for each value: a read of a page's address plus `v` tells the board
`v`. A page is that value's *window*.

| Read | Tells the board | Its bits, 0 when pressed |
| --- | --- | --- |
| `$FB00 + v` | SWCHA, both joysticks | Player 0 in bits 7-4: right, left, down, up; player 1 in bits 3-0, the same |
| `$FA00 + v` | The fire buttons | Bit 7 player 0's, bit 6 player 1's |
| `$F900 + v` | SWCHB, the console's switches | Bit 0 RESET, 1 SELECT, 3 black and white, 6 and 7 the left and right difficulty at B |
| `$F800 + v` | The program's frame counter, **last** | It closes the frame's set |

1. **The program reads and sends**, in VBLANK, 47 cycles:

   ```asm
        include "windows.inc"

        ldx SWCHA               ; the joysticks
        cmp WINDOW_SWCHA,x
        lda INPT5               ; the fire buttons: player 1's to bit 6
        and #$80
        lsr
        sta TMP
        lda INPT4               ; player 0's in bit 7
        and #$80
        ora TMP
        tax
        cmp WINDOW_FIRE,x
        ldx SWCHB               ; the console's switches
        cmp WINDOW_SWCHB,x
        ldx FRAMES              ; last
        cmp WINDOW_FRAME,x
   ```

   At its start it stores 0 in `SWACNT`: the program served before may have left the joysticks' port
   as an output.
2. **The board gathers a set.** The capture takes each read, and `channel_poll()` sorts them. When the
   frame counter arrives, and only if the three values came since the last one, the set is published.
   The app never sees two frames mixed.
3. **The app reads the last set** with `input_get()`.

- **Choose it** for anything the player controls. Joysticks and the console's switches only: no
  paddles, keypads or driving controllers.

## The demo

`target/atari2600/src/inputrom.asm` and `rp/src/inputdemo.c`: 15 bands, one an input, each lit while
its input is held. The 2600 program keeps nothing of what it reads: it sends it, and draws the colours
the board wrote at `$F700`. A band that lights has gone from the player to the board and back to the
TV, one frame later.

From the top: player 0's right, left, down, up and fire, in red; player 1's, in blue; RESET, SELECT,
black and white, left and right difficulty at B, in green. SELECT leaves the demo when it is released. A switch left at B or at black and white
keeps its band lit.

In [the menu](menu.md) it is "The input windows", demo 3. With no board, from the repository's root, a picture with player 0
holding up and fire:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 3\n60 set vcsromHandoverAsk 1\n120 p0 up fire\n' > build/emu/input.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --script build/emu/input.txt --screenshot build/emu/input.png build/emu/app.mdfw
```

On the board, with the console running: `swd.py word vcsromNextChoice --set 3 --elf ELF`,
then `swd.py word vcsromHandoverAsk --set 1 --elf ELF`. Without `--elf` the tool looks for the build in
the flash, which halts the cores.

## The input test

`rp/src/inputtest.c`, on [the text](text.md)'s 2600 program: **what your program receives**, on the TV. Look at it before you
look for a fault in your game: when an input is not here, the game cannot see it.

- Each input by its name while it is held, both players' and the console's, and the switches' places.
- The set's three bytes, as `input_get()` gives them.
- The frames received, and the ones **missed**: a frame whose set never came whole. It should stay at 0,
  while the frames go up: with both at 0, no set has come whole yet.
- Fire's presses, counted twice: in every frame, and by looking only ten times a second. Tap fire quickly and the
  second falls behind: **a press that begins and ends between two looks is lost**. Look in every frame, and count a
  press when the button was up in the set before and is down in this one.

It runs on the text's 2600 program, not on yours: it shows the joysticks, the switches and the board at work. For what a 2600
program **of yours** sends, read `vcsromInput` (below) while it runs: `sets` goes up with every frame, `missedFrames` and `partial` do not.

In [the menu](menu.md) it is "Input test", demo 14. The console's SELECT shows while it is held, and leaves when it is
let go.

## The interface

`rp/src/include/input.h`; `channel_start()` and `channel_poll()` are
[the capture's](capture.md#the-interface):

- `input_get(&set)`: the last whole set, `swcha`, `fire`, `swchb` and `frame`; false before the first.
- `input_staleFrames()`: the console's frames since that set, 1 when `frame_poll()` has just said yes.
  More while the program does not send: treat the player as holding nothing, as the demo does.
- For a press, rather than a button held, keep the set before: the bit was 1 there and is 0 now.

```c
if (frame_poll()) {
  InputSet set;
  if (input_get(&set) && (set.swcha & 0x10U) == 0U) playerUp();
}
```

`vcsromInput` counts: `sets` whole, `partial` cut short, `missedFrames`, the `reads` of each window, and
every bit seen 0 and seen 1 since the start (`seenLow`, `seenHigh`). Over SWD, with no halt,
`swd.py word vcsromInput --elf ELF` is the last set's four bytes. For a count, take the address
`arm-none-eabi-nm ELF | grep vcsromInput` gives and add its offset, 4 for `sets`, 24 for `partial`, 28
for `missedFrames`: `swd.py word 0xADDRESS`, never without the `0x`, which halts a core.

## The rules

- **One read for each value, and never an index that crosses a page.** With `cmp $FAFF,x` the 6507
  reads an address with the wrong page first, and that is the fire buttons' window: the board takes
  the joysticks' value there, and the right read, one cycle later, not at all. No set is ever whole and
  `partial` counts every frame. Send with `cmp WINDOW_SWCHA,x`: from a page's first byte the index
  never leaves it.
- **The frame counter last**, and every frame all four: a set with a value missing is not published.
- **`$F800`-`$FBFF` free**, no code and no data, **in every program served with the capture running**,
  also one that sends commands and no inputs: the board takes any read there as an input. With several
  banks, free in all of them. `channel_check.py` looks for it in a program that sends commands.
- **Never a store to a window**: the ROM is driving the bus at the same time.
- **Before the hand-over's check**, as every send of the frame.
- **The two sides' pages agree**: `windows.inc` and `windows.h`. `windows_check.py` compares them.

## What it costs

- **The image**, release builds on 2026-12-23, against the same app before it: `.rodata` 17,060 to
  25,324 bytes, the demo's two 4 KB ROMs; `.data` 5,324 to 6,676; `.bss` 8,816 to 9,944; `.text` 13,804
  to 13,380. The compiler now puts the bench's cases for the channel in SRAM with the new ones for the
  windows: that is most of `.data`, and why `.text` is smaller. The ring of captures grows from 1 to
  2 KB, as each one now carries its page.
- **Before serving**: 1,352 more bytes of `.data` copied and 1,128 more of `.bss` cleared, whatever ROM
  is served ([the time](serving.md#what-it-costs)).
- **The input test**, release builds on 2026-12-28, against the same app before it: `.text` 32,188 to 32,956 bytes,
  `.rodata` 419,676 to 420,076, `.bss` 12,056 to 12,084; no new 2600 program.
- **The board**: nothing beside [the capture's](capture.md#what-it-costs) core 1.
- **On the 6507**: 47 cycles of VBLANK, one byte of RAM, and 1 KB of the ROM.
- **The delay**: the frame's inputs reach the TV in the next frame.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **The host**: `tests/host/test_inputs.c`: which reads make a set and which do not.
   `tests/host/test_inputdemo.c`: the demo's bands, each input alone; nothing lit when the program stops sending.
   `tests/host/test_inputtest.c`: the input test's lines, each input alone, a press lost between two looks, frames missed.
2. **The ROM alone, on Stella**: `input_check.py` holds the joysticks and the switches in three ways
   and needs each window read once a frame, in order, with their values, and nothing else on the
   pages. The build that crosses a page (`BREAK_CROSS=1`) must fail.
3. **The app on emuMD2600** (`inputs()` in `tests/emu/app_test.py`): each input held in turn; as many
   sets as frames, none cut short, every bit seen both ways, and the bands of what is held at the end.
   The build that crosses a page (`emu/crossing_index.c`) must fail, with no whole set.
4. **The input test on emuMD2600** (`input_tested()`, there too): its text, pixel by pixel, with inputs held and quick
   presses of fire. The build that takes a held button for a press in every frame (`emu/held_is_pressed.c`) must fail.

No check sees a program that forgets `SWACNT`: on the emulator the port starts as an input.

The emulator gives the board one byte for each stay on the pages, as the capture does. The real address
lines are checked on the board before a release ([how a change is checked](verification.md)). More on
the windows, with the figures of a PAL console, is in vcs-rom-emulator's
[The input windows](https://github.com/sidecartridge/vcs-rom-emulator/blob/3ad0d6d/docs/input-windows.md),
a private repository: the link needs access to it.
