# Changelog

## v1.1.0 (2026-12-29)

Seven more things a game or a demo can use, each with its demo in the menu, its page and its checks. An app made with
v1.0.0 keeps working as it is. One that takes the new `text.c` takes `stream.c` with it, as this version's `CMakeLists.txt`,
`mdfw.ini` and `Makefile` have it.

### For a game

- **Digits** (`digits.h`): a score or a clock on the game's screen, with one call ([Digits](docs/digits.md)). Snake's score
  is a number now, and its field has four lines less.
- **Sound effects** (`effect.h`): a small table for each sound, as long on PAL as on NTSC, and the one that matters more is
  heard ([Sound effects](docs/sound.md)).
- **Samples** (`sample.h`): recorded sounds and music, from WAV files, up to four at once over the framebuffer's picture. `clip.py` makes
  them ([Samples](docs/samples.md)).
- **The input test**: a page that shows what your program receives from the joysticks, the buttons and the switches. Look at it
  before you look for a fault in a game ([The input test](docs/input-windows.md#the-input-test)).

### For a screen

- **The bitmap** (`bitmap.h`): a picture 128 pixels across, four colours a row, drawn by the app or made from a PNG with
  `picture.py` ([The bitmap](docs/bitmap.md)).
- **Text on one page** (`textpage.h`): five lines, with no bank switching and the second core free
  ([Text on one page](docs/text.md#five-lines-on-one-page)).
- **Streaming** (`stream.h`): a 2600 program whose frame is longer than the 4 KB it sees at once, written ahead of it by the
  board ([Streamed text](docs/text.md#twelve-lines-streamed)).

### The rest

- **PAL or NTSC, forced by the user**: Booster's next version lets the user choose the standard, and the app serves it. No change in the
  code ([PAL and NTSC](docs/pal-and-ntsc.md)).
- **emuMD2600 v1.3.1** is the emulator the checks run on.
- Still not tried on a real NTSC console: only on the emulator.

## v1.0.0 (2026-12-26)

The first version of the template for the SidecarTridge Multi-device for Atari 2600: what a person or an agent
needs to make a game or a demo in C, for PAL and NTSC, and to try it with no console.

### Start a game

- **An app of your own**: `examples/hello/apply.sh` takes the demos out and leaves a small game with its checks, and
  `--undo` brings the demos back ([Making your game](docs/your-game.md)).
- **Snake**: a whole game in C, at the same speed on PAL and on NTSC, with three sounds ([its page](docs/games.md)).
- **The menu**: the app's first screen lists its demos; the joystick chooses, fire starts. A demo is an entry in a table
  (`demos.h`).
- **On your computer**: the app's own C runs as the cartridge of a console in emuMD2600, in a window to play it, or with
  none to check it.

### What an app can use

- **The framebuffer** (`fb.h`): a picture of 40 cells by 113 rows (95 on NTSC), a colour a row, drawn in C, a new one
  every frame, and the sound that goes with it.
- **Text** (`text.h`): twelve lines of 32 or 12 columns, with one call. They stay on the TV while the app is busy.
- **The input windows** (`input.h`): the joysticks, the fire buttons and the console's switches, a whole set once a frame.
- **The command channel** (`commands.h`, `command.inc`): commands of your own from the 2600 to the board, and their answers.
- **The capture** (`channel.h`): bytes from the 2600 to the board, which it sends by reading addresses.
- **Bank switching** (`banks.h`): 2600 programs of 8 banks of 4 KB, and a function of the app's called once a frame while
  nothing switches.
- **The frame** (`frame.h`, `markpage.h`): the console's frames followed one by one, the ones missed counted, and the page of
  the ROM where the two sides signal each other.
- **PAL and NTSC in one image** (`tvsetting.h`): both builds of every ROM, and the console's standard read from Booster's
  settings, PAL when there is none. NTSC has not been tried on a real console yet.

### On the board

- **Booster installs and starts the app**: the power-on check first, then the ROM on the bus before anything else.
  `./build.sh` makes the UF2 and its descriptor, and `make deploy` sends it over Wi-Fi.
- **The hand-over** (`handover.h`): from one program to another, or back to Booster, with no power cycle.
- **SELECT** (`select.h`): one level up from every demo, on the board and on the console, and from the menu to Booster. The
  board's, held 10 s, is a factory reset; held at power-on, it goes to Booster. UP and DOWN are the app's.
- **The EMUL LED**: steady when the app serves, a code blinked when it cannot start.

### Check it

- **On a real console**: this version's build, installed by Booster, was started cold in a PAL Atari 2600 and went through
  the menu and every demo with no frame missed ([what it costs](docs/serving.md#what-it-costs)).
- **`make check`**: everything a computer can check, with one exit code: the host tests, every 2600 program and the app for PAL
  and NTSC, builds with a fault that must fail, both builds of the firmware and their lint, and the documents.
- **The developer tools**: build, flash and read the running board through the Raspberry Pi Debug Probe
  (`tools/dev/flash.sh`, `tools/dev/swd.py`), and its debug console (`tools/dev/console.py`).

Whose work it builds on: the [README's Credits](README.md#credits).
