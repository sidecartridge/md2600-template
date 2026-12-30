# Developer tools

Host-side tools for working on this firmware with the hardware attached: the SidecarTridge
Multi-device for Atari 2600 (an RP2350B), with a Raspberry Pi Debug Probe wired to its SWD pins
and its debug UART. They build, flash and check the board, read its state while it runs, and
drive GDB, so a change is judged on the hardware in one command. The Python tools use the
standard library only.

## Where these tools come from

Taken from the two firmwares for the same board, so a fix travels with a plain diff: made in the
source first, then taken again. Each file names its source and commit at its top, with what was
changed or "unchanged".

| File | Source | Commit | Changed here |
| --- | --- | --- | --- |
| `swd.py` | vcs-rom-emulator `tools/dev/` | `ec99bee` | the app is `rp`; Booster known at its flash origin; `bootsel` added from rp2350-booster-bootloader at `417a118` |
| `console.py` | vcs-rom-emulator `tools/dev/` | `154da13` | the boot banner |
| `harnesslib.py` | vcs-rom-emulator `tools/dev/` | `e8574f6` | the boot banner |
| `tools_harness.py`, `boot_harness.py` | vcs-rom-emulator `tools/dev/` | `e8574f6` | the app's name and the boot banner |
| `stackdepth.py` | vcs-rom-emulator `tools/dev/` | `e8574f6` | a depth is kept only for a function in no cycle of calls, the calls are walked in sorted order, and the largest size counts for a function compiled twice |
| `gdb/vcsrom.gdb` | vcs-rom-emulator `tools/dev/` | `e8574f6` | unchanged |
| `tidy.sh` | vcs-rom-emulator `tools/dev/` | `e8574f6` | leaves out Booster's settings library; the board's size of an enum |
| `measure_builds.sh` | vcs-rom-emulator `tools/dev/` | `e8574f6` | measures `rp.elf` |
| `emu_check.py` | vcs-rom-emulator `tools/dev/` | `3ad0d6d` | unchanged |
| `boottrace.py` | vcs-rom-emulator `tools/dev/` | `154da13` | unchanged |
| `handover_check.py` | vcs-rom-emulator `tools/dev/` | `3ad0d6d` | unchanged (`agree` in `make check` with `rp/src/include/handover.h`) |
| `docs_check.py` | vcs-rom-emulator `tools/dev/` | `e8574f6` | this repository's address and its own `ALLOWED`; the documents taken whole from a sibling checked for planning names and links only; `CLAUDE.md` not checked for planning names |
| `flash.sh` | rp2350-booster-bootloader `tools/dev/` | `30b38b0` | builds `rp/src`, with vcs-rom-emulator's MinSizeRel for release and its environment |
| `../../cmake/build_id.cmake` | vcs-rom-emulator `cmake/` | `e8574f6` | only the `+debug` suffix |
| `../release_check.sh` | md-testrom `tools/` | `e7e0210` | the planning names this repository's `CLAUDE.md` lists |
| `chancore_test.py` | vcs-rom-emulator `tools/dev/` | `b2e657c` | unchanged |
| `input_check.py` | vcs-rom-emulator `tools/dev/` | `3ad0d6d` | unchanged |
| `windows_check.py` | vcs-rom-emulator `tools/dev/` | `3ad0d6d` | compares the channel's pages with `capturerom.asm`'s |
| `markpage_check.py`, `channel_check.py`, `banks_check.py` | written here, on `emu_check.py`'s run of Stella | | |
| `sram_check.py`, `example_check.sh` | written here | | |
| `txt_check.py`, `fb_check.py` | vcs-rom-emulator `tools/dev/` | `fb74bc6` | unchanged |
| `fbconv_test.py` | vcs-rom-emulator `tools/dev/` | `644535f` | unchanged |
| `txtgen_test.py`, `bmpcode_test.py` | vcs-rom-emulator `tools/dev/` | `40a5401` | unchanged |
| `picture.py`, `bitmap_check.py` | this repository, after vcs-rom-emulator's photo tool and its bitmap's check | `da539e3` | PNGs of every kind with no Mac's tool, PAL and NTSC, a header; every pixel by its colour |
| `clip.py`, `sample_check.py` | this repository, after vcs-rom-emulator's converter and its samples' check | `40a5401` | WAVs of every kind with no Mac's tool, a header; the cycles between two samples |
| `../uf2_check.py` | written here, from rp2350-booster-bootloader's account of its copy into the app slot | | |
| `../../build.sh`, `../../desc/app.json` | md-framebuffer-template | `35c7ef0` | the shape: its arguments, `dist/`, the MD5, the descriptor's placeholders |
| `testserver.py` | rp2350-booster-bootloader `tools/dev/` | `4746234` | unchanged; `tests/emu/netserver.py` adds more ways to answer |
| `make deploy` (`../../Makefile`) | rp2350-booster-bootloader `docs/DEPLOY-API.md` | `8918a56` | the DEV APP's build in `dist/` |
| `../../tests/host/` (`Makefile`, `test.h`) | rp2350-booster-bootloader `tests/host/` | `417a118` | the firmware is `rp/src`; the Python tests' rule from md-console |
| `../../target/atari2600/` (`Makefile`, `firmware.py`, `src/handrom.asm`, `src/handover.inc`) | vcs-rom-emulator `target/atari2600/` | `e8574f6` | the Makefile holds the hand-over test ROM and the demos', which are written here |
| `../../target/atari2600/` (`txttool.py`, `txtfont.py`, `fbtool.py`, `ref/`) | vcs-rom-emulator `target/atari2600/` | `fb74bc6` | unchanged |
| `../../.clang-format`, `../../.clang-tidy`, `../../.clangd` | vcs-rom-emulator | `e8574f6` | unchanged |
| `../../.github/workflows/build.yml` | rp2350-booster-bootloader | `9076077` | builds with `flash.sh` |
| `../../.github/workflows/release.yml` | md-framebuffer-template | `35c7ef0` | the board, the toolkit, the changelog's section; an `APP_UUID` of the app's own or no release; no S3 |
| `../../mdfw.ini`, `../../emu/mdfw_app.c`, `../../tests/emu/common.py`, `../../tests/emu/app_test.py` | emuMD2600's hello example and its test of this app | `v1.0.0` | started from them: this app's sources, more checks |

The firmware keeps the names these tools read (`vcsromHeartbeat`, `vcsromMainUs`,
`vcsromLive`, `vcsromReadyUs`, the first addresses and the marks), so the tools stay as their
source wrote them. `swd.py`'s `trigger` needs [the banks' demo](../../docs/bank-switching.md) served.

## Wiring

| Debug Probe | Board |
| --- | --- |
| D (SWD): SC, SD, GND | SWCLK, SWDIO, GND |
| U (UART): RX | GPIO 2 (UART0 TX) |
| U (UART): TX | GPIO 3 (UART0 RX) |

The board is shared with other work: ask who holds it, where it is (on the bench or in the
console) and what it runs before using the probe or the UART.

## Environment

- The Arm GNU Toolchain on `PATH` (`arm-none-eabi-gcc` 14.2.Rel1 and its `-size`, `-nm`,
  `-objcopy`, `-objdump`, `-addr2line`), CMake 3.26 or later, git.
- OpenOCD with RP2350 support (Raspberry Pi's fork): `$OPENOCD`, `openocd` on `PATH`, or
  `../pico/openocd/src/openocd`; `$PICO_OPENOCD_PATH` points at its `tcl` scripts.
- GDB for `postmortem` and `gdb`: `$ARM_GDB_PATH/bin/arm-none-eabi-gdb`, else
  `arm-none-eabi-gdb` on `PATH`.
- Python 3.10 or later as `python3`.
- `picotool` for `flash.sh --picotool`; `clang-tidy` (or Homebrew's `llvm`) for `tidy.sh`.
- For the 2600 programs: Docker and the Atari 2600 toolkit's `vcs2600`, with its image
  atari2600-toolkit-docker at version 1.0.0 (`target/atari2600/Makefile` pins it through
  `VCS2600_IMAGE_TAG`); a host C compiler, `cc`.
- For the 2600 programs' checks and the app's: emuMD2600, its submodule, `emu/emumd2600`, what
  [its README](https://github.com/sidecartridge/emuMD2600/blob/v1.3.1/README.md#1-install-what-it-needs)
  installs (on a Mac, `brew install sdl2 libpng pkg-config`), and its Stella, built once for the
  computer in some minutes: `emu/emumd2600/tools/mdfw stella`.

## Firmware support these tools rely on

- Every build carries its build ID in flash as the `release_build_id` string
  (`cmake/build_id.cmake`): `<sha7>`, or `<sha7>-dirty.<diff7>` when `rp/` or `cmake/` have
  uncommitted or untracked changes, and `+debug` for a debug build.
- Debug builds run the console at 921,600 baud and print a banner at every boot:
  `SidecarTridge Multi-device 2600 template. <version> (<date>). DEBUG mode. Build <build id>.`
  Release builds have no console.
- The ELF keeps its symbol table, so the tools find addresses by symbol. Symbols never reach the
  `.uf2`.
- `vcsromHeartbeat`, incremented by the main loop, tells over SWD that the firmware runs;
  `vcsromMainUs` is when `main()` began, in the timer's microseconds; `vcsromLive` and
  `vcsromReadyUs` whether and when the bus engine started; `vcsromFirstAddr[]`,
  `vcsromFrameMarks`, `vcsromFailMarks`, `vcsromFrameRate` what the console did;
  `vcsromBenchRequest`/`vcsromBench` and `vcsromPioClkdiv` drive the bench and the margin sweep.
- `VCSROM_BOOT_TRACE=1` or `2` builds in its own folder with `+boottrace` or `+boottrace2`: the
  boot's steps stamped and the crystal sampled, read by `boottrace.py ELF` with no halt.

## Rules

Every tool follows these; follow them too when driving the probe by hand.

- **Reset through the watchdog**, never with OpenOCD's `reset`: it restarts both cores together
  and leaves PIO and DMA stopped, as a power-on does.
- **No OpenOCD work area** except while writing flash: its default, 64 KB at `0x20010000`, can
  land on SRAM the firmware uses.
- **Quiesce before a flash write**: halting the cores does not stop PIO and DMA, which serve the
  cartridge bus once the firmware does. Flash with `swd.py program` (or `flash.sh`), never with
  OpenOCD's `program`.
- **One owner per probe and per UART.** Only one program can use the probe: close any other
  debug session first. Only `console.py watch` reads the UART; everything else reads its log.
- **Never read the flash over SWD while the firmware writes it.** `swd.py` reads the flash only
  with core 0 halted outside a flash operation, and releases it also when the read fails.
- **With the console running, read the board only with commands that do not halt the cores**
  (the table below).

## Build, flash and verify: `flash.sh`

```bash
tools/dev/flash.sh debug                 # build, flash through the probe, verify
tools/dev/flash.sh release --build-only  # build only
tools/dev/flash.sh release --picotool    # load with picotool: the board in BOOTSEL first
```

Builds out of tree, incrementally, in `tools/dev/builds/<type>`: release is MinSizeRel without
a console, debug is CMake Debug with the console. It builds against the `pico-sdk` submodule as
it is checked out and only warns when a submodule is not at its pinned tag. The ELF is kept as
`tools/dev/builds/elf/rp-<type>-<build id>.elf` for the commands that need symbols, and
`tools/dev/builds/<type>/compile_commands.json` serves `tidy.sh` and the editor (`.clangd`).

Then it flashes through the Debug Probe (`swd.py program`), or with `--picotool`, and checks over
SWD, without the firmware's help: the RP runs the build just flashed, the flash matches the ELF
byte for byte, and it carries the new build ID. On failure it exits 1 and prints the console
since the last boot. The firmware has no USB, so picotool cannot reboot it into BOOTSEL:
`swd.py bootsel` puts it there through the probe.

## The running board: `swd.py`

```bash
python3 tools/dev/swd.py board                  # package, what runs, its build ID, the cores
python3 tools/dev/swd.py running ELF [--timeout S]   # wait until the RP runs that build
python3 tools/dev/swd.py verify ELF             # the flash against the ELF, byte for byte
python3 tools/dev/swd.py build-id [ELF ...]     # the build ID in flash (no ELF: the cached ones)
python3 tools/dev/swd.py word vcsromHeartbeat   # one word, by symbol or address
python3 tools/dev/swd.py word SYM --elf ELF     # the symbol from ELF: no flash read, no halt
python3 tools/dev/swd.py read 0x20000000 4096 out.bin
python3 tools/dev/swd.py clock                  # clk_sys, core voltage, flash interface
python3 tools/dev/swd.py pio                    # the running state machines
python3 tools/dev/swd.py crash                  # why the RP last reset
python3 tools/dev/swd.py heap                   # newlib's heap
python3 tools/dev/swd.py stack --mark           # mark core 0's stack; later, with no --mark, how deep it went
python3 tools/dev/swd.py postmortem             # halt, backtraces and state, resume
python3 tools/dev/swd.py reset                  # watchdog-style reset
python3 tools/dev/swd.py bootsel                # reset into BOOTSEL, for picotool
python3 tools/dev/swd.py resume                 # release both cores after a debugger left them halted
python3 tools/dev/swd.py gdb --ex bt --ex vcs-state   # GDB commands in batch
python3 tools/dev/swd.py gdb                    # an interactive GDB session
python3 tools/dev/swd.py state --elf ELF        # served, since when, the first addresses, the marks
python3 tools/dev/swd.py bench --not-in-console # the bus engine's loopback test (board OUT of the console)
python3 tools/dev/swd.py margin                 # the live margin sweep, console running
python3 tools/dev/boottrace.py ELF              # a +boottrace build's steps and the crystal
python3 tools/dev/swd.py handover --ask --elf ELF   # hand the console over and reboot into vcsromNextChoice
python3 tools/dev/swd.py handover --not-in-console --pulse-ns 400   # the board reads the trigger itself (bench)
```

`bench` drives A0-A11 and CE itself and reads D0-D7 back: **only with the board out of the
console**, plugged in even switched off it would fight the 6507's address lines;
`--not-in-console` is required. `state` says whether the engine serves and since when, the
first addresses the console read after serving (`$FFFC`, `$FFFD` first: the ROM was in time),
and the ROM's frame and fail marks.

`program` takes several ELFs and writes them in one run: this app's, linked at `0x10000000`,
and Booster's, at `0x10800000`. Commands that need symbols use the cached ELF whose build ID the
RP carries, unless `--elf` is given; **always pass `--elf` once several builds are cached**.

### Which commands halt the cores

Every read of the flash halts core 0, waits until no flash operation is under way, reads and
resumes it. A command reads the flash to find the running build's ELF unless `--elf` names it,
once for each cached ELF it tries. **The ELF given is trusted**: nothing checks that `--elf`
names the running build.

| Command | Halts |
| --- | --- |
| `word SYMBOL --elf ELF` for a symbol in SRAM; `word ADDRESS` in SRAM or a register; `read` of SRAM | nothing |
| `state`, `crash`, `heap`, `stack` with `--elf ELF`; `running ELF`, `pio`, `clock`, `resume`; `console.py` | nothing |
| `word SYMBOL` without `--elf`; `state`, `crash`, `heap`, `stack` without `--elf`; `board`; `build-id` | core 0, once for each cached ELF tried |
| `word` or `read` of a flash address (`release_build_id` included) | core 0, for the read |
| `verify` | core 0, for the whole comparison |
| `postmortem`, `gdb` | core 0 to find the ELF (unless `--elf`), then both cores while they read or GDB holds them |
| `program`, `reset`, `bootsel` | the whole chip |
| `tools_harness.py`, `boot_harness.py` | both reset the RP: on the bench only |

## Debug console: `console.py`

```bash
python3 tools/dev/console.py watch          # leave running in a terminal
python3 tools/dev/console.py since-boot     # everything since the last banner
python3 tools/dev/console.py tail 100
python3 tools/dev/console.py grep 'heartbeat' --since-boot
python3 tools/dev/console.py wait 'Multi-device 2600 template' --timeout 10
```

`watch` captures the console to `tools/dev/logs/console.log`, a timestamp on every line, finds
the Debug Probe by its USB name (`--port` to choose another device), and reopens it when it
returns.

## Harnesses

```bash
python3 tools/dev/tools_harness.py [--flash debug] [--no-console]
python3 tools/dev/boot_harness.py --boots 20 [--flash release] [--no-console]
```

`tools_harness.py` runs every `swd.py` command against the running build and checks each.
`boot_harness.py` resets the RP N times and checks each boot (running, heartbeat moving, the
banner in a debug build). Both write a JSON report to `tools/dev/logs/`. Warm resets only, on
the bench.

## The 2600 programs on the emulator

```bash
make -C target/atari2600 check            # PAL
make -C target/atari2600 TV=NTSC check    # NTSC
```

Each 2600 program is assembled with DASM through `vcs2600`, written as the header the firmware
compiles (`rp/src/include/`, PAL), and run on emuMD2600's Stella with no window and no board: a pass or a fail, and
the builds that must fail fail for their own reason. `handover_check.py` runs the hand-over test
ROM (`stay` and `go`), `markpage_check.py` its use of [the mark page](../../docs/frame.md),
`channel_check.py` [what a ROM sends the board](../../docs/capture.md), `input_check.py`
[the inputs it sends](../../docs/input-windows.md), `windows_check.py` that both sides name the same
pages, `banks_check.py` [how it switches its banks](../../docs/bank-switching.md), `txtgen_test.py` and
`txt_check.py` [the text](../../docs/text.md), `fbconv_test.py` and `fb_check.py`
[the framebuffer](../../docs/framebuffer.md), `bmpcode_test.py` and `bitmap_check.py`
[the bitmap](../../docs/bitmap.md), whose pictures `picture.py` makes, `sample_check.py`
[the samples](../../docs/samples.md), whose clips `clip.py` makes;
`emu_check.py` is what they run Stella with.

## The app on emuMD2600

```bash
make emu-check                                 # its checks, for PAL and NTSC, with no window
emu/emumd2600/tools/mdfw run --tv pal          # build the app and see it in a window
emu/emumd2600/tools/mdfw run --tv ntsc --headless --frames 300 --screenshot last.png --report last.json
```

`mdfw.ini` says how the app's own C is built for the computer, and what is left out; `emu/` has
the stand-ins for what is left out. `tests/emu/app_test.py`, written with `common.py` beside it, runs it: what it serves in each
standard and from each setting, the hand-over into the app and back to Booster, the refusals to
start, the board's buttons, and the builds that must fail (`emu/always_pal.c`,
`emu/blocking_loop.c`, `emu/stray_byte.c`, `emu/crossing_index.c`, `emu/bare_reboot.c`,
`emu/written_hotspot.c`, `emu/slow_page_work.c`). A variable listed in `mdfw.ini` is in a
run's report, and a script sets it (`--script`), as `swd.py word NAME --set` does on the board. The
options, the scripts and the films are in
[emuMD2600's guide](https://github.com/sidecartridge/emuMD2600/blob/v1.3.1/docs/GUIDE.md). A run
says nothing about time ([what each level shows](../../docs/verification.md#the-levels)).

## Lint, measurements and the documents

```bash
tools/dev/tidy.sh [--build debug|release] [FILE ...]   # clang-tidy, after flash.sh --build-only
tools/dev/measure_builds.sh [OUT_DIR]                  # sizes, heap room, stack-usage builds
python3 tools/dev/stackdepth.py OUT_DIR/release roots main
make sram-check                                        # the timed code (SRAM_FUNCTIONS) in SRAM in both builds;
                                                       # SRAM_ONLY and SRAM_DATA not in flash
python3 tools/dev/ledger_check.py --elf ELF...          # docs/rp2350.md says what the builds hold (in make sram-check)
python3 tools/dev/docs_check.py [--self-test]          # the documents are true to the tree
make example-check                                     # examples/hello/apply.sh on a copy: the app it leaves, and --undo
tools/release_check.sh [TAG]                           # before a tag: nothing names the planning backlog
python3 tools/uf2_check.py APP.uf2                     # whether Booster takes the UF2 into the app slot
```

`tidy.sh` checks every `.c` file under `rp/src` that the build compiles with the repository's
`.clang-tidy`; it exits non-zero when anything is found. `make check` at the root runs every
check this computer can run.

## What Booster installs: `build.sh` and `make deploy`

```bash
./build.sh sidecartridge_vcs_16mb_rp2350b release 44444444-4444-4444-8444-444444444444
make deploy [DEVICE=<address>]                         # upload to Booster's developer API, launch
```

`build.sh <board> <release|debug> <app_uuid>` assembles the 2600 programs, builds the firmware
from an empty `build/<type>` with that UUID, checks the UF2 (`tools/uf2_check.py`) and leaves
`dist/<app_uuid>-<version>.uf2` with its descriptor `dist/<app_uuid>.json`; it stops when a
submodule is not at its pinned tag. `make deploy` uploads the DEV APP's build to Booster's
developer API and launches it ([the app under Booster](../../docs/booster.md)).
