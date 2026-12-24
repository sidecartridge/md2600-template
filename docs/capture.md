# The capture: a byte sent by one read

The cartridge port has no write line: a 2600 program can only read the cartridge. So it sends the
board a byte **by reading an address**: a read of `$FDxx` is the byte `xx`. The board sees every
address on the bus, takes that one, and can answer by rewriting a page of the ROM it serves. The
joystick, the console's switches and every command to the board travel this way. This page is that
byte: how it is taken, the one rule for sending it, and what it costs. The words of a 2600 frame
(VBLANK, overscan, a scanline) are explained in [The frame](frame.md).

## What it is

1. **The program reads the command page**, `$FD00`-`$FDFF`, with X as the byte:

   ```asm
        ldx #$AB
        cmp $FD00,x             ; sends $AB
   ```

   The value read means nothing. `cmp` leaves A alone, for the checksum.
2. **Core 1 takes the byte.** It does nothing but read the address lines. An address on the command
   page counts once it has held for 300 ns: the 6507 holds a read for about 840 ns, and its address
   lines pass through other addresses while they change. A stay on the page is one byte, however long.
3. **Core 0 gathers the bytes** into commands in the main loop, `channel_poll()`, and writes the
   answer into the reply page, `$FC00`-`$FCFF` of the ROM being served.

A command is `$AB $CD`, a token, the command, the payload's size, the payload and an 8-bit checksum.
The answer is there when the reply page names the command's token **and** its seed, the token for the
next command, has moved. Where each of those bytes sits, the retries and the commands there are:
[The command channel](building-on-the-board.md#the-command-channel) (its `--channel` is an option of
vcs-rom-emulator's build; here the channel is always built). `capturerom.asm` does all of it in a page
of code.

- **Choose it** whenever the 2600 has something to tell the board. A ROM that only shows what the
  board draws needs only [the frame mark](frame.md).

## The demo

`target/atari2600/src/capturerom.asm`: once a frame it sends twelve colours in an echo command and
draws what comes back, a colour a band, read straight from the reply page. A rainbow that moves
means the commands are answered; a black screen means no answer.

In [the menu](menu.md) it is "The capture", demo 2. With no board, from the repository's root:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 2\n60 set vcsromHandoverAsk 1\n' > build/emu/capture.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --script build/emu/capture.txt --screenshot build/emu/capture.png build/emu/app.mdfw
```

On the board, with the console running: `swd.py word vcsromNextChoice --set 2 --elf ELF`,
then `swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

## The interface

`rp/src/include/channel.h`:

- `channel_start(romSram, 1, true)`: after `romemul_start()` and before the 6507's first command. It
  writes the first seed into the reply page and starts core 1. Only for a ROM that keeps both pages
  and [the input windows](input-windows.md) free, `$F800`-`$FDFF`.
- `channel_poll()`: on every turn of the main loop. It takes the bytes, runs the commands and
  writes the answers. It does nothing until the channel is started.
- The commands are the cases of `handle()` in `rp/src/channel.c`. A command of your own is one more
  case, in your app's copy of that file: write in its header what you changed, so that the next copy
  from its source does not lose it.

Read over SWD with `swd.py word NAME --elf ELF`: `vcsromChannelRejects`, stays on the page too short to be a
byte; `vcsromChannelPollGapMaxUs` and `vcsromChannelPollWorkMaxUs`, the longest time between two
polls and the longest poll. Their sum is the longest a command waits for its answer.

## The rules

- **One read for each byte, and no other read of the page.** The 6507 makes reads the program does
  not name: an index that crosses a page reads a wrong address first. `lda $FDFF,y` with Y at `$F5`
  wants `$FEF4` and reads `$FDF4` on the way: the board takes `$F4`, a byte nobody sent, and drops the
  command it falls into. Send with `cmp $FD00,x` only, which never leaves the page.
- **The 300 ns are not shortened** (`CHANNEL_DWELL_NS`, `rp/src/channel.c`): with 250, on
  vcs-rom-emulator's bench and with the SRAM busy, addresses only passing through the page were taken
  as bytes.
- **Never a store to the page**: the ROM is driving the bus at the same time.
- **Both pages free**: no code and no data on `$FC00`-`$FDFF`. The board writes the reply page. And
  `$F800`-`$FBFF` free: a read there is an input.
- **Send in VBLANK or overscan, before the hand-over's check**: a command cut in two is dropped after
  50 ms, and the next one with it if it comes sooner.
- **No answer: wait more than 50 ms, then ask again** with the seed read again: 4 frames from one
  command to the next are enough for PAL and NTSC. A command with an answer must be safe to run
  twice. A one-way command (`$80` and up) has no answer to wait for.
- **Core 1 belongs to the capture** while it runs: nothing else may use it.
- **The main loop still never blocks** ([a frame](frame.md#the-rules)): an answer waits for the
  next `channel_poll()`.

## What it costs

- **The image**, clean release builds on 2026-12-23, against the same app before the capture:
  `.text` 10,752 to 13,804 bytes, `.rodata` 8,808 to 17,060 (the demo's two 4 KB ROMs), `.data` 4,796
  to 5,324, `.bss` 6,400 to 8,816. The bench's cases for the channel are in these too.
- **Before serving**: 528 more bytes of `.data` copied and 2,416 more of `.bss` cleared before
  `main()`, whatever ROM is served. The time is measured on the board before a release
  ([serving](serving.md)).
- **The board**: core 1 and its 2 KB of stack. No PIO state machine and no DMA channel.
- **On the 6507**: 4 cycles a byte for the read. The demo's command, 18 bytes with the checksum and
  the colours looked up, is about 435 cycles, 6 scanlines of VBLANK.
- **The answer's time** was measured by vcs-rom-emulator with the same code on a PAL console: within
  26 µs of a command's last byte. It has not been measured in this app.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **The host**: `chancore_test.py` compiles the protocol and feeds it commands of every size and
   byte, garbage, a bad checksum, a gap, a repeated token and an overrun.
2. **The ROM alone, on Stella**: `channel_check.py check` takes every read of the command page, the
   6507's own included. It needs whole commands with nothing between them, and over 50 ms after one
   with no answer. `selftest` puts seven faults into the ROM, and each must be caught for its own
   reason. There is no board in this run, so **it never sees the code that runs after an answer**.
3. **The app on emuMD2600** runs that code, with the board's side (`captured()` in
   `tests/emu/app_test.py`): the bytes taken must be the demo's 18 a frame and no more, every
   command answered, and the picture the one of the colours sent. A ROM of your own needs the same
   count of its bytes. A build whose program sends one stray byte (`emu/stray_byte.c`) must fail:
   every command is dropped and the screen is black.

The emulator gives the board one byte for each read, so it cannot show whether the 300 ns and the
real address lines do the same. That is checked on the board before a release
([how a change is checked](verification.md)).
