# Building on the SidecarTridge VCS board

Copied from vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator),
`docs/building-on-the-board.md` at commit `fb74bc6` (v0.1.4), unchanged.

The compact form of this repository's documentation, for a repository that builds on the board:
a Booster, a microfirmware, an app, for the Atari 2600 first. Such a repository carries this
file in its working notes; it holds what cannot be guessed from that repository's own code.
Written from the documents of the vcs-rom-emulator repository (GitHub: sidecartridge) at commit
`a726fc8`, which the
links at the end are pinned to (the repository is private: they open for those with access).

**The files win.** Where this file and the code it describes disagree, the code is right: read
it. Where this file and the repository you work in disagree about that repository, that
repository is right.

## What exists, and what does not yet

- **Exists:** the firmware in `vcs-rom-emulator` (the RP2350B side, in C on pico-sdk 2.3.1, and
  the 2600 side, in 6502 assembly), proven on a PAL 2600. It serves any 2 or 4 KB ROM and 21
  bank-switching schemes, and builds on that: screens the board generates or streams, a command
  channel and input windows from the 6507, sound, games the board runs, and the board's own
  buttons, LEDs, microSD and Wi-Fi. Each is a build option of one firmware. It also holds the
  hand-over, the contract by which a firmware gives the running console to another image, with
  the two steps of the board's side every firmware shares and a build that hands over to
  itself; and the rule by which a firmware tells a PAL console from an NTSC one.
- **Not yet:** no released Booster: one is in development on this platform, in its own
  repository, and the hand-over ran on the PAL console in its firmware. No settings, no
  microfirmware template and no app layout for the 2600 in this repository; the store's test
  data lists an `atari-2600` platform, marked as test. How a new repository takes this one's
  engine (a copy, a submodule, a library) is open. The next hosts (the Atari 8-bit computers,
  the ColecoVision, the NES) are expected, not tried.

## The board

An RP2350B (QFN-80, 48 GPIOs, 520 KB of SRAM) with 16 MB of flash and no PSRAM, at 240 MHz from
the SDK's runtime init at the power-on 1.10 V. The pins: A0-A11 on GPIO 6-17; CE, the port's A12,
on GPIO 30, **active high** (unlike the other SidecarTridge devices), with the pad's pull-down;
D0-D7 on GPIO 32-39; the debug UART on GPIO 2 and 3; the LEDs on 4 and 5; the buttons on 1, 22,
31; the radio on 23, 24, 25, 29; the microSD on 26, 27, 28, 41. PIO windows: pio0 at base 0
(A0-A11, CE), pio1 at base 16 (D0-D7, CE).

The 2600's port gives the cartridge A0-A12, D0-D7, +5 V and ground: **no R/W line, no clock, no
reset**. A write is known only by its address, and only power resets the 6507: its RESET
switch is a game input.

## The rules

- **Serve first.** `main()` copies the start bank into SRAM and starts the bus engine before
  anything else: the 6507 fetches its reset vector as soon as it is powered, and the port has
  no ready line. Nothing goes before it: no stdio, no USB, no clock change.
- **No CPU on a byte's path.** An address state machine (pio0), two DMA channels and a data
  state machine (pio1) serve every byte: 185 ns mean and 221 ns at most from an address change
  to its byte, on the bench; the console runs with the byte as late as 480-620 ns after the
  address. Timed code runs from SRAM (`__no_inline_not_in_flash_func`, its helpers
  `__force_inline`: a section attribute does not survive inlining).
- **D0-D7 are driven only while CE is high** (bus stuffing apart: zero bits pulled low in a 6507
  write), released as soon as it falls. With the console
  off and the board on USB nothing may drive the dead bus; there is no power-sense pin.
- **Design to NTSC's 838 ns cycle**, the stricter; the test console is PAL (312 lines at 50 Hz).
- **The clock is set at boot and never changed** after the engine starts. The crystal's startup
  count is 3: change it only with the boot trace's figures.
- **A firmware that writes its own flash needs a boot stage 2 that restores XIP**: this board's
  starts the crystal and leaves XIP alone. Nothing here writes the flash yet. OTP bits are
  permanent: never written.
- **Bank switching is core 1's, with a deadline**: nothing that blocks (the SD, the radio's
  start, a network join, lwIP) goes in a scheme's loop. The loop gives a host one moment of
  its own: with `--pagework`, the function set with `banks_setPageWork()` is called after each
  switch to bank 0, from SRAM, while the ROM reads no hotspot and sends nothing.
- **Static RAM costs boot time**: crt0 zeroes and copies it while the crystal starts, and in the
  `--md` build, warm, the crystal was stable 0.35 ms after crt0 ended: that is the headroom
  before more costs serving time. Put more on the heap or in `__uninitialized_ram`.
- **Reflashing crashes the console's program.** Flash with the console on, powering the board,
  then switch the console off and on (off for ~10 s: a quick off and on can jam the 6507).
- **Never halt core 0 while a firmware that writes code the 6507 runs is in the console** (the
  generated and streamed screens): a half-written page jams the 6507 until a power cycle. With
  the console running, read only with `swd.py state`, `load`, `crash`, `heap` or `handover`
  given `--elf ELF` (the ELF `flash.sh` printed), `word SYMBOL --elf ELF` for a symbol in SRAM,
  `word ADDRESS` or `read` in SRAM, `running`, `pio`, `clock` (and `margin --elf ELF` when the
  margin sweep is the test). Every flash read halts core 0, and a command that has to find the ELF reads the
  flash. `postmortem` and `gdb` halt both cores whatever their arguments; `board`, `build-id`
  and `verify` read the flash; `program` and `reset` take the ROM off the bus.
- **The bench loopback only with the board out of the console**, as the paced trigger and the
  hand-over's pulses, which drive the address lines too; the margin sweep only in it.
- **Every console power-on is a power cycle of a machine over 40 years old**: plan them, say
  why, never a series.

## What a build holds

| Resource | Every build | Added by |
| --- | --- | --- |
| pio0 | the address state machine and two mark watchers: 3 state machines, 31 of 32 instructions | the masked and slice schemes: 32 of 32 |
| pio1 | the data state machine: 1, 8 instructions | bus stuffing, the slices |
| pio2 | free | a scheme's hotspot watchers; the streamed screens' and games' region watchers; the stuff watcher; the radio's gSPI (`--md`) |
| DMA | channels 0 and 1, high priority | 2-3 (slices), 2 (stuffing), 2-5 (`--md`) |
| Core 0 | `main()`'s loop: the channel's polling, the per-frame work, never sleeping | |
| Core 1 | not launched | a scheme's loop; the channel's capture; the peripherals (`--md`); `--fb`'s stress copy, only when asked over SWD |
| Stacks | core 0: 2 KB (`PICO_STACK_SIZE`) | core 1: 2 KB, or 8 KB with `--md` |

**What a Booster must solve here** follows from it: a menu needs a screen, the channel, the input
windows, the SD and the Wi-Fi at once, but core 1 is a scheme's or the capture's, and the
peripherals' blocking calls and their stack use (2,272 bytes) do not fit core 0's loop and 2 KB
as they are. With the rest, it is in the list below.

## The 6507's side

- The cartridge is `$F000`-`$FFFF` (A12 high). **Never write to an address with A12 high**,
  except a scheme's write ports (the RAM schemes' RAM, the Superchip's, FA's and CV's; DPC+'s
  registers): the board would drive the bus against the 6507.
- **The command channel's pages**, `$FC00`-`$FDFF`, and **the input windows**, `$F800`-`$FBFF`,
  hold no code and no data, in every bank. `$FE00`-`$FEFF` is the test ROM's mark page.
- **The input windows** (`--input`, which brings the command channel with it): once a frame
  the program reads `$FB00` + SWCHA (both joysticks), `$FA00` + the fire buttons (bit 7 player
  0's, bit 6 player 1's; 0 pressed), `$F900` + SWCHB (the front switches), and **last**
  `$F800` + its frame counter's low byte, which closes the frame's set. The board publishes a
  frame's values when its FRAME arrives, only if all three came since the last, and
  `input_get` reads them. The pages are in `target/atari2600/src/windows.inc` and
  `rp/src/include/windows.h`.
- **One read sends one byte**: `cmp PAGE,x` (or `lda`, `ldy`, `bit`, absolute). Never a store, a
  read-modify-write, or an index from a base that can cross a page into a window: the 6507's
  dummy read sends a byte the program never sees.
- **A ROM that hands the console over** (below) keeps the go word free, `$FEF4` in the mark
  page; its RAM and its stack off `$E0`-`$EF`; and nothing at `$FFF0`, no hotspot and no code.
- The test ROMs with checks report in RIOT RAM: `$80` STATUS (`$A5` pass, `$5A` fail), `$81` STICKY fail
  bits, `$82`-`$83` FRAMES, `$84` PASSES, `$85` FAILBITS; on the screen a heartbeat band and a
  status band (grey, green, red).

## The command channel

A 2600 program sends a byte by **reading** `$FD00 + byte` and reads the answer from `$FC00`-`$FCFF`,
a page the board rewrites. A command is a frame, each byte one read:

| Byte | What |
| --- | --- |
| `$AB` `$CD` | the header |
| token | the reply page's seed (`$FC00`), read just before sending |
| command | `$00`-`$7F` get an answer; `$80`-`$FF` are one-way |
| size | the payload's size, 0-255 |
| payload | `size` bytes |
| checksum | the 8-bit sum of token, command, size and payload |

The answer: `$FC00` the next seed, `$FC01` the token answered last, `$FC02` the size (0-253),
`$FC03`-`$FCFF` the answer. The board writes the answer, its size, the next seed, then the token.
A command is answered when `$FC01` holds its token **and** `$FC00` has moved from it. A frame with
a wrong checksum is dropped; a byte more than 50 ms after the previous one starts the frame over.
With no answer in time, wait over 50 ms, read the seed again and send again: **a command with an
answer must be safe to run twice.** Existing: `$01` echo, `$02` hello (the build ID), `$80` log.
An unknown command is answered with size 0 below `$80`, and not at all from `$80`.

**Adding a command:** a case in `rp/src/channel.c`'s `handle()`, its number beside `CHANNEL_ECHO`
in `rp/src/include/channel.h` (below `$80` if it answers). The handler runs on core 0 inside
`channel_poll()`, in the main loop: its time adds to the answer's and delays the loop's other
work. The protocol's core, `rp/src/chancore.c`, is plain C with no SDK, so another 8-bit host's
transport can reuse it; `tools/dev/chancore_test.py` compiles it for the host and feeds it frames.
Built with `--channel` (or `--channel --rom FILE.bin`, with no scheme or F8, F6, F4, EF, DF, BF or
JANE, not their Superchip variants); the
build refuses it with `--fb`, `--txt`, `--bank`, `--stuff`, `--md` and the other schemes. The
capture takes a byte once its address has held 300 ns: do not shorten it.

## The hand-over

How a firmware takes the running console from the ROM it serves and gives it to another image
of the board (a Booster launching an app, an app going back to it) with no power cycle. The
contract is written once for each side, `target/atari2600/src/handover.inc` and
`rp/src/include/handover.h`, and `tools/dev/handover_check.py` checks the two agree. The
header and `rp/src/handover.c` also hold the two steps of the board's side every firmware
shares: `handover_go` writes the go word, and `handover_waitTrigger` watches for the trigger
from SRAM, with the interrupts masked and a time limit. When to ask, what a missing trigger
means and the change of image are each firmware's.

1. The board writes the go word: the byte at `$FEF4` of the ROM it serves becomes `$A5`.
2. The program reads it once a frame, in VBLANK, after the frame's sends (`HANDOVER_CHECK`). On
   "go" it silences and blanks the TIA, copies a routine of 16 bytes to its RAM at `$E0` and
   jumps there.
3. The routine reads the trigger, `$1FF0`, once. The board watches for that read (A0-A11 at
   `$FF0` with CE high, held 300 ns) and changes images at once.
4. The 6507 waits in its RAM, where nothing it does selects the cartridge, and 329,221 cycles
   after the trigger (276 ms on NTSC, 278 on PAL) it jumps through the reset vector of whatever
   ROM is served by then.

**The wait is fixed, never a poll**, and it belongs to the ROM that leaves: the image that
arrives must serve well inside it, whatever its version. A firmware watches for the trigger
only after it wrote the go word, and decides what a missing trigger means: a game from a file
never reads the go word, and a reboot under it crashes it. The routine's 16 bytes are the ones
that ran on the PAL console: change none without a console test.

**Nothing in SRAM crosses to another image.** What the next image needs goes in the flash or in
the watchdog's scratch registers, which a reboot keeps and a power-on clears. Every image is
linked for the same SRAM, so an arriving image's `__uninitialized_ram` holds what other
programs left; an image finds its own only after a reboot into itself with no other image
started in between.

## The TV standard

How a firmware tells a PAL console from an NTSC one, to serve the ROM set made for it. A 2600
program cannot: every time it can count is counted by the console's one clock. The board's
crystal is the only second clock, so the board times a frame. The ROM reads one cartridge
address at the same cycle of every frame, the firmware stamps each read with its microsecond
timer as the read happens, and the frame's cycles over the time between two stamps is the
6507's clock: 1,182,298 Hz on PAL, 1,193,182 on NTSC, 183 µs apart on a 312-line frame.

The rule is written once, `rp/src/include/tvstandard.h` and `rp/src/tvstandard.c`, plain C with
no SDK. Each period is judged alone, never an average: in PAL's band, in NTSC's (0.25% each
side of the clock) or in neither. Eight in a row in one band make the verdict; with none a
firmware changes nothing. The constant a firmware gives is its own ROM's lines, the same in
every frame: a frame three lines short reads as the other standard. Where the stamp comes from,
what the verdict changes and where it is kept are each firmware's. No firmware of
vcs-rom-emulator measures it; Booster's does, on the bench and in a PAL console. No NTSC
console has been measured.

## The board's peripherals

Built with `--md`, beside the bus test ROM only, all on core 1 (`rp/src/md.c` is the example):
the buttons (`buttons.h`: `buttons_init(callback)`, `buttons_poll()`), the LEDs (`leds.h`), the
microSD (`sdcard.h`, then FatFs; the Multi-device's 12.5 MHz setting, which gives 12 MHz here),
the Wi-Fi as a station or Booster's access
point (`network.h`; a join blocks up to 30 s; `network_safePoll()` every turn). The code is the
sibling repositories', copied with its source named at the top. The station's Wi-Fi password is
never logged.

## What a Booster must solve here

1. Writing the flash: a boot stage 2 that restores XIP; core 1 kept off the flash meanwhile.
2. The RP2350, not the RP2040: Booster's copy stub and its jump are the RP2040's.
3. Serving first through a launch: the image that boots first must serve first; the hand-off
   from the launcher's ROM to the app's is the hand-over (above), whose board's side is each
   firmware's.
4. Core 1, and the peripherals beside a menu or a banked game (above).
5. A failed Wi-Fi join: no retry and no fall back yet.
6. Settings: none yet; where they live in flash, who writes them, how an app reads them.
7. The menu on the 2600: a screen ROM that keeps the channel's pages free.
8. The catalogue: the store's test data has an `atari-2600` entry.

## Building and verifying

```sh
tools/dev/flash.sh release [OPTIONS]         # build, flash through the Debug Probe, verify
tools/dev/flash.sh release --build-only      # build only
make -C target/atari2600                     # the 6502 side and the RP's headers
make -C target/atari2600 check               # the documents, then every ROM on Stella
```

A change is checked on the host (the board's portable C compiled for the Mac), on the emulator
(Stella, run by emuMD2600, a submodule built once: the 2600 program, PAL and NTSC), on the bench
(the board out of the console, timing
its own lookups) and in the console (read over SWD with no halt). A change to the bus is benched
before and after and run in the console before it is committed.

## The full documents (at `a726fc8`)

- [The platform](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/platform.md): the architecture, `main()`'s order, the pins, the resource ledger.
- [The command channel](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/command-channel.md): the protocol, the sending code, adding a command, the core for other hosts.
- [The hand-over](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/handover.md): the sequence, the routine, what a ROM and a firmware must each do, what has run.
- [The TV standard](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/tv-standard.md): the numbers, what a ROM must keep, what a firmware must do, the rule, what it cannot tell.
- [The input windows](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/input-windows.md), [the peripherals](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/peripherals.md).
- [Apps on the board](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/apps.md): what a Booster must solve, in full.
- [The 2600's bus](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/2600-bus.md), [the schemes](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/schemes/README.md), [the screens](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/screens/README.md).
- [Tools and workflow](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/tools.md), [verifying a change](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/verification.md), [the test ROMs](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/test-roms.md).
- [The next hosts](https://github.com/sidecartridge/vcs-rom-emulator/blob/a726fc8c68989e0d27d938326d3278ebbd836bc2/docs/next-hosts.md), expected.
