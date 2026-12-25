# md2600-template

The template to make games and demos for the SidecarTridge **Multi-device for Atari 2600**, a cartridge with an
RP2350B. You write C: the board keeps the picture in its memory, and the console shows it, for PAL and NTSC. Booster,
the cartridge's own program, installs your app and starts it.

It has a demo of each thing an app does, behind a menu on the TV; the code of each, to call from your own; and an
emulator, so that nothing here needs the console until your game is ready for it.

## What you need

A Mac or Linux computer, Python 3.10 and what the emulator is built with, to make a game and play it on the
computer. To build it for the board, and to run every check: the Arm GNU Toolchain, CMake, and Docker with the Atari
2600 toolkit. The versions, and the rest: [the environment](tools/dev/README.md#environment).

## See it

```sh
git clone https://github.com/sidecartridge/md2600-template.git
cd md2600-template
git submodule update --init
git -C pico-sdk submodule update --init
emu/emumd2600/tools/mdfw stella          # the emulator, once: some minutes
emu/emumd2600/tools/mdfw run --tv pal    # the menu, in a window: the arrows and space
```

## Start your game

```sh
examples/hello/apply.sh
```

It takes the demos out and leaves a game of 130 lines in their place, with its checks. From there to the TV:
**[Making your game](docs/your-game.md)**.

## The tools you keep

| Tool | What it gives you | Its page |
| --- | --- | --- |
| `fb.h` | A picture of 40 cells by 113 rows, drawn in C, a new one every frame, with a sound | [The framebuffer](docs/framebuffer.md) |
| `text.h` | Twelve lines of text, which stay while the app is busy | [Text](docs/text.md) |
| `input.h` | The joysticks, the fire buttons and the console's switches | [The input windows](docs/input-windows.md) |
| `demos.h` | Many programs in one app, and the way from one to another | [The menu](docs/menu.md) |
| `commands.h` | Commands of your own from the 2600 to the board, and their answers | [The command channel](docs/command-channel.md) |
| `channel.h` | Bytes from the 2600 to the board | [The capture](docs/capture.md) |
| `banks.h` | 2600 programs larger than 4 KB | [Bank switching](docs/bank-switching.md) |
| `frame.h` | When a frame of the console begins, and when the board may write | [The frame](docs/frame.md) |
| `handover.h` | Another program, or Booster, with no power cycle | [The hand-over](docs/hand-over.md) |
| `select.h` | The board's buttons, and a factory reset | [The buttons](docs/buttons.md) |
| `tvsetting.h` | The console's standard, and its figures | [PAL and NTSC](docs/pal-and-ntsc.md) |

## Build it, and put it on the board

```sh
./build.sh sidecartridge_vcs_16mb_rp2350b release 44444444-4444-4444-8444-444444444444
make deploy
```

[The app under Booster](docs/booster.md) says what each needs, and how to work with a Debug Probe.

## Check it

`make check` runs everything this computer can check; `make emu-check`, the app on the emulator only.
[How a change is checked](docs/verification.md) says what each check shows and what it cannot, and has the rules that
protect a console that is over 40 years old.

## With an agent

`CLAUDE.md` and the `md2600-app` skill have the steps and the rules for each thing an app does. Ask for the game you
want: the first step it finds there is `examples/hello/apply.sh`.

Every page: [the developer documentation](docs/README.md). The licence is the [GPL, version 3](LICENSE).
