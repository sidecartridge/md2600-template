# The menu: many programs in one app

An app is rarely one screen: a title, a game, its options. Here each is an entry in a table, with its own
2600 program and its own code on the board, and the app reboots from one to the next. The menu is the first
entry, and lists the others. This page is how to add yours, and how to start your app from the menu.

## What it is

1. **A demo is data**: an entry of `demos[]` in `rp/src/demos.c`, with its name, its two ROMs (PAL and NTSC)
   and the functions the main loop calls for it.
2. **`main.c` runs one entry**, the one [the kept word](hand-over.md#the-interface) names, or the menu when
   there is none, as at every power-on. It knows no demo by its name.
3. **The change is a reboot**: [the hand-over](hand-over.md), the kept word, and the next one starts on a
   clean board. A demo takes whatever it needs, core 1, the PIO, the DMA, the memory, and never gives it back.

- **Choose it** when parts of your app need different 2600 programs, or the same hardware.
- **Do not choose it** between two screens that one program can draw: [the text](text.md) goes from one to
  the other in the next frame. A reboot makes the picture stop for some 0.3 s.

## The demo

The menu itself: `rp/src/menu.c`, on the text's 2600 program. Up and down move, left and right turn the page
when there are more than eight lines, fire starts. The last line of the list goes back to Booster.

| SELECT, the board's button or the console's switch | Goes to |
| --- | --- |
| In a demo | The menu, with the cursor on that demo |
| In the menu | Booster |

The console's works where the program sends [the inputs](input-windows.md): the menu, the input windows,
the text, the framebuffer, the command channel, Snake, the sound effects, the samples, the input test, the digits, the settings, the LEDs, the time budget, the microSD card, the radio, the text from the network and the expansion pins. The others leave with [the board's](buttons.md).

With no board, from the repository's root, the third demo chosen with the joystick:

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '30 p0 down\n34 p0\n40 p0 down\n44 p0\n50 p0 fire\n54 p0\n' > build/emu/menu.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --script build/emu/menu.txt --screenshot build/emu/menu.png build/emu/app.mdfw
```

With a window, and the keyboard as the joystick, the last line is
`emu/emumd2600/tools/mdfw run --tv pal build/emu/app.mdfw`.

## The interface

`rp/src/include/demos.h`. An entry, all but its name and ROMs optional:

```c
{.name = "My game",
 .rom = {[TV_PAL] = game_rom, [TV_NTSC] = game_ntsc_rom},
 .banks = 1,             // or BANKS_F4_COUNT
 .sends = true,          // the ROM sends commands or inputs
 .start = game_start,    // once, before the 6507's first hotspot
 .frame = game_frame,    // when a frame begins
 .poll = game_poll,      // on every turn of the main loop
 .command = game_command},  // the 2600 asks something
```

| You write | It must |
| --- | --- |
| `start(rom, image, standard)` | Be there for a banked ROM: copy the other banks and start the switching, as `banksdemo_start()` or `text_start()`; or for [a streamed one](text.md#twelve-lines-streamed). False blinks [error 3](booster.md#the-start-on-the-emul-led) |
| `frame(rom, standard)` | Put in the next frame, in [the time there is](frame.md) |
| `poll()` | End in [0.5 ms](rp2350.md#where-work-goes). Only a screen that core 1 keeps lets it take longer: [the card](microsd.md#the-rules), [the radio](radio.md#the-rules), [the network](network.md#the-rules) |
| `command(...)` | Be safe to do twice, and never block: [the command channel](command-channel.md) |

- `demos_goTo(number)`: another entry, by its place in the table; the menu is 0. For a game that ends and
  shows its scores in another program.
- `vcsromSelectAsk = SELECT_ASK_UP`: one level up, as SELECT.
- `vcsromCameFrom`: the entry that was left for this one.

**To add a demo**: its ROM in `target/atari2600/demos.mk`, for both standards (`grep -ni input` there shows
every place for one ROM), its two headers in `demos.c`, its sources in `rp/src/CMakeLists.txt` and `mdfw.ini`,
its entry **at the end of the table**, and its name in `DEMOS` in `tests/emu/app_test.py`. The menu shows it
by itself.

**To start your app from this one**, `examples/hello/apply.sh` takes the menu and the demos out, and leaves a
table with one entry, yours: a power-on starts it at once, and SELECT goes from it to Booster
([Making your game](your-game.md)). The menu works as the first entry only.

## The rules

- **A demo's number is its place in the table.** One added in the middle renumbers those after it, in the pages
  and the tests too.
- **Do not stop a demo to start another.** Nothing here gives core 1 or a PIO back.
- **What must outlive the reboot** goes in memory that the start does not clear (`__uninitialized_ram`), with
  a mark, as the kept word: a power-on leaves noise there.
- **`sends` is true only for a ROM that keeps `$F800`-`$FDFF` free**: the board takes any read there as the
  2600's.
- **A name has 30 characters at most.** A longer one is cut.
- **A stick held from the demo left does not move the cursor** until it is centred.
- **RESET is the game's.** SELECT means one level up everywhere; a game that needs it for its options takes the
  call of `select_console()` out of `main.c`, and leaves by the board's.
- **The large arrays of every demo are in the image together**: those the start clears make every demo serve
  later. Put them in `__uninitialized_ram`.

## What it costs

- **The image**, release builds on 2026-12-24, against the same app before it: `.text` 23,844 to 24,732
  bytes, `.rodata` 158,748 to 159,100, `.bss` 10,708 to 10,728, `.data` the same. No ROM of its own.
- **A demo more** is its two ROMs, its code, and 36 bytes for its entry.
- **The power-on** starts a banked program: after serving, 28 KB more to copy and the first screen to write.

## How it is checked

1. **On the host**: `tests/host/test_menu.c`, a list of three pages: each direction, the ends of the list, fire,
   the cursor on the demo left, fire and the stick held from before. `test_select.c` has the console's SELECT, and
   `test_joystick.c` is Booster's.
2. **On emuMD2600**, PAL and NTSC, in `tests/emu/app_test.py`: the menu's exact picture; every demo started with
   the joystick, and Booster; back from each one with the board's SELECT, and from seven with the console's, to
   the menu with its cursor there. A build whose fire starts another demo must fail (`emu/wrong_entry.c`).

**On the board**, in a PAL console on 2026-12-25: more than 50 changes of demo, asked over SWD and with the joystick, on
one power-on: none failed, and no demo missed a frame.

The joystick's code is [Booster's](https://github.com/sidecartridge/rp2350-booster-bootloader), and the table
is after [md-framebuffer-template's](https://github.com/sidecartridge/md-framebuffer-template), for the
Atari ST.
