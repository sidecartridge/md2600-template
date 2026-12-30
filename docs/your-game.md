# Making your game

From this repository to a game of your own on the TV. It takes one command to have an app that is yours, small
and working; the rest is changing it.

## Take the demos out

Look at the demos first ([the menu](menu.md#the-demo) says how to see them): their code is the longest set of samples
there is, and each one's page says how it works. Then, on a tree with nothing left to commit:

```sh
examples/hello/apply.sh
git add -A
```

It leaves the tools, the checks and the pages, takes out the menu and the demos, and puts a small game in
their place. What it takes out stays in `demos.bak/`, and `apply.sh --undo` brings it back while you have changed
nothing. Leave `examples/hello` where it is: the documents' check reads its list of what is gone.

Now play it, with the arrows and the space bar, F2 for the console's RESET and F1 for its SELECT:

```sh
emu/emumd2600/tools/mdfw run --tv pal
```

## The game you have

A square that the joystick moves between two lines. All of it is `rp/src/game.c`, 130 lines of C on the board:

| Part | What it does |
| --- | --- |
| `game_start()` | Once: `fb_start()`, the first picture drawn, `fb_show()` |
| `game_frame()` | Every frame of the console: `fb_copy()` puts the last picture on the TV, then the rules, then the next picture |
| `move()` | The rules: `input_get()` has what the player holds, a bit each, 0 when it is pressed |
| `draw()` | The picture: `fbPicture`'s cells, and a colour for each row |
| `looks` | What each standard has of its own: [the colours](pal-and-ntsc.md#the-colours), and the speeds, in parts of a cell a frame |

The console runs `target/atari2600/src/fbrom.asm`, which shows any picture and sends the inputs. You do not write
2600 code until you want something that no program here does.

`rp/src/demos.c` is the table of the app's programs. Yours is the first, so a power-on starts it, and SELECT goes
from it to Booster. A second entry is another program of the same app, a title or a table of scores: `demos_goTo(1)`
goes there ([the menu](menu.md#the-interface) has every field).

## A first change

Something to catch, that jumps when the square touches it. In `game.c`, under the other names, where it starts and how
far it jumps, in cells:

```c
#define GEM_COLUMN 8U
#define GEM_ROW 20U
#define JUMP_COLUMNS 17U
#define JUMP_ROWS 31U
```

In `game`'s structure, its place and how many were caught:

```c
  uint32_t gemColumn;
  uint32_t gemRow;
  uint32_t caught;
```

In `restart()`:

```c
  game.gemColumn = GEM_COLUMN;
  game.gemRow = GEM_ROW;
  game.caught = 0;
```

At the end of `move()`:

```c
  if (game.gemColumn - squareColumn() < SQUARE_COLUMNS &&
      game.gemRow - squareRow() < SQUARE_ROWS) {
    game.caught++;
    game.gemColumn = (game.gemColumn + JUMP_COLUMNS) % FB_COLUMNS;
    game.gemRow = 1U + ((game.gemRow + JUMP_ROWS) % (fb_rows() - 2U));
  }
```

In `draw()`, before the square's loop, the gem:

```c
  fbPicture.cells[game.gemRow][game.gemColumn] = 1;
  fbPicture.colours[game.gemRow] = look->line;
```

And the score as the length of the line at the top, in place of the whole line:

```c
  memset(fbPicture.cells[0], 1, 1U + (game.caught % FB_COLUMNS));
```

A row has one colour: beside the square, the gem takes the square's.

Then run it, and `make -C tests/host test`: `test_game.c` fails, as it knew the old picture. **That is the check
working.** Change it to say what your game must do now, and the picture in `tests/emu/app_test.py` with it.

## What most games need next

- **A start and an end**: a state in `game`'s structure, waiting, playing or over, and `move()` does what each one asks.
  RESET starts again from any of them.
- **A press, not a hold**: fire is held for many frames. Keep whether it was up in the last one:

  ```c
  const bool pressed = game.fire && !game.fireBefore;
  game.fireBefore = game.fire;
  ```

- **Chance**: a generator of your own, called once a frame while the game waits for fire. What comes then depends
  on the player, and is the same in every run of a check:

  ```c
  #define SHIFT_1 13U
  #define SHIFT_2 17U
  #define SHIFT_3 5U
  static uint32_t chance(void) {  // game.random starts at 1, never at 0
    game.random ^= game.random << SHIFT_1;
    game.random ^= game.random >> SHIFT_2;
    game.random ^= game.random << SHIFT_3;
    return game.random;
  }
  ```

- **A number in the picture**: `digits_draw()`, a line for a score or a clock ([the digits](digits.md)). Words have
  no tool there: for whole screens of them there is [the text](text.md).
- **Sound**: a small table for each effect, `effect_play()` when it happens, and `fbPicture.sound = effect_frame(standard);`
  in every frame ([the sound effects](sound.md#the-interface)).

[Snake](games.md) has all of these in one game. With the demos out, its code is in `demos.bak/was/rp/src/snake.c`.

## Which tool for what

| You want | Use |
| --- | --- |
| A picture that moves | [The framebuffer](framebuffer.md): 40 cells by 113 rows, 95 on NTSC |
| A score, a clock, the lives left | [The digits](digits.md), with the framebuffer |
| A best score or a choice that stays when the console is off | [The settings](settings.md) |
| To see what the app does with no TV | [The LEDs](leds.md) |
| Heavy work: many things that move, a picture calculated | [The RP2350](rp2350.md): how much fits in a frame |
| Files: levels, pictures, what the player brings | [The microSD card](microsd.md) |
| A file from the network: news, levels, scores | [From the network to the TV](network.md) |
| Another player, a server of your own | [The radio](radio.md), and lwIP |
| Hardware of your own: a switch, a LED, a paddle | [The expansion pins](pmod.md) |
| A coin, a shot, a crash | [The sound effects](sound.md), with the framebuffer |
| A drum, a voice, any recorded sound | [The samples](samples.md), with the framebuffer |
| Words, a list, a table of scores | [Text](text.md), as another entry of the table |
| A few words, with core 1 left for your own work | [The text on one page](text.md#five-lines-on-one-page): it cannot read the joysticks |
| A 2600 program of yours whose frame is longer than 4 KB, with no banks | `stream.h`: [the streamed text](text.md#twelve-lines-streamed) |
| A title picture, or a drawing with detail | [The bitmap](bitmap.md), as another entry of the table: it cannot read the joysticks |
| The joysticks, fire, the console's switches | [The input windows](input-windows.md) |
| A direction that repeats while it is held, in a list | `rp/src/include/joystick.h`, as `menu.c` does in the template |
| The 2600 to ask the board for something | [The command channel](command-channel.md): only when you write its program |
| A 2600 program of your own | [Bank switching](bank-switching.md), [the frame](frame.md), [the capture](capture.md), and the `md2600-app` skill's list for a ROM. The demos' are the ones to start from |

## Check it

```sh
make -C tests/host test
make emu-check
make check
```

1. **The rules** in `tests/host/test_game.c`, in C on this computer: where each thing goes, at the edges too. When the
   picture does not say enough, take `rp/src/game.c` out of the test's first line and include it in the test, which
   then sees its `static` variables.
2. **The game played** in `tests/emu/app_test.py`: a script holds the joystick, and the last picture is compared with
   one made by the check itself. `common.py` has what it is written with, and the checks of what every app keeps:
   SELECT, the settings, the way back to Booster. A run is of 300 frames; `run()` takes another number as `count`.
   - A line of a script is a frame and what is held from it on: `60 p0 down fire`, and `90 p0` to let go
     ([all of them](https://github.com/sidecartridge/emuMD2600/blob/v1.3.1/docs/GUIDE.md)).
   - `120 screenshot FILE` saves the picture of frame 120: with it, a check sees the game before its last frame too.
   - A variable of yours, a `static` one too, is in the run's report once `mdfw.ini` lists it, as
     `rp/src/game.c: game.fire`.
3. **A build that must fail**: a copy of your source with one mistake, in `emu/`, named in `FAULTS`. If it passes, the
   check sees nothing. `emu/swapped_stick.c` turns the stick round: keep it while your script moves the stick.

`make check` adds both builds of the firmware, their lint, the 2600 programs and the documents. The lint wants a name for
every number, names of three letters or more, and braces round every body that is not on the `if`'s line. Alone:

```sh
tools/dev/flash.sh release --build-only
tools/dev/tidy.sh --build release game.c
```

The emulator says nothing of time: `vcsromFramesMissed`, read on the board, does ([how a change is
checked](verification.md)).

## Make it yours

- **Its UUID**, which Booster knows it by: `uuidgen | tr A-Z a-z`, once and for ever. It is the third argument of
  `build.sh`.
- **Its version** in `version.txt` and in `mdfw.ini`, and a `CHANGELOG.md` begun again with it.
- **Its name**: in `rp/src/demos.c`, in `mdfw.ini`, and for Booster's list, with what it does, in
  [the descriptor](../desc/README.md).
- **`README.md` and `CLAUDE.md`**: say what your game is. Keep the README's Credits for the work your game still
  carries: the text's kernel and font, the libraries.
- **The licence** is the GPL, version 3, and an app made from this code keeps it.

## Onto the console

```sh
./build.sh sidecartridge_vcs_16mb_rp2350b release 44444444-4444-4444-8444-444444444444
make deploy
```

That UUID is the one Booster keeps for a build under development; the second line sends it over Wi-Fi, with
what Booster needs ready first ([getting a build onto the board](booster.md#getting-a-build-onto-the-board)). To
publish it, build it with your own UUID: `dist/` has the UF2 and the descriptor that a catalogue needs.

`make tag` releases the version in `version.txt`, from `main`: it pushes the tag, and GitHub builds that commit and
publishes the two files as a release, with the version's section of `CHANGELOG.md`. First store your UUID in
the repository, once: `gh secret set APP_UUID`. With none, or with the DEV APP's, GitHub stops with an error and
builds nothing.
