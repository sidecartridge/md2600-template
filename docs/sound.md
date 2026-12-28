# Sound effects

The sound a game needs first: a coin, a shot, a crash. An effect is a small table; the app says when it starts, and the
board gives the 2600 three bytes in every frame. It is the cheapest sound there is, and with
[the framebuffer](framebuffer.md) no 2600 program is written for it.

## What it is

The 2600's video chip makes the sound too. A channel has three registers, and plays what they say until they change:

| Register | What it is | |
| --- | --- | --- |
| `AUDC` | The kind of sound, 0 to 15 | 4 a clear note, 12 a lower one, 8 noise. Some of them sound the same, or not at all |
| `AUDF` | How low | 0 the highest, 31 the lowest |
| `AUDV` | How loud | 0 silence, 15 the loudest |

One sound that never changes is a beep. What makes a coin or an explosion of it is that the three change: so an
**effect** is a list of steps, each with its three values and how long it lasts. In every frame the board has the values
of that moment ready, and [the framebuffer](framebuffer.md)'s program stores them once, before the picture.

- **Choose it** for the sounds of a game.
- **Do not choose it** for a voice or a recording: those are [samples](samples.md), which change the volume on every line
  of the TV, not once a frame.
- **There is one effect at a time**, on the first of the 2600's two channels. The framebuffer's program leaves the second
  one silent.

## The demo

`rp/src/effectdemo.c`: a board of six effects, over a quiet tick that never stops, as the steps of a game. **Up and down**
choose one, **fire** plays it. The picture is its volume over time: outlined, and full as far as it was heard. The bar
at the bottom is the tick.

**Hold the stick to the right** to hear the mistake everybody makes first: the tick matters as much as the effects, and
cuts them. The picture stops where the sound was cut, in red. A small sound that comes often always ends up on top of
the one that matters.

In [the menu](menu.md) it is "Sound effects", demo 12. To hear it with no board, from the repository's root, with the
arrows and the space bar:

```sh
emu/emumd2600/tools/mdfw run --tv pal
```

On the board, with the console running: `swd.py word vcsromNextChoice --set 12 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

## The interface

`rp/src/include/effect.h`:

```c
static const EffectStep coinSteps[] = {  // kind, how low, how loud, how long
    {4, 15, 12, 4}, {4, 11, 12, 6}, {4, 11, 6, 4}, {4, 11, 2, 4}};
static const EffectStep stepSteps[] = {{12, 24, 3, 3}, {12, 24, 1, 3}};
static const Effect coin = EFFECT(coinSteps, 1);  // and how much it matters
static const Effect footstep = EFFECT(stepSteps, 0);
```

When it happens:

```c
effect_play(&coin);
```

And once in every frame, before `fb_show()`:

```c
fbPicture.sound = effect_frame(standard);
```

- **How long** is in fiftieths of a second, on PAL and on NTSC: the 4 above are 80 ms on both.
- **`effect_play()`** starts it with this frame's sound, in place of the one that is playing. If that one matters more it
  does nothing, and returns false.
- `effect_playing()`: whether something is still to be heard. [Snake](games.md) waits for the end of its crash with it.
- `effect_stop()`: silence.

`vcsromEffect`, read over SWD, counts the effects `played` and `refused`.

## The rules

- **What comes often matters least.** Give the steps, the engine, the tick a 0, what the player does a 1, and the end of
  the game more than both. Of two that matter the same, the last one stays.
- **An effect that starts again before its end never gets past its first steps**: fast enough, it is a hum. When that is
  not what you want, ask `effect_playing()` first, as Snake does for the sound of its step.
- **`effect_frame()` once in every frame**, also when nothing happens: it is what moves the effect on.
- **A sound that ends at once clicks, and one that goes away does not**: end with two or three steps, each less loud.
- **A silence inside an effect** is a step with 0 of volume: two notes that are the same need one between them.
- **A step lasts at least 1**, which is a frame on PAL, and one or two on NTSC. An effect has 255 steps at most.
- **The effects stay where they are**, as `static const`: the player keeps no copy.
- **The notes are not a piano's**: `AUDF` has 32 of them, few in tune. Choose by ear, in the demo.

## A 2600 program of your own

It reads three bytes once a frame, when VBLANK ends, and stores them, as `fbrom.asm` does: `$FEF0` to `AUDC0`, `$FEF1` to
`AUDF0`, `$FEF2` to `AUDV0`. The app writes them there at the frame's mark, `MARKPAGE_SOUND_AUDC` and the next two of
`markpage.h`, with what `effect_frame()` gave it. [The text](text.md) and [the bitmap](bitmap.md) have no sound.

## What it costs

- **The image**, release builds on 2026-12-28, against the same app before it, its demo and Snake's change included:
  `.text` 30,036 to 31,020 bytes, `.rodata` 262,676 to 263,132, `.bss` 10,976 to 11,028, `.data` the same. A step is 4
  bytes.
- **On the 6507**: nothing new.

## How it is checked

In `make check`, for PAL and NTSC:

1. **The player, on the host**: `tests/host/test_effect.c`, the length of each step, and which effect stays.
2. **The demo, on emuMD2600** (`effected()` in `tests/emu/app_test.py`): `tests/emu/effects.py` has the effects and the
   board written apart. Each effect is played to its end over the tick, and then cut by it; the three bytes that the
   2600 stores must be the same in every frame, and so must the picture in one of every 29. Two builds must fail: one
   where nothing matters more than anything else (`emu/no_priority.c`), and one that counts frames
   (`emu/effect_in_frames.c`), right on PAL and short on NTSC.

How they sound is for the ear: `mdfw run` plays them, and with `--record` films them.
