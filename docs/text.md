# Text: twelve lines on the TV

The 2600 has no text: only two 8-pixel players, moved and changed while the beam draws. Here the board
writes, for each screen of text, the 6507 code that draws it, and the program runs that code. An app gives
twelve lines and calls one function. This page is that function, what it costs, and the rules behind it.

## What it is

1. **Core 0 writes the pages.** `text_show()` turns the lines into 6507 code: six pages of two lines, one
   for each of six [banks](bank-switching.md), into a set that is not on the TV. Then it publishes the set.
2. **Core 1 puts them in.** Once a frame, in the [page work](bank-switching.md#what-it-is), it copies the
   published set into the banks, while the program waits in bank 0.
3. **The program runs them**, one bank after the other. It draws nothing by itself.

So the slow part is never under the 6507, and the text stays on the TV when core 0 is busy: reading a
card, waiting for the radio. What does stop then is all that the main loop does: the board's SELECT, the
inputs, the way back to Booster.

| | 32 columns | 12 columns |
| --- | --- | --- |
| Each frame draws | Half of every letter: it flickers, 25 times a second on PAL and 30 on NTSC | All of it: steady |
| Good for | Lists, menus, instructions | A title, a score, a message to read for long |

The text has a colour for every two lines, on one background. At each side stay 12 pixels of black
**border**: the 32 columns' code leaves marks at the left of the picture, and the border hides them.

- **Choose it** for a menu, a status or a form, and for any screen shown while the app waits.
- **Do not choose it** for a game: nothing moves but the text, and it takes core 1 and the eight banks.

## The demo

`target/atari2600/src/textrom.asm` and `rp/src/textdemo.c`: four seconds of 32 columns, four of 12. It
shows the seconds, how long the board took to write the screen before, and what player 0 holds.

In [the menu](menu.md) it is "Text", demo 5. With no board, from the repository's root:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 5\n60 set vcsromHandoverAsk 1\n' > build/emu/text.txt
for n in 250 251; do
  emu/emumd2600/tools/mdfw run --headless --tv pal --frames $n --script build/emu/text.txt \
    --screenshot build/emu/text-$n.png build/emu/app.mdfw
done
```

Two pictures, because a frame of 32 columns has half of every letter: the second has the other half.

On the board, with the console running: `swd.py word vcsromNextChoice --set 5 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

**To start your own** from it, write your `textdemo.c` and leave the rest: `textrom.asm` is the same for
any text.

## The interface

`rp/src/include/text.h`:

```c
TextScreen screen = {.columns = 32,
                     .colours = {0x0E, 0x0E, 0x0E, 0x0E, 0x0E, 0x0E},
                     .background = 0x00};
screen.lines[0] = "Hello";
text_show(&screen);
```

- `text_start(romSram, image)`: once, with bank 0 already served, before the 6507's first hotspot.
  `main.c` has the order. False when the switching did not start: [error
  3](booster.md#the-start-on-the-emul-led).
- `text_show(&screen)`: the text from the next frame on. Call it when something changes. Your strings are
  free when it returns. False, and the TV keeps what it had, when `columns` is neither 32 nor 12.
  - The text itself does not need [`frame_poll()`](frame.md): the call may come at any moment.
  - It takes longer than the 500 µs a turn of the main loop should: some 1.3 ms, by
    [the figure below](#what-it-costs). If your app also uses `frame_poll()`, call it when that has just
    said yes, or a frame's start may go by.
- `lines`: ASCII, cut at the width. A character outside 32 to 126 is a space.
- `colours`: one for every two lines, from the console's own palette ([the colours](pal-and-ntsc.md#the-colours)).
- [The inputs](input-windows.md) come with it: `channel_start(romSram, 8, false)` after `text_start()`,
  `channel_poll()` in the main loop, and `input_get()`.

`vcsromText`, over SWD, is `shown`, `refused`, `buildUs`, `buildMaxUs` and `copies`, four bytes each. As
`vcsromInput`'s, a count is read by its address ([the input windows](input-windows.md#the-interface)).

## The rules

- **Never write in the banks.** The 6507 runs what is there. A page half written jams it, and only a power
  cycle brings it back. Write through `text_show()`.
- **The players' setup goes with the pages.** Each width, and each of the two frames of 32 columns, needs
  the players in other places. Eight bytes at `$FEF8` say where, copied with the pages.
- **The sends come after the page work**: the program leaves it 2.1 ms on NTSC, the shorter, from its switch
  to bank 0 to its first read of a window.
- **The generator exists twice**, `rp/src/txtgen.c` and `target/atari2600/txttool.py`, and both must write
  the same bytes. Both are vcs-rom-emulator's: a change is made there first.
- **On NTSC the text fills the picture**, all 192 lines. A TV may hide the first line or the last: put
  nothing there that the player needs.
- **[The bank switching's rules](bank-switching.md#the-rules)** hold: core 1 is taken, and `copyPages` and
  its `sets` are in SRAM.

## What it costs

- **The image**, release builds on 2026-12-24, against the same app before it: `.text` 17,340 to 23,844
  bytes, `.rodata` 91,156 to 158,748 (the two 32 KB ROMs, and the font), `.data` 8,388 to 8,596, `.bss`
  10,680 to 10,708. Most of the `.text` is `snprintf`, which the demo is the first to use.
- **SRAM not cleared at the start**: 48 KB more, two sets of pages.
- **Core 0**: the writing of a screen, twelve pages. vcs-rom-emulator measured at most 636 µs for one frame's
  pages, in three larger ones; here both frames' are written at once. The demo shows the time on the TV.
- **Core 1**: a copy of up to 8.3 KB a frame.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **On the host**: `txtgen_test.py` compares every page of the two generators. `tests/host/test_text.c` tries
   odd input, and stops core 1 at the moment when core 0 could write the set being copied.
2. **The ROM alone, on Stella**: with vcs-rom-emulator's sample text in its pages, `txt_check.py` compares
   the 32 columns with that repository's pictures, pixel for pixel, and reads the 12 back into letters. Its
   PAL pictures were compared with the console there. Also the checks of
   [the inputs](input-windows.md#how-it-is-checked) and of [the banks](bank-switching.md#how-it-is-checked).
3. **The app on emuMD2600** (`texted()` in `tests/emu/app_test.py`): both widths and both frames of 32
   columns, against a picture made without the app; the background and the border; the same with a main loop
   that stops for 25 ms at every frame. A build whose players do not follow the width must fail (`emu/stale_setup.c`).

**Left to the board**, and not run on it yet with this app: how long the writing and the copy take, and the
two cores really running at once.

vcs-rom-emulator's page, with how each kernel draws:
[Text](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/screens/text.md). That repository
is private: the link needs access to it. The 32 columns' code and the font are
[PlusCart's](https://github.com/Al-Nafuur/United-Carts-of-Atari), GPL-3.
