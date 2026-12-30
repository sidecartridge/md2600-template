---
name: md2600-app
description: >-
  Use when writing or changing this template's app for the SidecarTridge Multi-device for
  Atari 2600 (RP2350B): what main() must do first, what an app must never do before it serves,
  how to start a game or a demo of your own, and how a build gets onto the board under Booster.
  Triggers on "make a game", "start a new app", "strip the demos", "add a demo", "add a command",
  "the 2600 asks the board for X", "change main()", "start the app", "deploy to the board", "build the UF2".
---

# Starting a game or a demo of your own

The page is `docs/your-game.md`; read it whole before the first line of code.

- [ ] The demos out first: `examples/hello/apply.sh`, on a tree with nothing to commit, then `git add -A`. It leaves
      `rp/src/game.c`, a small game that passes its checks: change it, do not start from nothing.
- [ ] The screen: a picture that moves is `fb.h`, words are `text.h`. Neither needs a 2600 program of yours. One
      program shows one of them: a title in text and a game in the framebuffer are two entries of the table.
- [ ] The rules apart from the picture: a structure with the game's state, a function that moves it one frame, and one
      that draws it whole.
- [ ] Rows, colours and speeds for each standard: 113 rows on PAL and 95 on NTSC, 50 frames a second and 60. Speeds in
      parts of a cell, as `game.c`'s, or things that happen so many times a second, as `snake.c`'s `due()`; colours from the table in `docs/pal-and-ntsc.md`.
- [ ] A frame's work has a limit however the player does: no loop that tries until it finds. `docs/games.md`
      says what else to take from `snake.c`, which is a demo.
- [ ] Heavy work on core 0, in `.frame`, with `budget_leftUs()` (`budget.h`, `docs/rp2350.md`) to stop in time; on core 1 only as a
      page work, never a loop of yours beside the capture, the banks or the streaming. Measured on the board, over SWD.
- [ ] Files: `sdcard.h` and FatFs (`docs/microsd.md`), from `.poll`, never in `.frame`, on core 1 or before the app serves; the text on
      the TV meanwhile. `FATFS`, `FIL`, `DIR` and buffers `static`. `sdcard_initFilesystem()` once, `sdcard_pollRemount()` on every turn,
      and a screen for no card.
- [ ] The network: `wifi.h` (`docs/radio.md`): `wifi_start()` once from `.poll`, under a screen that core 1 keeps, and `wifi_poll()` on every
      turn, where lwIP's callbacks run. The game goes on with no network, and says why there is none. Never a wait for a join, a
      password printed or a network of the app's own: Booster has them.
- [ ] A file from the network: `fetch.h` (`docs/network.md`), after `wifi_poll()` says joined, from `.poll` under a screen that core 1 keeps,
      never in a game: an https connection may take the processor for a second. Every end that is not `FETCH_DONE` told to the player. https here
      encrypts and does not check who answers: no secrets sent, nothing of the file trusted before its lengths are checked.
- [ ] Hardware on the board's PMOD connector: `pmod.h` (`docs/pmod.md`), a pin by its number there, 1 to 8, from `.poll` or `.frame`, never in
      the start. Before `pmod_output()` ask what is connected: nothing else may drive that pin, and 3.3 V is the most on any.
- [ ] A score or a clock: `digits_draw()` in every frame (`digits.h`, `docs/digits.md`), on rows of its own: they take
      its colour.
- [ ] A best score or a choice that stays: `appsettings.h` (`docs/settings.md`), started in the entry's `start` and saved
      when the game is over or the player says so, never in every frame: the main loop stops for 64 ms.
- [ ] A light for what cannot be seen on the TV: the VOL LED, `leds.h` (`docs/leds.md`), first touched in `.poll`,
      never before the app serves nor from code timed against the bus. EMUL stays on.
- [ ] A sound for what the player does: `effect.h` (`docs/sound.md`). What comes often has the least priority;
      `effect_frame()` in every frame; the last steps go down to a low volume.
- [ ] A recorded sound: `clip.py` on a WAV that the user may give away, `sample.h` and `fbsound_rom` (`docs/samples.md`).
      `sample_frame()` right after `fb_copy()`, in every frame; `vcsromSample.late` stays 0.
- [ ] A press is a button that was up in the last frame's set and is down in this one, looked at in every frame. When the
      game does not react, see first what it receives: the template's input test, or `vcsromInput` (`docs/input-windows.md`).
- [ ] A row has one colour: two things on one row share it.
- [ ] Nothing the player needs in the first rows, the last, or a column or two at each side: a TV may hide them.
- [ ] The rules in `tests/host/test_game.c`; the game played, and its picture, in `tests/emu/app_test.py`; a build that must
      fail it in `emu/`.
- [ ] The lint alone as soon as it builds, not at the end of `make check` (the page says how).
- [ ] Look at it: `mdfw run --headless` with `--script` and `--screenshot`, for both standards, and read the picture.

The files a page or this skill names as a demo's are gone once the demos are out: they are in the template's
repository, and in `demos.bak/` on the computer that took them out.

# The app under Booster

The page is `docs/booster.md`; the rules that protect the console are in `docs/verification.md`.

## Before the app serves, never

- **Anything before the power-on check.** `poweronCheck(CURRENT_APP_UUID_KEY)` is the first call
  in `main()`; any answer but `POWERON_RUN_APP` goes to `poweronJumpToBooster()`.
- **A flash write.** A sector takes 64 ms; the 6507 reads its reset vector about 14 ms after the
  board serves.
- **Large static RAM in crt0's work.** Put it on the heap or in `__uninitialized_ram`.
- **A watchdog scratch register but Booster's flag** (scratch 1), and no read of the slot past the
  app's own image.

## The start on the EMUL LED

- `startup_ok()` once the app serves: the EMUL LED on, steady. `startup_fail(code)` when it
  cannot start: the code blinked for ever, and in `vcsromStartupError`. A new start error gets
  the next number in `startup.h` and in `docs/booster.md`'s table.

## A ROM the app serves

Every ROM must be able to hand the console over (`docs/hand-over.md`):

- [ ] It reads the go word once a frame, in VBLANK, after its sends (`HANDOVER_CHECK`).
- [ ] The go word (`$FEF4`) is free in the bank its program checks from.
- [ ] Its stack and its RAM stay off `$E0`-`$EF`.
- [ ] Nothing at `$1FF0`: no reset code, no hotspot (not JANE, F0 or E0).
- [ ] The routine's 16 bytes in one page: `align 16` before `HANDOVER_ROUTINE`, which refuses
      otherwise.
- [ ] `handover_check.py agree` and `$(HANDOVER_STAY) stay` (`target/atari2600/Makefile`) pass on it,
      for PAL and NTSC, and `app_test.py` hands over from it.

And follow the frame (`docs/frame.md`):

- [ ] It reads `$FE10`, `$FE20`, `$FE30` once a frame, on the line where VSYNC ends, at the same
      cycle.
- [ ] Nothing else on `$FE00`-`$FEFF` but the bytes `rp/src/include/markpage.h` names; a new one is
      named there first.
- [ ] Its image holds a valid first frame.
- [ ] `markpage_check.py check` passes on it, for PAL and NTSC.

When it sends the board anything (`docs/capture.md`; the protocol's bytes:
`docs/building-on-the-board.md`, "The command channel"):

- [ ] Every byte by `cmp $FD00,x`, in VBLANK or overscan, before `HANDOVER_CHECK`.
- [ ] No code and no data on `$FC00`-`$FDFF`; no store there; no index that can cross into it.
- [ ] No answer: over 50 ms of silence before asking again.
- [ ] `channel_check.py check` passes on it, for PAL and NTSC. It runs with no board and sees only the
      commands with no answer.
- [ ] `app_test.py` counts the bytes the board takes from it: exactly those it means to send.
- [ ] The 300 ns an address must hold (`channel.c`) left as they are.
- [ ] The app calls `channel_start()` for it, and for no ROM that uses those pages.
- [ ] No code and no data on `$F800`-`$FBFF` either, in every bank: the board takes any read there as an
      input.

When it asks the board for something (`docs/command-channel.md`; `commanddemo.c` and `commanddemo.inc` are the
model):

- [ ] A function in the entry's `.command`, never a case in `channel.c`; numbers `$10`-`$7F`, or `$90`-`$FF` for one
      with no answer.
- [ ] A command with an answer is safe to do twice: it says the result, never what to add; or it carries a number
      of its own, and for the last one's the board repeats the answer, not the work.
- [ ] The function looks at `size` first, writes every byte it returns, 253 at most, and never blocks: the card's
      or the radio's result goes in the answer to a later command.
- [ ] The 2600 sends with `command.inc`, one command at a time, looks for the answer from the next frame on, and
      asks the same again after 6 frames. It never waits. `NO_SEED` at `$FC00` in its image.
- [ ] Some 90 bytes of payload a frame at most, on NTSC; `app_test.py` looks at the lines of every frame.
- [ ] A test like `test_commanddemo.c` sends yours twice; `app_test.py` counts the commands and shows their result.

When the player controls it (`docs/input-windows.md`):

- [ ] It stores 0 in `SWACNT` at its start.
- [ ] Once a frame, in VBLANK, before `HANDOVER_CHECK`: SWCHA, the fire buttons, SWCHB, then the frame
      counter last, each with one `cmp WINDOW_X,x` (`windows.inc`). Never from `WINDOW_X-1`, never a
      store.
- [ ] The board reads them with `input_get()` when `frame_poll()` says yes; with `input_staleFrames()`
      over 2, nothing is held.
- [ ] `input_check.py` passes on it, for PAL and NTSC, and `app_test.py` sees `vcsromInput.partial` 0
      and as many sets as frames.

When it is larger than 4 KB (`docs/bank-switching.md`; `banksrom.asm` and `banksdemo.c` are the model):

- [ ] Every switch is one read, `bit $FFF4+k`, never a store; no code, data or index on `$FFF4`-`$FFFB` in
      any bank.
- [ ] The code around a hotspot, the reset's code and the vectors at the same addresses in every bank;
      no two banks the same.
- [ ] `$FE00`-`$FEFF` empty in every bank, and read with bank 0 mapped only.
- [ ] From each switch to bank 0 until the page work is over: no hotspot, and nothing sent.
- [ ] The page work never blocks, runs on core 1, and is in SRAM with all it calls and reads; its
      functions are named in the `Makefile`'s `SRAM_ONLY`, its tables in `SRAM_DATA`.
- [ ] `banks_check.py check` passes on it, for PAL and NTSC, with `--sends` when it sends, and `app_test.py` sees `vcsromPageWork.late`
      and `vcsromBanks.strays` 0.

To put text on the screen (`docs/text.md`), no ROM is written: `textrom.asm` is served as it is.

- [ ] The app fills a `TextScreen` and calls `text_show()` when something changes, not every frame.
- [ ] Nothing else writes in the banks: the 6507 runs them, and a page half written jams it.
- [ ] With `frame_poll()` in the same app, `text_show()` is called when it has just said yes: it takes
      longer than a turn should.
- [ ] While the app waits, nothing reads the board's SELECT or the inputs: keep the waits short, or tell the
      player on the screen.
- [ ] 12 columns for what is read for long, 32 for lists. On NTSC the first line and the last may be hidden.
- [ ] Its screen is the one to show while the app waits for the card or the radio.

Which text screen: `text.h` for up to twelve lines, for anything the player answers with the joystick, and for a
screen that must stay while the app waits. `textpage.h` (`docs/text.md`, "Five lines on one page") for five lines or
fewer that the player only reads, when core 1 is wanted for something else. For that one, `textpagerom.asm` is served as
it is:

- [ ] `.banks = 1`, no `.sends`, no `.command`: the page fills `$F000`-`$FDFF`, so no inputs and no console's SELECT.
- [ ] `textpage_write()` once in every call of the entry's `frame`, and nowhere else, with nothing long before it: 1.5 ms
      in all. Twice in a frame, half of each letter never shows; much later, it jams the 6507.

To run a frame longer than 4 KB with no banks (`stream.h`; `docs/text.md`, "Twelve lines, streamed"). For text alone,
the banked `text.h` is better: it has the inputs.

- [ ] The code goes forward through its two regions: a loop stays inside a piece, and no piece jumps back.
- [ ] Each piece ends with a jump to the other region, the last one to the program's own code in `$FF00`-`$FFEF`.
- [ ] A piece runs for longer than the next takes to write: on the board, `vcsromStream.writeMaxUs` says how long.
- [ ] `write` on core 1, never blocking, in SRAM with all it calls and reads (`SRAM_ONLY`, `SRAM_DATA`).
- [ ] No `.sends`, no banks. `vcsromStream.incomplete` is 0 in `app_test.py`.

To show a picture 128 pixels across (`bitmap.h`; `docs/bitmap.md`), no ROM is written: `bitmap_rom` and `bitmap_ntsc_rom`.

- [ ] A PNG: `python3 tools/dev/picture.py convert NAME.png rp/src/include/NAME.h --preview OUT.png`, look at the preview,
      then `bitmap_show(&NAME[standard])`. Colours that change down the picture, a plain background.
- [ ] Drawn: 96 rows, steady, unless the detail is worth a flicker (`twoFrames`, 192 rows). All four colours of each row.
- [ ] Nothing one pixel wide on columns 88, 104 and 120. On NTSC the last row, or two, is not there.
- [ ] `bitmap_show()` once a frame at most; with `twoFrames`, every second one.
- [ ] No `.sends`, no banks, no joystick: SELECT leaves. A game goes on the framebuffer.

To draw a picture that moves (`docs/framebuffer.md`), no ROM is written either: `fbrom.asm` is served as it is,
with `.sends` true.

- [ ] `fb_start()` in the entry's `start`, then the first picture and `fb_show()`; in its `frame`, `fb_copy()`
      first, then draw in `fbPicture`, then `fb_show()`. Never `fb_copy()` anywhere else.
- [ ] Rows from `fb_rows()`, colours from a table for each standard.
- [ ] The arrays' places from `fb_layout.h`, never a constant.
- [ ] `app_test.py` compares the last picture with one made without the ROM (`fb_drawn()` in `common.py`), and
      `vcsromFb.copied` is the frames.

A demo's ROM is written here, short, after vcs-rom-emulator's; `inputrom.asm` and `inputdemo.c` are
the model.

## A new demo, or the app's own program

`docs/menu.md`. `main.c` does not change:

- [ ] Its two headers from `target/atari2600/demos.mk` (`grep -ni input` there shows every place), included
      in `demos.c`; its sources in `rp/src/CMakeLists.txt` and `mdfw.ini`.
- [ ] An entry at the end of `demos[]` in `rp/src/demos.c`: a number is a place, and the pages and tests use it.
- [ ] `.sends` only when the ROM sends and keeps `$F800`-`$FDFF` free; `.start` for a banked one.
- [ ] `poll()` ends in 0.5 ms, and only the card's or the radio's calls take longer, under a screen that core 1 keeps; `frame()` ends in
      the time a frame leaves.
- [ ] It may take core 1, a PIO, the DMA; it never stops them for another demo: `demos_goTo()` reboots.
- [ ] Large arrays in `__uninitialized_ram`: what crt0 clears delays every demo's serving.
- [ ] RESET for the game's restart. SELECT leaves.
- [ ] Its name in `DEMOS` in `tests/emu/app_test.py`, and its checks beside the others.

## The board's buttons

`docs/buttons.md`. Every demo leaves on the board's SELECT, and none writes code for it:

- Keep `select_poll()` in the main loop and what `main.c` does with its answer: SELECT already takes a new
  demo to the menu.
- Leave with `leave()`, never with a reboot of your own: the 6507 would jam until a power cycle.
- UP and DOWN are the app's: give `select_start()` a function. It must not block.
- Never move, delay or weaken `poweronCheck()`: SELECT held at power-on is the user's way out of a
  broken app.
- SELECT held 10 s erases Booster's settings. Never give it another meaning, never shorten it, and on
  the board never ask for it (`vcsromSelectAsk` 2) without the owner's word.

## The board's work in a frame

- Once a turn, `frame_poll()` (`frame.h`): when it is true, first put in the frame drawn last, in
  1.8 ms at most, then draw the next. When it is not, never write what the kernel reads or runs.
- Never block the main loop: nothing in it over 500 µs, or a mark met meanwhile is a missed frame.
  `vcsromFramesMissed` must stay 0 in the release build.

## PAL and NTSC

Every ROM exists for both standards, and the app serves the console's (`docs/pal-and-ntsc.md`):

- Write a frame for NTSC's tighter figures (VBLANK 37 lines, overscan 30), then check both:
  `make check` runs PAL and NTSC; a frame's `TIM64T` values are the standard's.
- No PAL constant on the board's side: lines, rates, frame counts, colours and the 6507's clock
  from `tvFigures` (`tvsetting.h`) or a table indexed by the standard; an address or value that
  differs between a ROM's builds from that standard's header.
- A new ROM's two headers both linked, in its entry of `demos[]` (`demos.c`): `main.c` serves the
  standard's.
- The standard comes from Booster's `TV_STANDARD` setting, read in place by `poweronTvStandard()`
  (`poweron.h`); PAL unless it says NTSC (`tvsetting_standard()`). Never save the global
  settings, and never measure the standard in the app.

## Checking the app with no board

While developing, check on emuMD2600, never by asking for the board (`docs/verification.md`):

- `make emu-check` after a change to `rp/src` or to a ROM's header; `make check` once at the end.
- To look: `emu/emumd2600/tools/mdfw run --headless --tv pal --frames 300 --screenshot last.png
  --report last.json`, then the picture and the report; again with `--tv ntsc`. Its own skill,
  `emumd2600`, has the options, the scripts and what each build error means.
- A new source of the app goes in `mdfw.ini` as in `rp/src/CMakeLists.txt`; one that drives the
  pins, PIO or DMA stays out, with a stand-in in `emu/mdfw_app.c`.
- What a sample does goes in `tests/emu/app_test.py`, written with `common.py`: the variables it reports, listed in
  `mdfw.ini`, its picture, a script in place of the joystick, and a build that must fail.
- Never a figure of time from it. Timing, the bus engine and the ARM build are checked on the
  board before a release, in one session: the `console-test` skill.

## Getting a build onto the board

- The loop: deploy the DEV APP once (`make deploy`), then flash every new build with
  `tools/dev/flash.sh debug`: it runs as the selected app, with no Booster in between.
- A flashed build that never serves (no heartbeat, core 0 running in Booster's flash at
  `0x108xxxxx`) is the power-on check doing its job: Booster's `BOOT_FEATURE` is no longer the DEV
  APP (going back to Booster's menu changes it). `make deploy` once again.
- With the probe before any deploy: `tools/dev/flash.sh debug`, then launch the DEV APP from
  Booster's Apps page.
- Over Wi-Fi: `./build.sh sidecartridge_vcs_16mb_rp2350b release
  44444444-4444-4444-8444-444444444444`, then `make deploy`.
- Ask where the board is, what it runs and who holds the probe before either.
