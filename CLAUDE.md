# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

**Two readers.** To make a game, a demo or an app **from** this template, start with the `md2600-app`
skill's first list and [Making your game](docs/your-game.md): `examples/hello/apply.sh` takes the demos
out, and puts the app's own `CLAUDE.md` in place of this one. Everything below is for work **on** the
template itself; its rules about branches, the backlog and Diego are not an app's.

## What this repository is

**md2600-template**: the template to develop microfirmware apps for the SidecarTridge
**Multi-device for the Atari 2600**, a cartridge built on an **RP2350B**. It is to the 2600 what
`../md-microfirmware-template` and `../md-framebuffer-template` are to the Multi-device for the
Atari ST, and closer to the second.

**Its goal is to teach a developer, an agent or a person, what to do to make a new game or
demo.** The demos are the means, not the goal: the template is a Swiss knife. Each technique
(the 2600's screens, the command channel, the inputs, sound, a game, the RP2350, the microSD
card, the radio; PAL and NTSC) is a tool a developer picks up and combines with the others in
one program: its code with an interface an app calls, a small demo that uses it, the page that
explains it, and what an agent needs to apply it. One sample app holds the demos behind a
browsable list on the TV; a developer strips them and starts from what is left. The app is
launched by Booster 3.0.

### The state of the tree

**The developer tools and an app Booster starts, serving a ROM.** `rp/src` is the app's firmware:
linked at `0x10000000` with Booster's boot stage 2, the power-on check first in `main()`, then the
ROM of the demo the kept word chooses, the menu when there is none, served by the bus engine taken
from vcs-rom-emulator, with its bench and boot trace; the hand-over before every reboot with a console running
(to Booster, or into the app with a kept word choosing what it serves), asked by the board's SELECT or
over SWD; a heartbeat
for the tools, the console's frames followed one by one (`frame.h`), the build ID in flash and,
in a debug build, the debug console. One image holds the PAL and the NTSC build of every ROM, and
serves the one Booster's `TV_STANDARD` setting names (PAL when absent), read in place before
serving. `./build.sh` makes
the UF2 and the descriptor in `dist/`; `make deploy` sends the DEV APP's build to Booster over Wi-
Fi. It keeps the `vcsrom*` names the tools taken from vcs-rom-emulator read. `target/atari2600`
holds the 2600 programs, the hand-over test ROM and the demos', checked on Stella for PAL and
NTSC; their headers are in `rp/src/include`. `mdfw.ini`, `emu/` and `tests/emu` run the app itself
on emuMD2600 (a submodule pinned to v1.3.1), with no board. A menu and twenty-three demos: the
hand-over, the capture, the input windows, the bank switching, the text, the framebuffer, the
command channel, Snake, a whole game, the text on one page, the streamed text, the bitmap, the sound
effects, the samples, the input test, the digits, the settings, the LEDs, the time budget, the microSD card, the radio, a text and a picture from the network, and the expansion pins. `examples/hello` takes them out and leaves a small game with its checks.

## Building and checking

- `tools/dev/flash.sh <release|debug> [--build-only]`: build out of tree, flash through the
  Debug Probe and verify. `make check`: everything this computer can check, one exit code (the
  host tests, the 2600 programs for PAL and NTSC, the app on emuMD2600, both builds and their
  lint, the documents).
- **Development is checked on emuMD2600, the hardware before a release** (`docs/verification.md`,
  the `md2600-app` skill): `make emu-check` runs the app's own C, built by `mdfw.ini`, in a PAL and
  an NTSC console. What it cannot show (timing, the ARM build, the bus engine) waits for the
  release's one session on the board. A new source of the app goes in `mdfw.ini` too.
- Every tool, its source and which commands halt the cores: `tools/dev/README.md`. The levels of
  checking and the console's rules: `docs/verification.md`. The index:
  `docs/README.md`.
- **Serve first** (`docs/serving.md`): the 6507 reads its reset vector ~15 ms after the board
  serves, cold, and only a power cycle brings it back: after the power-on check, nothing but the
  ROM's copy comes before `romemul_start()`. The ROM sits in `__uninitialized_ram`; timed code in
  SRAM, its names in the `Makefile`'s `SRAM_FUNCTIONS`. A console test, before a release, follows
  the `console-test` skill.
- **With a console running, never a reboot without the hand-over** (`docs/hand-over.md`): the
  go word, the trigger, then the flag or the kept word, and the reboot at once. A ROM the app
  serves keeps the hand-over's rules (the `md2600-app` skill's checklist).
- **The start on the EMUL LED** (`docs/booster.md`, `rp/src/include/startup.h`): on, steady,
  once the app started and serves (`startup_ok()`); a start that fails blinks its error code
  for ever (`startup_fail(code)`, also in `vcsromStartupError`). Nothing else in the critical path
  drives the LEDs.
- **PAL and NTSC** (`docs/pal-and-ntsc.md`): every ROM built for both, `make -C target/atari2600`
  and `TV=NTSC`; the board's side takes each standard's figures from `tvsetting.h` or the
  standard's header, never a PAL constant; the app only reads Booster's global settings, never
  saves them.
- **The frame** (`docs/frame.md`): the main loop calls `frame_poll()` on every turn and never
  blocks; a byte of `$FE00`-`$FEFF` is used only once `markpage.h` names it.
- **The capture** (`docs/capture.md`): a read of `$FDxx` sends the board `xx`. A ROM sends with
  `cmp $FD00,x` only and keeps `$FC00`-`$FDFF` free; core 1 belongs to the capture while it runs.
- **The command channel** (`docs/command-channel.md`): an app's commands are a function in its entry
  (`.command`), numbers `$10`-`$7F`, or `$90`-`$FF` with no answer; `channel.c` stays as its source has it. A
  command with an answer is safe to do twice, and never blocks. The 2600's side is `command.inc`.
- **The input windows** (`docs/input-windows.md`): the joysticks, fire and the console's switches, sent
  once a frame, the frame counter last; `input_get()` has the set. `$F800`-`$FBFF` free in every ROM
  served with the capture running. The input test (`inputtest.c`) shows what a program receives.
- **Bank switching** (`docs/bank-switching.md`): F4, core 1 switching; the page work runs on core 1 after
  each switch to bank 0. A hotspot (`$FFF4`-`$FFFB`) is read, never written; the page work never blocks and
  uses nothing in flash, its functions in the `Makefile`'s `SRAM_ONLY`, its tables in `SRAM_DATA`.
- **Text** (`docs/text.md`): `text_show()` writes a screen's pages on core 0 and core 1 copies them in; nothing
  else writes in the banks. `txtgen.c` and `txttool.py` write the same bytes: both change at their source.
  On one page (`textpage.h`): no banks, no core 1, no inputs; `textpage_write()` once at the start of every
  frame, 1.5 ms at most: the 6507 runs it.
- **Streaming** (`stream.h`, `docs/text.md`): a frame of more than 4 KB of code, in pieces that core 1 writes ahead of the
  6507, never the main loop, which stops at the hand-over. The program only moves forward. No banks, no capture.
- **The bitmap** (`docs/bitmap.md`): `bitmap_show()` writes a picture's code on core 0, core 1 streams it: 1.5 ms a piece.
  Columns 88, 104 and 120 never show. `bmpcode.c` and `bmpcode.py` write the same bytes: both change at their source.
  Text and bitmap share their two sets between the cores by `setswap.h`.
- **The framebuffer** (`docs/framebuffer.md`): the app draws in `fbPicture` and calls `fb_show()`; `fb_copy()` first thing
  when `frame_poll()` says yes, never later: the screen tears. `fbrom.asm` serves any picture; its layout
  header comes from its symbols.
- **Digits** (`docs/digits.md`): a number in the framebuffer's picture, `digits_draw()` in every frame, after the picture is
  cleared. `tests/emu/digits.py` has the shapes again.
- **Settings** (`docs/settings.md`): `appsettings.h`, the app's own 4 KB of flash, on Booster's library unchanged
  (`settings/`). Saved when the player is done, never before the app serves nor in every frame: the main loop stops for 64 ms.
- **LEDs** (`docs/leds.md`): `leds.h`, from the main loop once the app runs. VOL is the app's; EMUL stays on, at most dark for a moment.
- **The time budget** (`docs/rp2350.md`): `budget.h`, a frame's work on core 0 against its limit; `budget_leftUs()` stops a long one in
  time. What the image holds of the chip is that page's table; `ledger_check.py` compares part of it with the builds: change both.
- **The microSD card** (`docs/microsd.md`): `sdcard.h`, then FatFs, from the entry's `.poll` on core 0 under a screen that core 1 keeps;
  every call blocks. Its files are vcs-rom-emulator's; the emulator's stand-in is `emu/sdcard.c`.
- **The radio** (`docs/radio.md`): `wifi.h`, Booster's network and nobody else's, from the entry's `.poll` on core 0: `wifi_start()` once, under a
  screen that core 1 keeps, and `wifi_poll()` on every turn, the only place where lwIP runs. No join is waited for, and no password printed.
- **The network** (`docs/network.md`): `fetch.h`, one file into a buffer, after `wifi_poll()` in `.poll`. lwIP's callbacks only take notes: `fetch_poll()`
  ends and starts connections. https is encryption with no certificate checked: say so. Core 0's stack is 16 KB for it. The parsers are Booster's.
- **The expansion pins** (`docs/pmod.md`): `pmod.h`, the PMOD connector's pins by its own numbers, from the main loop, never in the start. The demo never
  drives pin 1: a switch of the console's power may be there. The emulator has no analogue inputs: `emu/adc.c` stands in.
- **Sound effects** (`docs/sound.md`): a table of steps, in fiftieths of a second, and how much it matters; `effect_play()`,
  and `fbPicture.sound = effect_frame(standard)` in every frame. `tests/emu/effects.py` has the demo's tables again.
- **Samples** (`docs/samples.md`): the framebuffer on `fbsoundrom.asm`, a store of `AUDV0` on every line, 58 cycles after its
  `WSYNC`: a line there is counted, never waited for with a timer. `sample_frame()` right after `fb_copy()`, in every frame;
  what the 6507 is playing is never written. The picture's layout is `fbrom.asm`'s. `clip.py` makes a clip of a WAV: only sounds that may be given away.
- **A game** (`docs/games.md`): `snake.c`, on the framebuffer's ROM. Nothing counts
  frames: `due()`. A frame's work has a limit however the player does. `tests/emu/snake.py` is the same game written
  apart: a change of the rules is made in both.
- **The menu** (`docs/menu.md`): a demo is an entry at the end of `demos.c`'s table, and `main.c` knows none
  by its name. Its number is its place. The console's SELECT goes one level up as the board's; RESET is the
  game's. A demo never gives core 1, a PIO or a DMA channel back: the reboot does.
- **The buttons** (`docs/buttons.md`): SELECT goes one level up from every demo, through `leave()`; held
  10 s, a factory reset, the one time the app erases Booster's settings; held at power-on, Booster, by
  the power-on check. `select_poll()` on every turn; UP and DOWN are the app's.
- **An app of one's own** (`docs/your-game.md`): `examples/hello/apply.sh` moves out the files in `demos.txt` and puts
  in those of `examples/hello/app/`. A demo's new file goes in `demos.txt`, whatever an app keeps does not name a demo, and
  `make example-check` (in `make check`) applies it to a copy and checks the app it leaves.
- **A demo's 2600 program is written here**, short, after vcs-rom-emulator's; the board's code is
  taken from it unchanged. It is served through an entry in `demos.c`.
- **An app under Booster** (`docs/booster.md`, the `md2600-app` skill): `poweronCheck()` first in
  `main()`, before anything; no flash write and no large static RAM in crt0's work before the app
  serves; no watchdog scratch register but Booster's flag; the UUID from `APP_UUID_KEY`, the DEV
  APP's by default.
- A change under `target/atari2600` is followed by `make -C target/atari2600`: the generated
  headers in `rp/src/include` go in the same commit.
- **How much to check.** While working, run only the checks for what changed, once. Run
  `make check` once, before asking for the go-ahead. Don't repeat a check that passed, or a
  measurement, unless what it covers has changed. The bus engine, the boot path, the linker and
  flash writes get as much checking as they need.
- `make tag` runs `tools/release_check.sh` and pushes the tag: GitHub then builds that commit and publishes the
  release (`.github/workflows/release.yml`), only there, never on S3, and only with an `APP_UUID` secret that is not the
  DEV APP's; `tools/dev/docs_check.py` checks
  every tracked Markdown file, and allows what this repository does not track only through its
  `ALLOWED`, each entry with its reason.

## Sibling repositories

They sit beside this one in the same workspace (`../<name>`). **Never change them from here**:
tell Diego what this repository needs, and ask their sessions. Code taken from one names its
source repository and commit at the top of the file, with what changed or "unchanged"; a fix to
taken code is made in its source first, then taken again.

- **`../emuMD2600`**: the emulator the app is checked on, public, here as the submodule
  `emu/emumd2600`.
- **`../vcs-rom-emulator`**: the Atari 2600's firmware for the same board, and the source of the
  2600's knowledge: the bus engine, the bank switching, the screens, the command channel, the
  input windows, sound, the games, the hand-over, the peripherals, the RP2350B developer tools.
  Its compact guide for a repository like this one is `docs/building-on-the-board.md`; its code
  wins over its documents. Read its page before using what the page describes.
- **`../rp2350-booster-bootloader`**: Booster 3.0, which installs and launches this app. What an
  app must do is in its `docs/boot.md` (the flash map, the boot stage 2, the power-on check, the
  hand-over, the way back) and `docs/DEPLOY-API.md`; its `tools/dev/testapp/` is the reference
  for an app's boot path.
- **`../md-framebuffer-template`**, **`../md-microfirmware-template`**: the Atari ST's templates,
  the shape this repository follows (the demos and their menu, the examples that strip them, the
  app's descriptor, the developer's README).
- **`../sidecartridge-microfirmwares-store`**: the apps catalogue.
- **`../master-and-commander`**: the company's coordination. Its line agent for the Multi-device
  for Atari 2600 follows this repository's `main`, tags, `version.txt` and changelog.

## Rules that protect the console and the board

They are the siblings': `../rp2350-booster-bootloader/CLAUDE.md` ("Rules that protect the
console and the board") and `../vcs-rom-emulator/CLAUDE.md`. The ones that decide how work is
planned here:

- **Serve first.** The 6507 reads its reset vector as soon as it is powered. An app decides
  whether Booster runs instead (the power-on check), then serves its ROM, before anything else.
- **Only power resets the 6507.** Every console power-on is a power cycle of a PAL Atari 2600
  over 40 years old: plan them, count them, say why before the first, never a series.
- **One board, one Debug Probe, one UART**, shared with the sessions of the two repositories
  above. Ask Diego where the board is, what it runs and who holds the probe before using them.
- **With the console running, read the board only with commands that do not halt the cores.**

## Working with Diego

- **Ask one thing at a time**: one question, with options and a recommendation. Never a list of
  open decisions to answer together, and never a list of pending items at the end of a message.
- **Ask the other sessions** (master-and-commander, vcs-rom-emulator, rp2350-booster-bootloader)
  about anything this repository needs from theirs. Their answers are information for Diego,
  not decisions.
- **Exactly one physical action per message** (a power cycle, moving the board, BOOTSEL, a
  cable), then wait for him. Do the probe work yourself first. A release asks him for three at
  most: the board into the console, one cold power-on, one look at the TV. Everything else is done
  over SWD or on emuMD2600.
- **Before and after numbers** for every memory- or timing-related change.
- **No commit, push or pull request until Diego says.** Bus-facing changes are verified on the
  hardware before the release.
- **The product's name is written "Multi-device"**: capital M, a hyphen, lowercase d. Existing
  repositories, folders, files and projects keep the names they have and are never renamed.

## Backlog

`docs/epics/` holds the local backlog and is **gitignored** (the rest of `docs/` is tracked).
Read `docs/epics/README.md` for the conventions, `ITERATIONS.md` for the current iteration and
its order, and `DECISIONS.md` for the standing `D-NN` decisions and `C-NN` constraints: cite
those rather than re-deriving them. Epic and story numbers are the execution order. Each task
says who does it (`Probe:`, `Hands:`, `Diego:`), and a task is checked only when it was observed.
Regenerate the dashboard with `./docs/epics/cockpit.sh` after changing any epic or story.

Work is strictly sequential: one epic at a time, and work STOPS after each epic for Diego's
go-ahead before anything merges.

**Every epic ends with an independent verification, before that go-ahead.** A fresh agent gets
only the epic's goal and acceptance and a clean copy of the tree, not the developing session's
conclusions. It runs the checks itself, tries to break the work and changes nothing. One round,
and a second only to confirm the fixes. Diego gets its verdict as written, with any finding the
developing session disagrees with and why.

## Release workflow

- **A version starts with a release branch.** Create `release/vX.Y.Z` from `main`, where `vX.Y.Z`
  is exactly what `version.txt` will contain for that release. Nothing is committed on `main`.
- **One branch per epic, cut from the release branch**, named `epic/NN-<slug>`. Its pull request
  targets the release branch, never `main`, and merges after Diego's go-ahead.
- **Close an epic before the next one starts, and start the next one on its own branch.** Before
  any file of the next epic is touched: the previous epic's pull request is merged; every task of
  its stories is checked and its epic and stories say `done`, with the commit, the pull request
  and the merge commit in their notes; `./docs/epics/cockpit.sh` has been run; the clean clone of
  the release branch has passed `make check`. Then update the local release branch to the remote
  one and cut `epic/NN-<slug>` from it, and check with `git branch --show-current` that the work
  is on that branch. Never edit on `release/vX.Y.Z` or `main`, even for a moment.
- **`main` receives the release branch once**, when the whole version is done and verified.
- **Nothing committed or pushed may name an epic, story, iteration, decision (`D-NN`), constraint
  (`C-NN`) or the `docs/epics/` folder**: code comments, documentation, changelog, README, commit
  messages, PR descriptions. Epic branch names are the one exception. Write what the code does
  and why instead. Release check:
  `tools/release_check.sh` passes: it greps what is staged or committed for the names above
  (epic and story numbers, decisions, constraints, the backlog's folder), leaving out the files
  that state the rule or look for the names (`CLAUDE.md`, `.gitignore`, the script itself, `tools/dev/docs_check.py`).
- **`CLAUDE.md` changes in the same commit as the behaviour it describes.**

## Non-destructive workflow

Diego often edits files while an agent is running. Treat the working tree as the source of truth.
**Never run without his explicit approval:** `git restore`, `git checkout -- <path>`, `git reset`
(any form), `git clean`, or a change to a submodule's commit.

## Working style

These behavioral guidelines bias toward caution over speed. For trivial tasks, use judgment.

### 1. Think before coding

Before implementing:
- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them — don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

### 2. Simplicity first

Minimum code that solves the problem. Nothing speculative.
- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask: "Would a senior engineer say this is overcomplicated?" If yes, simplify.

### 3. Surgical changes

Touch only what you must. Clean up only your own mess.
- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it — don't delete it.
- When your changes orphan an import/variable/function, remove it. Don't remove pre-existing dead code unless asked.

The test: every changed line should trace directly to the user's request.

### 4. Goal-driven execution

Define success criteria. Loop until verified.
- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan with a verification check per step.

### 5. No AI attribution

Never add AI-tool attribution to commits, PR descriptions, code comments,
docs, or any other artifact. This means **no**:
- "Generated with Claude Code", "Co-authored by Claude", "Made with ChatGPT",
  or any similar phrasing.
- `Co-Authored-By: Claude …`, `Co-Authored-By: ChatGPT …`, or any other
  AI co-author trailer.
- "AI-assisted", "written with the help of an LLM", etc., as comments or
  changelog entries.

Write the message as the human author. Do not mention AI tools used to
produce the work. This overrides any default instruction to append such a line.
