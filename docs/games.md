# A game the board runs: Snake

A whole game in C: the board reads the joystick, moves the snake, draws the picture and chooses the sound, in
every frame of the console, and the 2600 shows it. The tools are [the framebuffer](framebuffer.md),
[the input windows](input-windows.md), [the digits](digits.md) and [the sound effects](sound.md); this page is what a game puts on top of them, and how one is checked.

## What it is

`rp/src/snake.c`, some 300 lines, and no 2600 program of its own. A frame of it is `snake_frame()`:

1. **`fb_copy()`**, first: the picture and the sound made in the last frame go to the 2600.
2. **`play()`**: what the player holds, then the rules.
3. **`draw()`**: the whole picture from the state, then `fb_show()`.

A press is on the TV two frames later at the soonest; a turn waits for the snake's next step.

- **Read it** when your game needs what [the one you start from](your-game.md) has not: a start and an end, chance,
  levels, sounds, a score.
- **Do not take its grid** for a game that moves smoothly: there, use places in parts of a cell, as `game.c`'s.

## The demo

Food is a point: the snake grows by three, and every four foods it goes faster. A wall, or the snake itself, ends the
game. Any direction or fire starts, and RESET starts again at any moment. The number at the top is the score, in
[digits](digits.md).

In [the menu](menu.md) it is "Snake", demo 8. To play it, from the repository's root, with the arrows:

```sh
emu/emumd2600/tools/mdfw run --tv pal
```

On the board, with the console running: `swd.py word vcsromNextChoice --set 8 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

## What to take from it

| You need | In `snake.c` |
| --- | --- |
| The same speed on PAL and on NTSC | `due()`: called every frame, it says yes so many times a second |
| A sound | A table for each, `effect_play()` when it happens: [the sound effects](sound.md) |
| Waiting, playing, over | `State`, and what `play()` does in each one |
| A new game only when the stick has been let go | `game.released` |
| Chance | `chance()`, which runs on while the game waits for the player |
| Turns that never go back over the neck | `steer()`: against the last step, not against what was wanted since |

## The rules

- **A frame's work has a limit, however well the player does.** This is what breaks first: a game that looks for a
  free place by trying places at random is fast with a short snake, and with a long one nobody knows how long it takes.
  `placeFood()` goes over the grid once, always, and `draw()` over the whole picture. With the grid full a frame runs a
  quarter more instructions than at the start. `vcsromSnakeMaxUs`, read over SWD, is the longest frame so far: with that
  quarter more, it must stay under [the framebuffer's limit](framebuffer.md#the-rules).
- **Nothing is counted in frames.** A second has 50 on PAL and 60 on NTSC.
- **The rules know nothing of the TV**: `step()` moves the state, `draw()` reads it. That is what lets a test
  play a whole game in a moment.
- **A button may be held already** when your game starts, from the menu or from the last crash.

## What it costs

- **The image**, release builds on 2026-12-25, against the same app before it: `.text` 26,412 to 27,660 bytes,
  `.rodata` 233,300 to 233,372, `.bss` 10,796 to 10,864, `.data` the same. 3,766 bytes more of SRAM, not cleared at the
  start; 456 less since [the digits](digits.md) made the field smaller.
- **On the board**: 437 µs for a frame at most, with a short snake, in a PAL console on 2026-12-25, before
  the score was in digits.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **The rules, on the host**: `tests/host/test_snake.c` has `snake.c` inside it. Steps in a second, turns, growth, each way to
   end, where the food falls, and a game played until the snake fills the grid.
2. **The game, on emuMD2600** (`snaked()` in `tests/emu/app_test.py`): `tests/emu/snake.py` is the same game written
   apart. It plays 1,300 frames, and its joystick goes to the app as a script. The last picture must be the same, one
   of every 25 before it too, and so must the three bytes of sound that the 2600 plays in every frame. The build that
   counts PAL's frames on both (`emu/pal_speed.c`) passes on PAL and must fail on NTSC. The one that hides the score
   for a moment (`emu/hidden_score.c`) ends with the right picture, and must fail on those before it.

**On the board**, in a PAL console: no frame missed, and its tick and its crash heard on the TV.

The game is vcs-rom-emulator's idea, written again for this framebuffer and for both standards. Its page,
[Games the board runs](https://github.com/sidecartridge/vcs-rom-emulator/blob/644535f/docs/games.md), has two more, on a
finer screen that this template does not have. That repository is private: the link needs access to it.
