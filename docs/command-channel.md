# The command channel: the 2600 asks, the board answers

[The capture](capture.md) takes a byte from the 2600, and the channel makes commands of the bytes: a number, a
payload of up to 255 bytes, and an answer of up to 253 in a page of the ROM. This page is how to add a command
of your own, on both sides, and the one mistake that everybody makes first.

- **Choose it** when the 2600 needs something only the board has or can do: a level from the card, a score from
  the network, a random number, a sum too long for the 6507.
- **Do not choose it** for the joysticks and the switches: [the input windows](input-windows.md) send them in four
  reads. Nor for what the board decides by itself: it writes that in the ROM, with nothing asked.

## The rule everybody breaks first

**A command with an answer must be safe to do twice.** When an answer is late, the 2600 cannot know whether the
board did the command or never got it. It asks again, and the board may do it a second time. So say what the
result is, not what to add to it:

| | Done once | Done twice |
| --- | --- | --- |
| "Add 1 to the count" | Right | **Wrong** |
| "The count is 5" | Right | Right |

What cannot be said that way carries a number of its own, one more for each new request. When the number is the
last one's, the board does not do the work again, and gives the same answer again: the 2600 never saw it.

## The demo

`rp/src/commanddemo.c`, and `target/atari2600/src/commanddemo.inc` in [the text's](text.md) 2600 program:

- **hello**: the 2600 asks for the board's build ID, and sends the bytes it read to the board's **log**, a command
  with no answer. The TV shows the log: what the 2600 read, not what the board wrote.
- **Fire**: each press is told to the board by two commands of the demo's own, "add 1" and "the count is N".
- **Down and fire**: the 2600 takes the first answers as late and asks again. The two counts are not the same any
  more, and turn red.

In [the menu](menu.md) it is "The command channel", demo 7. With no board, from the repository's root, a press
with late answers:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 7\n60 set vcsromHandoverAsk 1\n150 p0 down fire\n155 p0\n' > build/emu/command.txt
for n in 300 301; do
  emu/emumd2600/tools/mdfw run --headless --tv pal --frames $n --script build/emu/command.txt \
    --screenshot build/emu/command-$n.png build/emu/app.mdfw
done
```

Two pictures, as [32 columns](text.md#what-it-is) need. On the board, with the console running:
`swd.py word vcsromNextChoice --set 7 --elf ELF`, then `swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

## A command of your own

**On the board**, a function, and its name in your entry of `demos[]` as `.command`, with `.sends` true
(`rp/src/include/commands.h`):

```c
#define GAME_LEVEL 0x10U

uint32_t game_command(uint8_t command, const uint8_t* payload, uint32_t size,
                      uint8_t* reply) {
  if (command != GAME_LEVEL || size != 1U) return CHANCORE_UNKNOWN;
  if (payload[0] >= LEVELS) return 0;  // answered, with nothing
  memcpy(reply, levels[payload[0]], LEVEL_BYTES);
  return LEVEL_BYTES;
}
```

| Numbers | |
| --- | --- |
| `$10`-`$7F` | Yours, answered |
| `$90`-`$FF` | Yours, one-way: no answer, and nothing to wait for |
| `$01` echo, `$02` hello, `$80` log | The channel's, in every app. The rest of `$00`-`$0F` and `$80`-`$8F` is kept for it |

A number that is nobody's is answered with no bytes.

**On the 2600**, `command.inc`'s macros. Ask in one frame, look in the next ones, and never wait in between:

```asm
        COMMAND_BEGIN #$10, #1  ; the command, the payload's size
        ldx LEVEL
        COMMAND_BYTE            ; a payload byte, in X
        COMMAND_END
```

```asm
        COMMAND_ANSWERED NotYet ; goes there when it has not come
        lda REPLY_DATA          ; REPLY_SIZE bytes from here, until the next answer
```

`AskBoard` in `commanddemo.inc` is all of it: one command at a time, six frames for the answer, then the same
command again. The payload may come from the ROM or the RAM, a byte at a time in X; A holds the checksum.

In a program of your own, `$FC00` holds `NO_SEED` until the board writes there: `command.inc` says why.

**`$80` is your print.** What a 2600 program sends to the log is in `vcsromChannelLog`, the last 256 bytes, byte n at
n modulo 256; `vcsromChannelLogCount` is how many came. Read it at its address with `swd.py read` while the console
runs, or show it: the demo shows the first 32.

## The rules

- **The function never blocks.** It runs in [the main loop](frame.md#the-rules). For the card or the radio, start
  the work, answer "not yet", and answer the result to a later command.
- **Look at `size` before reading `payload`**, and write every byte you return: `reply` still has the last answer.
- **One command at a time, the same one until it is answered.** There is one reply page. Ask another before the
  answer comes, and both have the same token: the first one's answer passes for the second's.
- **A long payload does not fit in a frame.** At 24 cycles a byte, NTSC's VBLANK holds some 90 in the text's
  program; more, and the picture jumps. Send the rest in the next frame, with A, the checksum, kept in RAM. The
  same goes for reading a long answer.
- **With no answer, over 50 ms of silence before asking again**, or the board takes the new command for the rest of
  the old one. Then use the seed of that moment as the token: `COMMAND_BEGIN` does.
- [The capture's rules](capture.md#the-rules) hold: sent with `cmp $FD00,x` in VBLANK or overscan, before the
  hand-over's check, and `$F800`-`$FDFF` free in every bank.
- **Do not add your commands to `channel.c`**: it is another repository's file, unchanged. A number it does not know
  comes to your function.

## What it costs

- **The image**, release builds on 2026-12-24, against the same app before it: `.text` 25,844 to 26,412 bytes,
  `.rodata` 167,396 to 233,300 (the demo's two 32 KB ROMs), `.bss` 10,776 to 10,796, `.data` the same.
- **The 6507**: a command with one byte of payload is some 70 cycles, a line. In the demo's longest
  frame, 32 bytes to the log, each byte takes 24, and all of it 12 lines of VBLANK's 37 or more.
- **An answer's time** is the main loop's longest turn and your function's: 836 and 18 µs in the demo, in a PAL console.
  The demo looks a frame later, so a screen of text written meanwhile does not make it late.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **On the host**: `tests/host/test_commands.c` sends commands as the 6507 does: which function gets each number,
   and an answer of 253 bytes. `tests/host/test_commanddemo.c`: a payload of the wrong size, and the two counts with every
   command done twice. The protocol has [its own test](capture.md#how-it-is-checked).
2. **The ROM alone, on Stella**: `channel_check.py`, for a program that never gets an answer: whole commands, and
   the silence between them. It presses nothing: a program that asks only when
   the player does something fails with "no command sent". Also the checks of a ROM with [text](text.md#how-it-is-checked) and inputs.
3. **The app on emuMD2600** (`asked()` in `tests/emu/app_test.py`): the text on the TV, hello's answer in it, after
   three presses, and with one of them late; every byte and command counted. The same with a channel that starts
   after the 2600's first command, and an answer longer than the line (`emu/slow_start.c`). A build whose "the count is N" is not
   safe to do twice must fail (`emu/counts_twice.c`).

**On the board**, a minute in a PAL console on 2026-12-25: hello answered, the log's line right, no byte lost and no
command broken. Not tried there: an answer that is really late.

The protocol, byte by byte:
[The command channel](building-on-the-board.md#the-command-channel). The channel is
[vcs-rom-emulator's](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/command-channel.md); that
repository is private: the link needs access to it.
