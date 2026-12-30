# md2600-template

The template to make games and demos for the SidecarTridge **Multi-device for Atari 2600**, a cartridge with an
RP2350B. You write C: the board keeps the picture in its memory, and the console shows it, for PAL and NTSC. Booster,
the cartridge's own program, installs your app and starts it.

It has a demo of each thing an app does and a whole game, Snake, behind a menu on the TV; the code of each, to call from your own; and an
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
| `textpage.h` | Five lines of text, with no banks and no second core | [Text on one page](docs/text.md#five-lines-on-one-page) |
| `stream.h` | A frame of more code than the 2600 sees at once, written ahead of it | [Streamed text](docs/text.md#twelve-lines-streamed) |
| `digits.h` | A score or a clock in the framebuffer's picture | [Digits](docs/digits.md) |
| `appsettings.h` | What stays when the console is off: a best score, the player's choices | [Settings](docs/settings.md) |
| `leds.h` | The board's two LEDs: on, a flash, a count of blinks | [LEDs](docs/leds.md) |
| `budget.h` | How long a frame's work takes, and how much time is left | [The RP2350](docs/rp2350.md) |
| `sdcard.h`, and FatFs | Files on the microSD card, pulled and put back | [The microSD card](docs/microsd.md) |
| `wifi.h`, and lwIP | The network that Booster was set up with | [The radio](docs/radio.md) |
| `fetch.h` | A file from a web server, over http or https | [From the network to the TV](docs/network.md) |
| `pmod.h` | Your own switches, LEDs and sensors, on the board's PMOD connector | [The expansion pins](docs/pmod.md) |
| `effect.h` | A game's sound effects, from small tables | [Sound effects](docs/sound.md) |
| `sample.h` | Recorded sounds, from WAV files, four at once over the picture | [Samples](docs/samples.md) |
| `bitmap.h` | A picture 128 pixels across, drawn by the app or from a PNG | [The bitmap](docs/bitmap.md) |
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

Every page: [the developer documentation](docs/README.md).

## Credits

This template builds on other people's work. What each does here:

**In the code and the ROMs**

- **The PlusCart firmware**, [Al-Nafuur/United-Carts-of-Atari](https://github.com/Al-Nafuur/United-Carts-of-Atari)
  (GPL-3), by Wolfgang Stubig (Al_Nafuur), with additional programming by Andrew Davie and Thomas Jentzsch. The code
  that draws [32 columns of text](docs/text.md) and the rows of [the bitmap](docs/bitmap.md) is its menu's kernel, by
  alex_79; the routine that places the players is that menu's too, and the letters of every text here are its "Glacier Belle"
  font, by Andrew Davie. It is based on Robin Edwards'
  [UnoCart-2600](https://github.com/robinhedwards/UnoCart-2600) and Christian Speckner's (DirtyHairy)
  [fork](https://github.com/DirtyHairy/UnoCart-2600).
- **Raspberry Pi**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk) (BSD-3-Clause), and **Damien George**'s
  [driver for the radio](https://github.com/georgerobotics/cyw43-driver), which Raspberry Pi licenses for its chips.
- **Adam Dunkels** and the lwIP developers: [lwIP](https://savannah.nongnu.org/projects/lwip/) (BSD-3-Clause), the network's code, with
  **Simon Goldschmidt**'s http client and its way to the encryption.
- **The [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) contributors** (Apache-2.0 or GPL-2.0-or-later): the encryption of https.
- **Carl John Kugler III** (carlk3): the
  [microSD card's driver](https://github.com/carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico) (Apache-2.0), around **ChaN**'s
  [FatFs](http://elm-chan.org/fsw/ff/).
- **[DASM](https://dasm-assembler.github.io/)**: the assembler, and its two include files for
  the 2600, which every program here uses.

**What it was learnt from**

- **The [Stella](https://stella-emu.github.io) Team**'s source, and **Kevin Horton**'s
  ["Cart Information"](http://kevtris.org/files/sizes.txt): how each bank switching scheme works.
- **Robin Edwards**' UnoCart-2600: how a cartridge sees a write to its own RAM (in `banks.c`; no demo uses it).
- **The Stella Programmer's Guide**: the registers of the 2600's video chip, and their timing.

**To check it with no console**

- **Stella**, by Bradford W. Mott, Stephen Anthony and the Stella Team: the console on your computer. Its palettes choose
  the colours of [a picture made from a PNG](docs/bitmap.md).
- **[EmuMD](https://github.com/neilrackett/emumd)**, by Neil Rackett, who had the idea of running a cartridge's own C in
  an emulator: [emuMD2600](https://github.com/sidecartridge/emuMD2600) is EmuMD taken to the Atari 2600.

**To build it and put it on the board**: the Arm GNU Toolchain, whose libraries are in the image too, and Raspberry
Pi's [OpenOCD](https://github.com/raspberrypi/openocd) and [picotool](https://github.com/raspberrypi/picotool).

The submodules also bring a library that no demo uses yet: Raspberry Pi's
[pico-extras](https://github.com/raspberrypi/pico-extras).

If your work is here and is not named, or is named wrongly, please open an issue.

## Licence

The [GPL, version 3](LICENSE).
