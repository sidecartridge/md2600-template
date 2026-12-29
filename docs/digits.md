# Digits: a number on a game's screen

A score, a clock, the lives left: a number in [the framebuffer](framebuffer.md)'s picture, with one call. The board
draws it as cells, like the rest of the picture, so the 2600's program does not change.

- **Use it** in a game on the framebuffer.
- **Do not** for words, or for a screen of numbers: that is [text](text.md).

## The demo

`rp/src/digitsdemo.c`: fire is ten points, while a clock goes down from a minute. The score is in the tall digits and
the clock in the low ones. At the end the clock turns red and fire counts no more; RESET starts again.

In [the menu](menu.md) it is "Digits", demo 15. [Snake](games.md)'s score is written with them too.

## The interface

`rp/src/include/digits.h`:

```c
static const Digits score = {
    .row = 5, .column = 1, .count = 4, .dotRows = DIGITS_TALL};

digits_draw(&score, game.score, colour);
```

Call it in every frame, where you draw: after the picture is cleared, and before `fb_show()`.

- **`count`** is how many digits, with zeros at the left. A number that does not fit is shown as nines: a score never
  seems to start again.
- **`dotRows`**: `DIGITS_TALL` has a digit's own shape on the TV; `DIGITS_LOW` is for when there is little room.

| | Rows | In 40 columns |
| --- | --- | --- |
| `DIGITS_LOW` | 10 | 10 digits |
| `DIGITS_TALL` | 15 | 10 digits |

`DIGITS_ROWS(dotRows)` and `DIGITS_COLUMNS(count)` say the room it takes, to place the rest of the picture by it.

A clock is two numbers with two dots between them, as `draw()` does in the demo.

## The rules

- **A row has one colour.** The number's rows take its colour, and so does whatever else is on them. Give the number rows of
  its own, or let what is beside it have its colour.
- **The colour is each standard's**: [a table for PAL and one for NTSC](pal-and-ntsc.md).
- **NTSC has fewer rows**, 95 for PAL's 113: a number at the bottom goes at `fb_rows()` less its own rows, less the margin.
- **A margin**: a TV may hide the first and last rows, and a column or two at the sides.
- What falls outside the picture is not drawn, and nothing is said: look at it on both standards.

## What it costs

- **The image**, release builds on 2026-12-28, with the demo and Snake's new score, against the same app before them:
  `.text` 32,956 to 33,452 bytes, `.rodata` 420,076 to 420,236, `.bss` 12,084 to 12,096.
- **On the board**: Snake's whole frame, with its score in digits, takes 455 µs at most in a PAL console on 2026-12-29;
  before, with its bar, 437.
- **In Snake**: 12 rows more than its old bar, so its field has 29 lines on PAL for 33, and 23 on NTSC for 27.

## How it is checked

All in `make check`, for PAL and NTSC:

1. **On the host**: `tests/host/test_digits.c`, each digit's shape in both heights, a number that does not fit, the edges, and
   that nothing else changes. `test_digitsdemo.c`, what is a press, and the clock to its end.
2. **On emuMD2600** (`counted()` in `tests/emu/app_test.py`): `tests/emu/digits.py` is the same score and clock written
   apart, and the pictures must be the same, with the clock put near its end too. The build that draws each digit from its right to
   its left (`emu/mirrored_digits.c`) must fail.
