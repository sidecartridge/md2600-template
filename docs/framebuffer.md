# The framebuffer: a picture drawn in C

The 2600 has no memory for a picture. The board does: here an app sets cells in an array, 40 across and 113
down (95 on NTSC), gives each row a colour, and the console shows it, a new picture every frame with no
flicker. It is the simplest screen to draw on, and the one to start a game with. The words of a 2600 frame
are explained in [The frame](frame.md).

## What it is

The 2600's video chip draws the **playfield**: 40 cells of one colour across the screen, from six registers
that the program rewrites on every line. Its kernel reads what to write from seven arrays in the ROM, a
byte a row: the row's colour, three registers for the left half and three for the right.

1. **The app draws** in `fbPicture`, and calls `fb_show()`. That turns the cells into the seven arrays, aside,
   in the video chip's order of bits.
2. **At the next frame mark** the app calls `fb_copy()`, which puts them in the ROM that is being served. The
   6507 is in VBLANK, and reads none of them.
3. **The kernel shows them**, each row on two lines of the TV.

- **Choose it** for a game or an effect that moves every frame: any cell can change, at no cost for the 6507.
- **Do not choose it** for words or small detail: a cell is about four times as wide as it is high, and a row
  has one colour on black. For words there is [the text](text.md).

## The demo

`target/atari2600/src/fbrom.asm` and `rp/src/fbdemo.c`: a ball and a bar cross the screen, a step every
frame, over colours that move up. At the bottom, a **meter**: the grey line's width is the time from the mark
until the kernel starts, and the green bar is how much of it the board used to copy a picture and draw the
next.

**Hold fire** to see the mistake everybody makes first: the picture is put in at half the frame. The bar
breaks where the beam was, the top from one picture and the bottom from the next, and the meter is full,
in red. That is **tearing**.

In [the menu](menu.md) it is "The framebuffer", demo 6. With no board, from the repository's root, with fire
held:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 6\n60 set vcsromHandoverAsk 1\n120 p0 fire\n' > build/emu/fb.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --script build/emu/fb.txt --screenshot build/emu/fb.png build/emu/app.mdfw
```

On the emulator the board's work takes no time: the meter is empty until fire is held.

On the board, with the console running: `swd.py word vcsromNextChoice --set 6 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

**To start your own** from it: [Making your game](your-game.md), whose first screen is this one. `fbrom.asm` shows any
picture, and sends [the inputs](input-windows.md) too.

## The interface

`rp/src/include/fb.h`. In [your entry](menu.md#the-interface)'s `start`, with `fb_rom` and `fb_ntsc_rom` as
its ROMs and `.sends` true:

```c
fb_start(rom, standard);              // then draw the first picture, and fb_show()
```

And in its `frame`, called when a frame begins:

```c
fb_copy();                            // first
memset(fbPicture.cells, 0, sizeof(fbPicture.cells));
fbPicture.cells[row][column] = 1;     // any value but 0 is lit
fbPicture.colours[row] = 0x4A;        // the 2600's colour, of this standard
fbPicture.sound = (FbSound){.audc = 4, .audf = 6, .audv = 12};
fb_show();
```

- `fb_rows()`: 113 on PAL, 95 on NTSC. `FB_COLUMNS` is 40.
- `fbPicture` keeps what was drawn: clear it, or change only what moved.
- `fbPicture.sound`: what the 2600's first sound channel plays with this picture, and after it until another one
  changes it. `audc` is the kind (4 a clear note, 8 noise, 12 a lower note), `audf` how low, 0 to 31, and `audv` the
  volume, 0 to 15: 0 is silence. For sounds that change and end there are [the sound effects](sound.md), and
  for recorded ones [the samples](samples.md).
- `fb_show()`: the picture is finished. Call it again before the copy and the last one counts. Without it
  the TV keeps the picture it has.

`vcsromFb`, read over SWD, counts the pictures `shown` and `copied`, and has the longest of each call,
`showMaxUs` and `copyMaxUs`.

## The rules

- **`fb_copy()` only when `frame_poll()` has just said yes**, before anything else. Everything else in
  `fb.h` can be called at any moment.
- **Draw and show in less than a frame**, 20 ms on PAL and 16.7 on NTSC, with the rest of the app's work: a
  frame that finds no new picture shows the last one again, and one whose mark the main loop meets
  too late is [missed](frame.md).
- **Draw for both standards**: take the rows from `fb_rows()` and the colours from a table for each.
- **The arrays' places are the ROM's**: `fb_layout.h` is made from `fbrom.asm`'s names. Never write an address by
  hand.
- **A change in the kernel is a change of its timing.** Each store has a window, in `fbrom.asm`'s first lines.
  Keep to it, also when the checks pass: `fb_check.py` shows a store that is late, but the emulator let one
  pass that came a cycle early.
- **A TV may hide the first rows and the last**, on NTSC above all, and a column or two at each side: nothing
  the player needs goes there.

## What it costs

- **The image**, release builds on 2026-12-24, against the same app before it: `.text` 24,732 to 25,844
  bytes, `.rodata` 159,100 to 167,396 (two 4 KB ROMs), `.bss` 10,728 to 10,776, `.data` the same. 5,424 bytes
  more of SRAM, not cleared at the start.
- **On the board**, in a PAL console on 2026-12-25: 14 µs at most to copy a picture, and VBLANK has 2.9 ms after the
  mark; 219 µs at most for `fb_show()`. What your drawing takes is beside that.
- **On the 6507**: all of the visible lines. The inputs go in VBLANK, and the sound in the first black line.
- Nothing of core 1, the PIO or the DMA beside [the capture](capture.md#what-it-costs)'s.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **On the host**: `tests/host/test_fb.c`: what `fb_show()` and `fb_copy()` write, where and when.
   `tests/host/test_fbdemo.c`: the demo's pictures and its meter. `fbconv_test.py`: the order of the bits in C and in Python agree.
2. **The ROM alone, on Stella**: `fb_check.py` compares each cell of a test picture. The same picture moved by one
   cell must fail, and so must a build with a store after its window (`BREAK_TIMING=1`).
3. **The app on emuMD2600** (`framed()` in `tests/emu/app_test.py`): a picture shown and copied every frame, and the
   last one exact, its colours too, against one made without `fbrom.asm`. The sound is checked with [the effects](sound.md#how-it-is-checked). With fire held, the two pictures it is torn from. The build that always copies late
   (`emu/late_copy.c`) must fail.

**On the board**, a minute in a PAL console: a picture shown and copied every frame, none missed, and steady on the TV.

The kernel is vcs-rom-emulator's, and `fb.c` is written after its own. Its page,
[The playfield framebuffer](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/screens/framebuffer.md),
has the windows of each store and the bits' order. That repository is private: the link needs access to it.
