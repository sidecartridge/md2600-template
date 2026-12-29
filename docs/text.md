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
- **Five lines are enough**, and core 1 or the banks are wanted for something else: [the text on one
  page](#five-lines-on-one-page).
- **To learn how a program longer than its window runs**, with no banks: [the streamed
  text](#twelve-lines-streamed).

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
- **Core 0**: the writing of a screen, twelve pages: 1.3 ms at most in a PAL console. The demo shows the time on the TV.
- **Core 1**: a copy of up to 8.3 KB a frame, 68 µs at most.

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

**On the board**, in a PAL console on 2026-12-25: a new text every second with the two cores running, no page refused, no
copy late and no frame missed.

## Five lines on one page

The same letters and widths with no bank switching: a plain 4 KB program, and core 0 alone. The board writes
the one page of code in place, under the program, and does it again in every frame.

| | Twelve lines, `text.h` | Five lines, `textpage.h` |
| --- | --- | --- |
| The ROM | 32 KB, eight banks | 4 KB |
| Core 1 | Taken | Free |
| The app writes | When the text changes | In every frame, first thing |
| While the main loop is stopped | The text stays, whole | It stays; in 32 columns, half of each letter |
| The joysticks and the console's switches | Sent, as [the inputs](input-windows.md) | Not sent: the page takes their place, `$F800`-`$FDFF` |
| Colours | One for every two lines | One |
| The way out | SELECT, the board's or the console's | The board's SELECT only |

**The demo** is `target/atari2600/src/textpagerom.asm` and `rp/src/textpagedemo.c`, "Text on one page" in the menu,
demo 9: a count of frames and one of seconds, in 32 columns, then in 12. [The commands above](#the-demo) run it with a
9 in place of the 5.

**The interface**, `rp/src/include/textpage.h`, is one function. [The entry](menu.md#the-interface), with
`textpage_firmware.h` and `textpage_ntsc_firmware.h` included, and its `frame`:

```c
{.name = "My text",
 .rom = {[TV_PAL] = textpage_rom, [TV_NTSC] = textpage_ntsc_rom},
 .banks = 1,
 .frame = my_frame},

void my_frame(RomemulEntry* rom, tv_standard_t standard) {
  const TextPage page = {.lines = {"Hello"}, .colour = 0x0E, .columns = 32};
  textpage_write(rom, &page);
}
```

It takes the lines as `text_show()` does, and returns false, with nothing written, when `columns` is neither 32
nor 12. `vcsromTextPage`, over SWD, is `written`, `refused`, `writeUs` and `writeMaxUs`.

**The rules**, with [the frame's](frame.md#the-rules):

- **Only when `frame_poll()` has just said yes**, as an entry's `frame` is called, before anything longer. The 6507
  runs this page: one half written jams it, and only a power cycle brings it back.
- **Once in every frame**, also when the text is the same: each call writes the other half of the letters, so with two
  calls a frame, one half never shows.
- **1.5 ms at most on NTSC**, from the yes to the last byte, with what the app does before the call. The program
  reads the background and the players' places 2.0 ms after its mark, which may have waited 0.5; later than that, a
  frame shows letters out of place. It runs the page from 5.9 ms on, 7.6 on PAL: later than that, it can jam.
- **`.sends` stays false.** The board would take the page's own code for the 2600's reads.

**What it costs**: `.text` 424 bytes, `.rodata` 8,432 (its two ROMs) and `.bss` 20, in the release build on
2026-12-27, against the same app without it. A page took
278 µs at most in a PAL console on 2026-12-29.

**How it is checked**, in `make check`, for PAL and NTSC: `tests/host/test_textpage.c` has odd input, and what no page may
touch; `txt_check.py` compares the ROM alone with vcs-rom-emulator's pictures; `paged()` in `tests/emu/app_test.py`
compares the app's text in both widths and both halves with one made without the app, and declares that each page takes
those 1.5 ms to write. A build that writes it too late must fail (`emu/late_page.c`).

## Twelve lines, streamed

The twelve lines again, in a plain 4 KB program. Their code is 8 KB, twice what the 2600 sees. So it is cut in six
pieces of two lines, and the 6507 runs them from two **regions**, A at `$F000` and B at `$F700`, in turn. While it
runs one piece, the board writes the next where the last one was:

```text
the frame mark             the board writes piece 0 in A, and piece 1 in B
the 6507 goes into A       it runs 0; B is ready
             into B        it runs 1; the board writes 2 in A
             into A        it runs 2; the board writes 3 in B
             into B        it runs 3; the board writes 4 in A
             into A        it runs 4; the board writes 5 in B
             into B        it runs 5, and goes back to the program
```

Three watchers of the bus engine tell the board when: one at the start of each region, one at the mark.

- **Do not choose it for text alone**: the banked twelve lines look the same and send [the
  inputs](input-windows.md); here the regions take their place, `$F800`-`$FDFF`, and only the board's SELECT leaves.
- **Choose the technique**, `rp/src/include/stream.h`, for a frame of your own code that does not fit 4 KB, as [the
  bitmap](bitmap.md) does.

**The demo** is `rp/src/textstreamdemo.c`, "Streamed text" in the menu, demo 10: a text that goes up a line twice a
second. White lines run in region A, yellow ones in B. The 2600's program is `textpagerom.asm`, built with
`STREAMED=1`. [The commands above](#the-demo) run it with a 10 in place of the 5.

**For text**, [the interface](#the-interface) is `text.h`'s. Only the entry and the start change, with
`textstream_firmware.h` and `textstream_ntsc_firmware.h` included:

```c
{.name = "My text",
 .rom = {[TV_PAL] = textstream_rom, [TV_NTSC] = textstream_ntsc_rom},
 .banks = 1,
 .start = my_start},

bool my_start(RomemulEntry* rom, const uint8_t* image, tv_standard_t standard) {
  if (!text_startStreamed(rom)) return false;
  // fill a TextScreen
  return text_show(&screen);
}
```

**For code of your own**, `stream_start(regionB, pieces, write)`: core 1 calls `write(piece)` for each piece, in
time; `regionB` is a multiple of 4. `streamPage()` in `rp/src/text.c` is the example. `vcsromStream`, over SWD, is `frames`, `pieces`, `entries`,
`incomplete`, `writeUs`, `writeMaxUs` and `beginMaxUs`.

**The rules**, with [the frame's](frame.md#the-rules):

- **A streamed program only moves forward.** Where the last piece was there is new code: the jump at the end of piece
  2 goes to `$F700`, where piece 1 was, and what runs is piece 3. A loop stays inside its piece, and what every piece
  needs goes in the program's own code, at `$FF00`.
- **The ROM's image has its own pieces 0 and 1**, for the frames before the first `write`: there, piece 1 ends the
  picture and goes back to the program, not to A.
- **A piece is written before the one that runs ends.** For the text, two lines: 2.0 ms. The first two are written in
  VBLANK, as [the text on one page](#five-lines-on-one-page): 2.0 ms on NTSC.
- **On core 1**, never in the main loop. When the board stops writing in the middle of a frame, the 6507 goes round the
  two regions and that frame never ends. The main loop does stop: to [hand the console over](hand-over.md) it waits for a read that the
  program does only between pictures.
- **`write` is in SRAM** with all that it calls and reads: their names go in the `Makefile`'s `SRAM_ONLY` and `SRAM_DATA`.
- **No bank switching and no capture** beside it: they want core 1 too. `.sends` stays false.
- **`text_show()` once a frame at most**: a second call waits for the frame to end.

**What it costs**: `.text` 0.4 KB, `.rodata` 8.6 KB (its two ROMs), `.data` 472 bytes and `.bss` 64, in the release build
on 2026-12-27, against the same app without it. No more RAM for the pages: they are the banked text's. In a PAL
console on 2026-12-29: 12 µs at most to write a piece, 23 for the first two, and no frame without all of its pieces.

**How it is checked**, in `make check`, for PAL and NTSC: `tests/host/test_stream.c` has the order of the pieces, also with a
frame cut short, and `test_text.c` where each one goes and jumps; `txt_check.py` compares the first two with
vcs-rom-emulator's pictures; `streamed()` in `tests/emu/app_test.py` compares the app's text with the banked program's,
declares 1.5 ms for the first two pieces and for each of the others, and stops the main loop at every frame. Two builds must fail: one that
writes a piece too late (`emu/late_piece.c`), and one that never writes piece 3 (`emu/skipped_piece.c`), where piece 1 is still
there and its two lines show again.

## More

vcs-rom-emulator's page, with how each kernel draws:
[Text](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/screens/text.md). That repository
is private: the link needs access to it. The 32 columns' code and the font are
[PlusCart's](https://github.com/Al-Nafuur/United-Carts-of-Atari), GPL-3.
