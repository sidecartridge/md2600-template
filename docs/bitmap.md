# The bitmap: a picture 128 pixels across

Three times finer than [the framebuffer](framebuffer.md), on any console, with nothing driven against the 2600's
chips: a picture of 128 pixels by 96 rows that is steady, or by 192 rows that flickers. It is the screen for a title,
a map or a drawing. The words of a 2600 frame are explained in [The frame](frame.md).

## What it is

The 2600 has no memory for a picture and no time to read one: a line of the TV is 76 cycles. So the picture **is the
program**. Each line is a few instructions that load eight bytes of pixels and store them in the video chip as the beam
goes by. The board writes that code from the app's picture, about 59 bytes a line, 11 KB a frame, and [streams
it](text.md#twelve-lines-streamed) through the 4 KB that the 2600 sees.

There is time for half the columns of a line. Two kinds of line, **A and B**, have a half each:

```text
A  0-7   16-23   32-39 48-55 64-71   89-96  105-112 121-127
B  8-15  24-31   40-47 56-63 72-79   80-87  96-103  112-119
```

| `twoFrames` | Rows | How | On the TV |
| --- | --- | --- | --- |
| false | 96 (95 on NTSC) | Each row on two lines, A then B | Steady: start with this one |
| true | 192 (190 on NTSC) | Each row on one line, A in a frame and B in the next | Every detail, and it flickers |

- **Choose it** for a picture, or a drawing with detail that moves a little.
- **Do not choose it** for a game: its code takes the place of [the input windows](input-windows.md), `$F800`-`$FDFF`,
  so there is no joystick, and only the board's SELECT leaves. A game starts with [the framebuffer](framebuffer.md).
  For words there is [the text](text.md).

## The demo

`rp/src/bitmapdemo.c`: two scenes of six seconds, in turn. A landscape, steady; then a ball that moves over a **ruler**,
at the full height, in two frames.

The ruler is the rule to know: it has a line one pixel wide every 8 columns, and three of them, at **88, 104 and 120**,
never show. No line draws those columns, A or B.

In [the menu](menu.md) it is "The bitmap", demo 11. With no board, from the repository's root:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 11\n60 set vcsromHandoverAsk 1\n' > build/emu/bitmap.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --frames 520 --script build/emu/bitmap.txt --screenshot build/emu/bitmap.png build/emu/app.mdfw
```

That is one frame of the ball, so half of its columns. `--frames 300` is the landscape.

On the board, with the console running: `swd.py word vcsromNextChoice --set 11 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

## A picture of your own

From a PNG of any size, RGB, grey or with a palette, but not of 16 bits a channel nor interlaced:

```sh
python3 tools/dev/picture.py convert sunset.png rp/src/include/sunset.h --preview build/sunset.png
```

It is cropped to 4:3 and scaled, and the header has it for PAL and NTSC, each with its colours, by the header's name.
So the name cannot be a word of C, nor a header that is there and that this tool did not make. `--rows 192` makes the
one over two frames, `--background RRGGBB` the colour behind it, and under what is
transparent, black if you say nothing. `--preview` is what the TV
shows. With a name that ends in `.bin` it makes two files in place of the header, for [the network](network.md#a-picture-for-it) or the card.

What suits it: colours that change **down** the picture, not across, on a plain background, with nothing thin on the
three columns. A photo of many colours comes out in stripes.

## The interface

`rp/src/include/bitmap.h`. In [your entry](menu.md#the-interface), with `bitmap_firmware.h` and `bitmap_ntsc_firmware.h`
included for its ROMs:

```c
{.name = "My picture",
 .rom = {[TV_PAL] = bitmap_rom, [TV_NTSC] = bitmap_ntsc_rom},
 .banks = 1,
 .start = my_start},
```

A converted picture:

```c
bool my_start(RomemulEntry* rom, const uint8_t* image, tv_standard_t standard) {
  if (!bitmap_start(rom, standard)) return false;
  bitmap_show(&sunset[standard]);
  return true;
}
```

Or one the app draws:

```c
static uint8_t __uninitialized_ram(pixels)[BITMAP_ROWS * BITMAP_ROW_BYTES];
static uint8_t __uninitialized_ram(colours)[BITMAP_ROWS * BITMAP_GROUPS];

memset(pixels, 0, sizeof(pixels));
memset(colours, 0x0E, sizeof(colours));  // white, everywhere
bitmap_set(pixels, 10, 20);              // column 10, row 20
const BitmapPicture picture = {.pixels = pixels, .colours = colours};
bitmap_show(&picture);
```

| In a `BitmapPicture` | What it is |
| --- | --- |
| `pixels` | 16 bytes a row, bit 7 the leftmost; 1 is lit |
| `colours` | Four a row, one for each group of columns: A's outside 32-79, A's inside, B's outside, B's inside |
| `background` | One colour for the whole picture |
| `twoFrames` | 192 rows in place of 96, for both arrays |

`bitmap_rows(standard, twoFrames)` says how many rows the TV shows: on NTSC the last ones are lost. `vcsromBitmap`, over
SWD, is `shown`, `frames`, `buildUs` and `buildMaxUs`.

## The rules

With [the frame's](frame.md#the-rules) and [the streaming's](text.md#twelve-lines-streamed):

- **Nothing one pixel wide on columns 88, 104 and 120.** A thing two pixels wide or more shows there with a dark line.
- **A lit pixel is half background**: on its other line, or in its other frame, the background shows. So a black one
  leaves the colours clean, and black drawn on a blue one looks dark blue. Columns 96 and 112, which A and B both draw,
  are all colour: brighter than the ones beside them.
- **Give a row all four of its colours**, the same one four times until you want more. One left at 0 is black.
- **A pixel is twice as wide as a row of the 192 is tall**, and as wide as one of the 96: a circle there is 24 columns
  by 48 rows, and here by 24.
- **`bitmap_show()` once a frame at most; with `twoFrames`, once every two.** Both frames show the same picture, and one
  more call waits for them, up to 50 ms.
- **The picture may change as soon as `bitmap_show()` returns**: it keeps none of it.
- **No bank switching, no capture, no `.sends`**: core 1 streams.

## What it costs

- **The image**, release builds on 2026-12-27, against the same app without it: `.text` 1.6 KB, `.rodata` 12.1 KB (its
  two ROMs, 8.2 KB, and the landscape, 3.8 KB), `.data` 248 bytes.
- **RAM**: 51 KB, uninitialised: two pictures' code, so that core 0 writes one while core 1 streams the other. And the
  app's own picture, 1.9 KB, or 3.8 with 192 rows.
- **Time**: a piece is 24 lines, so core 1 has 1.5 ms to write the next, where the text has 2.0. In a PAL
  console on 2026-12-29: 12 µs at most for a piece, 25 for the first two, and 1.2 ms for `bitmap_show()`.

## How it is checked

In `make check`, for PAL and NTSC:

1. **The code**: `bmpcode_test.py` has the C and the Python generators write the same bytes, `tests/host/test_bitmap.c`
   each piece in its place, and both frames of one picture.
2. **The 2600 program**, `textpagerom.asm` with `STREAMED=1` and `BITMAP=1`: `bitmap_check.py` compares each pixel and
   colour of the first two pieces on Stella, both frames; the other frame must fail.
3. **The whole picture**: `tests/emu/app_test.py`, by the same tool, compares every pixel that the app streams with the
   PNG and with the ball drawn apart, declares 1.3 ms for the first two pieces and for each of the others, and stops the
   main loop at every frame. Two builds must fail: a piece that takes 1.7 ms (`emu/late_bitmap.c`), and the colours of A
   and B swapped (`emu/swapped_groups.c`).
4. **The converter**: `picture.py selftest` reads PNGs of every kind, crops and scales them, against what was written.

## More

vcs-rom-emulator's page has how the columns were measured, what was seen on a PAL console, and games with smaller
regions that leave the joystick free:
[the bitmap](https://github.com/sidecartridge/vcs-rom-emulator/blob/da539e3/docs/screens/bitmap.md). That repository is
private: the link needs access to it.
