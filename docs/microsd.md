# The microSD card: files

The board's card, with FatFs: your app reads and writes files that a computer reads too.

- **Use it** for what is too big for the flash, for what the player brings, and for what they take to their computer.
- **Do not** for a score or a setting: those are [settings](settings.md), which need no card.

**Every call of the card blocks**: some milliseconds for a small file, and far longer for a card that is missing or half in. The question is
always what goes on meanwhile on the TV.

## The demo

`rp/src/carddemo.c`, on [the text](text.md) that core 1 keeps on the TV by itself: the card's folders. Up and down choose, fire opens a
folder or a file as text, left goes back, and right writes a line at the end of the file MD2600.TXT. Pull the card and put it back: the demo
follows within some two seconds.

In [the menu](menu.md) it is "The microSD card", demo 19.

## The interface

`rp/src/include/sdcard.h`, and then [FatFs's own](http://elm-chan.org/fsw/ff/):

```c
static FATFS card;                          // about 600 bytes: never in a function

// Once, in .poll and not in .start: the picture is on the TV by then.
sdcard_recoverAtBoot(sdcard_initFilesystem(&card, "/"));

sdcard_pollRemount();                       // on every turn: a card pulled, or put in
if (!sdcard_isMounted()) return;            // say so on the TV

static FIL file;
UINT got = 0;
if (f_open(&file, "/LEVEL.DAT", FA_READ) == FR_OK) {
  f_read(&file, bytes, sizeof(bytes), &got);
  f_close(&file);                           // after a write, only this says that it is on the card
}
```

- `sdcard_initFilesystem(&card, "/mygame")` makes the folder when it is not there. Keep your files in one of yours.
- After a call that fails, `sdcard_checkPresence()` tells a card that is gone from a file that is not there.
- `sdcard_getMountedInfo(&total, &free)`: the card's megabytes. On a big card it may take seconds the first time.

## The rules

- **Core 0 only, and never in `.frame`.** Call it from `.poll`, with a screen that needs nothing from the main loop:
  [the banked text](text.md), or [the streamed text or bitmap](text.md) already shown. With [the framebuffer](framebuffer.md) the TV
  keeps the last picture, and frames are lost: load between two screens, never in a game.
- **Never on core 1, in the page work or in an interrupt**: those have a deadline.
- **Not before the app serves.** The 6507 does not wait for a card.
- **`FATFS`, `FIL`, `DIR` and `FILINFO` are `static`**, and so are your buffers: the driver and FatFs need about 2 KB of core 0's 4 KB of
  stack for themselves.
- **The board may lose its power in a write.** Close the file as soon as it is written. For something precious write another file, close
  it, and then `f_rename()` it.
- **Ask `sdcard_pollRemount()` and nothing else whether there is a card.** FatFs answers from its memory when the card is out.
- **Do not count on an order**: a folder's names come as they were written. Skip `AM_HID` and `AM_SYS`, which computers leave.
- **Never format a card**, and touch only your files: the player's others are on it, Booster's apps in its "apps" folder too.

## In your game's host test

`tests/host/ramcard.h` is a card in memory with the real FatFs on it, and `sdcard.h`'s calls: the comment at its top has the two lines
that your test needs. `ramcard_format()` and `ramcard_write()` make the card that your game finds, and `ramcardPulled = true` takes it out.

## On the emulator

`emu/emumd2600/tools/mdfw run --sd DIR ...`: the folder is the card, and what the app writes is there afterwards. `emu/sdcard.c` stands
in for `rp/src/sdcard.c`, and FatFs is the emulator's own, which forgives a file that was never closed, and the
board's does not open it again: the host test shows that. A script pulls the card with
`140 set emuCardPulled 1`, and puts it back with 0.

## What it costs

- **The image**, release builds on 2026-12-29, with the demo, against the same app before it: `.text` 41,628 to 81,808 bytes,
  `.rodata` 421,792 to 457,940, `.data` 11,048 to 13,512, `.bss` 13,392 to 17,800. An app that never calls the card has under 0.7 KB of it.
- **The chip**: spi1 and its four pins, two DMA channels, from the first call on.
- **Core 0's stack**: about 2 KB at the deepest, by the compiler's own figures (`stackdepth.py`) and the calls that it does not follow. Both
  cores' stacks are 4 KB for it, their whole scratch RAM.
- **Time**, measured with the same driver in
  [vcs-rom-emulator](https://github.com/sidecartridge/vcs-rom-emulator/blob/ac5a887/docs/peripherals.md#the-microsd): some 1.2 MB a second at the
  12 MHz it uses, and up to 167 ms for each try with no card in. In this app it is measured before the release.

## How it is checked

All in `make check`:

1. **On the host**: `tests/host/test_cardtext.c`, a file's lines and pages and the names, as the TV has them; `test_carddemo.c`, the whole
   demo on the real FatFs and a card in memory: notes, pages, long paths, hidden files, the card pulled.
2. **On emuMD2600**, for PAL and NTSC (`carded()` in `tests/emu/app_test.py`): no card, two notes with a power-on between them, a
   folder of two pages, a file's second page, the way back, the card pulled, and put back. No frame is lost. The build that never asks for the card
   (`emu/forgotten_card.c`) must fail.
3. **What it cannot show**: the driver, a real card and its times. Those are for [the board](verification.md), before a release.
