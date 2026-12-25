# The board's buttons: SELECT, one level up

The board has three buttons: SELECT, SELECT_UP and SELECT_DOWN. SELECT means the same in every app, as
in the Atari ST's microfirmwares, and every demo has it with no code of its own. UP and DOWN are the
app's.

## What SELECT does

| SELECT | What happens |
| --- | --- |
| Held while the console is switched on | Booster runs, before the app does anything: [the power-on check](booster.md#the-interface). It is the way out of an app that does not work |
| Pressed for less than 10 s | One level up, when it is released: from a demo to the menu, from the menu to Booster |
| Held for 10 s | A factory reset: the Wi-Fi and Booster's other settings are erased, and Booster opens its first setup. The microSD card is not touched |

The console's own SELECT goes one level up too, from a program that sends [the
inputs](input-windows.md), and never resets anything.

1. **`buttons.c` finds the presses**: an interrupt notes each edge, and `buttons_poll()`, from the main
   loop, waits until the level is steady and tells a short press from a long one. A press that came and
   went while the loop was busy is seen too, but not one made whole while interrupts are off: the
   hand-over's 1.3 s at most, and the erase. It is vcs-rom-emulator's.
2. **`select.c` says what SELECT asks**: `select_poll()` answers one level up, the reset, or nothing.
3. **`main.c` does it**, through [the hand-over](hand-over.md) when a console runs, at once when none
   does.

## The interface

`rp/src/include/select.h`:

- `select_start(others)`: once, after serving. `others` is your function for UP and DOWN, or `NULL`.
- `select_poll()`: on every turn of the main loop. It returns `SELECT_ASK_UP`, `SELECT_ASK_RESET` or
  `SELECT_ASK_NONE`, once for each press.
- `select_console(swchb)`: the console's switches, with each set of inputs. `main.c` calls it.

```c
static void onButton(uint32_t button, bool longPress) {
  if (button == BUTTON_UP && !longPress) nextLevel();
}
...
select_start(onButton);
```

`others` runs in the main loop, inside `select_poll()`: it must not block.

`vcsromButtons` counts each button's presses, short and long. A press can be asked with no finger, over
SWD: `swd.py word vcsromSelectAsk --set 1 --elf ELF` is a short press, and 2 the factory reset, **which
erases the board's settings**.

With no board, from the repository's root, SELECT pressed in the capture's demo (`board up` and
`board down` press the other two):

```sh
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/app.mdfw
printf '60 set vcsromNextChoice 2\n60 set vcsromHandoverAsk 1\n150 board select\n160 board\n' > build/emu/select.txt
emu/emumd2600/tools/mdfw run --headless --tv pal --script build/emu/select.txt --screenshot build/emu/select.png build/emu/app.mdfw
```

## The rules

- **Never reboot under a running console.** The 6507 is reading the cartridge, and jams until the next
  power cycle. Leave with `leave()` in `main.c`, which hands the console over first.
- **Every ROM sends the frame marks** ([the frame](frame.md)): they are how the board knows a console
  runs. Without them SELECT reboots at once, and the console crashes.
- **With no trigger, the app goes on.** A program that does not leave the cartridge has no hand-over:
  `vcsromHandover.timeouts` counts it, and the user has the power switch, with SELECT held. After a
  factory reset the settings are gone all the same, and the next start opens Booster.
- **The power-on check stays first in `main()`.** Nothing here replaces it.
- **The reset erases first and hands over after.** The erase takes some 64 ms, up to a few hundred, and
  the 6507 waits for 276 ms at most. The bus engine serves from SRAM, so the 2600's program runs on.
- **The reset sets no flag for Booster.** SELECT is still down when the board starts again; with the
  settings erased, the power-on check runs Booster by itself.
- **Nothing in flash runs during the erase**: interrupts are off, and core 1's code, the capture's or
  [the bank switching's](bank-switching.md), is in SRAM. Work of your own on core 1 must be in SRAM too
  with all it reads, or stopped first.
- **`BUTTONS_LONG_MS` is 10000**, in `rp/src/CMakeLists.txt` and `mdfw.ini`: `select.c` refuses to build
  with another value. It is UP's and DOWN's long press too.
- **A button already down when `select_start()` runs is ignored** until it is released.
- **Do little between the press and the reboot.** If SELECT is down again when the board starts, the
  power-on check opens Booster, also on the way from a demo to the menu.

## What it costs

- **The image**, release builds on 2026-12-23, against the same app before it: `.text` 13,372 to 15,084
  bytes, `.data` 6,676 to 7,436 (the SDK's flash erase and the interrupt, in SRAM), `.bss` 9,944 to
  10,440, `.rodata` 25,300 to 25,312.
- **Core 0**: one interrupt an edge, and a look at three pins a turn. No PIO, no DMA, nothing on core 1.

## How it is checked

- `tests/host/test_select.c`: the presses on simulated pins: short, 10 s, a bounce, one that came while
  the loop was away, a button already down at the start; the console's SELECT; and what the reset erases.
- `tests/emu/app_test.py`, PAL and NTSC: SELECT in each demo goes to the menu, and from there to
  Booster; held 10 s, only the settings' sector is erased and the frames stay steady; with no trigger
  the picture never changes. A build that reboots with no hand-over (`emu/bare_reboot.c`) must fail.
- **On the board**, 2026-12-25, asked over SWD (`vcsromSelectAsk`): SELECT from every demo, also 6 frames after it
  started. The factory reset from [the banks' demo](bank-switching.md): the 2600's program ran on through the erase and
  read the trigger 19 ms after the go word, then Booster's first setup. With no console the board rebooted less than
  75 ms after it was asked. The emulator's erase takes no time, so no check on the computer sees one done after the
  hand-over instead of before. Not tried: the bounce of a real button held 10 s.

vcs-rom-emulator's page on the buttons, with the wiring:
[The buttons](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/peripherals.md#the-buttons).
That repository is private: the link needs access to it.
