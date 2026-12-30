# The developer documentation

The template for the SidecarTridge Multi-device for Atari 2600: an app for the cartridge's
RP2350B, launched by Booster. These pages say how to set up, build, flash and check it.

- [Making your game](your-game.md): the demos taken out, a small game to start from, a first change,
  which tool for what, and the way to the TV.
- [Setting up, building, flashing and checking](#setting-up-building-flashing-and-checking),
  below.
- [The developer tools](../tools/dev/README.md): every command, the wiring, the environment,
  where each tool came from, and which commands halt the cores.
- [How a change is checked](verification.md): on this computer while it is developed, on the
  board and the console before a release, and the rules that protect the console.
- [Serving a ROM](serving.md): the bus engine, serve first, what it costs on the bench and in
  the console.
- [The hand-over](hand-over.md): changing image with the console running: back to Booster, or
  into the app itself with another program to serve.
- [A frame](frame.md): how the board follows the console's frames, the page where the two sides
  signal each other, and when the board may change what the 2600 reads.
- [The capture](capture.md): how the 2600 sends the board a byte by reading an address, and gets
  an answer; its demo.
- [The command channel](command-channel.md): commands of your own from the 2600 to the board, and their
  answers; its demo.
- [The input windows](input-windows.md): the joysticks, the fire buttons and the console's switches,
  a set a frame; its demo; and the input test, to see what your program receives.
- [Bank switching](bank-switching.md): a program larger than 4 KB, and the moment each frame when the
  board can rewrite it; its demo.
- [The menu](menu.md): many programs in one app, each an entry in a table; how to add yours, and how to
  start your app from this one.
- [Text](text.md): twelve lines of 32 or 12 columns, which stay on the TV while the app is busy, or
  five on a plain 4 KB cartridge; and a program longer than its window, streamed; their demos.
- [The bitmap](bitmap.md): a picture 128 pixels across, steady at 96 rows or 192 over two frames; one from a PNG
  of your own, and the three columns that never show; its demo.
- [The framebuffer](framebuffer.md): a picture of 40 cells by 113 rows, drawn in C, a new one every
  frame, with its sound; its demo.
- [Digits](digits.md): a score or a clock in the framebuffer's picture, with one call; its demo.
- [Settings](settings.md): what stays when the console is off, in the app's 4 KB of flash; the flash map; its demo.
- [LEDs](leds.md): the board's two LEDs, what an app may say with them; its demo.
- [The RP2350](rp2350.md): where your work goes, how much fits in a frame, and what the app holds of the chip; its demo.
- [The microSD card](microsd.md): files, where their calls may run and what the TV does meanwhile; its demo.
- [The radio](radio.md): the network that Booster was set up with, joined while the app goes on; its demo.
- [From the network to the TV](network.md): a file from a web server, over http or https, and what https is here; its two demos.
- [The expansion pins](pmod.md): the PMOD connector's eight pins, read and driven, seven of them analogue too; their demo.
- [Sound effects](sound.md): a table for each, how long it lasts on any standard, and which one is heard when two
  want to be; their demo.
- [Samples](samples.md): recorded sounds over the framebuffer, a value on every line of the TV; a WAV of your own; their
  demo, a drum pad.
- [A game the board runs](games.md): Snake: speeds, sounds, a start and an end, and a game that a test plays.
- [The board's buttons](buttons.md): SELECT, one level up in every demo, and a factory reset when it is
  held; UP and DOWN for the app.
- [PAL and NTSC](pal-and-ntsc.md): one app for both consoles: both builds of every ROM, the
  console's standard read from Booster's settings before serving, and how each is checked.
- [The app under Booster](booster.md): the power-on check, the way back, the UF2, the
  descriptor and the deploy: how the app starts and how a build gets onto the board.
- [Building on the board](building-on-the-board.md): the board's facts in compact form, from the
  firmware this one builds on.

## Setting up, building, flashing and checking

The repository and its submodules (`pico-sdk` 2.3.1, `pico-extras` sdk-2.3.1, `fatfs-sdk`
v3.6.2, `emu/emumd2600` v1.3.1), and the SDK's own libraries:

```sh
git clone https://github.com/sidecartridge/md2600-template.git
cd md2600-template
git submodule update --init
git -C pico-sdk submodule update --init
```

The tools it needs are listed in
[the developer tools' environment](../tools/dev/README.md#environment).

Build both firmware types, then flash one through the Debug Probe and check that the board runs
it:

```sh
tools/dev/flash.sh release --build-only
tools/dev/flash.sh debug --build-only
tools/dev/flash.sh debug
python3 tools/dev/swd.py word vcsromHeartbeat
```

Check everything this computer can check (the host tests, the 2600 programs and the app
on emuMD2600 for PAL and NTSC, both builds and their lint, the documents). The first line
builds emuMD2600's Stella, once for the computer, in some minutes:

```sh
emu/emumd2600/tools/mdfw stella
make check
```

On the 6502 side, the 2600 programs live in `target/atari2600`; on the board's side, the
firmware lives in `rp/src`; it serves [the menu](menu.md) and the demos it starts. What Booster
installs is built with `./build.sh` and sent with `make deploy` ([the app under
Booster](booster.md)).
