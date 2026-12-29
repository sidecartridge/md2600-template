# Samples: recorded sounds

A drum, a door, a whole tune: a sound recorded as a WAV file, played by the 2600 while [the framebuffer](framebuffer.md)
shows a picture that moves. The board mixes up to four at once over a music that loops, and [the sound
effects](sound.md) go on beside them.

## What it is

One of the 2600's sound channels can do something its makers did not plan: with its kind of sound at 0, what comes out
is its volume, and nothing else. A program that changes the volume fast enough draws the wave of any sound, in 16
levels. Fast enough is **once on every line of the TV**: 15,557 times a second on PAL and 15,700 on NTSC.

`fbsoundrom.asm` is the framebuffer's program with one more store at the end of every line. What makes it a sound and
not a noise is that all of the stores are **the same time apart**: also in the lines with no picture, where the program
does its other work. The samples of a frame, 312 or 262, are in the ROM beside the picture, and the board writes the
next frame of them when it copies the picture.

- **Choose it** for the sounds that must be real: drums, a voice, an engine, music.
- **Do not choose it** for a beep: [an effect](sound.md) is 4 bytes a step, and a second of samples 15.3 KB.
- **It sounds rough.** 16 levels are a hiss under everything that is not loud. Drums, noises and loud music
  take it well, a soft piano does not.
- Only with the framebuffer: [the text](text.md) and [the bitmap](bitmap.md) have no sound.

## The demo

`rp/src/sampledemo.c`: a drum pad over music. **Each direction** of the stick is a drum: a kick below, a snare at the
left, a cymbal above, a tom at the right. The picture is the wave that sounds, a frame of it. The drums and the music
are nobody's recording: `drums.py` and `music.py`, in `target/atari2600`, make them.

**Hold fire** to hear the mistake everybody makes first: the app needs two frames for the work of one. The 2600 does not
wait: with no new samples it plays the last ones again, so the music and every drum buzz, and take twice as long.
The wave is red. A picture that is late is only a picture that stays; **a sound that is late is broken**.

In [the menu](menu.md) it is "Samples", demo 13. To hear it with no board, from the repository's root, with the arrows
and the space bar:

```sh
emu/emumd2600/tools/mdfw run --tv pal
```

On the board, with the console running: `swd.py word vcsromNextChoice --set 13 --elf ELF`, then
`swd.py word vcsromHandoverAsk --set 1 --elf ELF`.

## A sound of your own

```sh
python3 tools/dev/clip.py convert door.wav rp/src/include/door.h --preview build/door-2600.wav
```

It reads a WAV of 8 to 32 bits or in float, at any rate, and writes a header with a `Clip` of the header's name. The
preview is what the 2600 makes of it: listen to it first. `--from` and `--to` cut a piece, in seconds, and `--volume 50`
makes it half as loud. The same clip is for both standards: it plays 0.9% higher on NTSC, which nobody hears.

**Music** wants to be evenly loud first: what is soft in it is lost in the hiss. `ffmpeg` can do it:

```sh
ffmpeg -i song.flac -ac 1 -ar 15628 -af "highpass=f=55,lowpass=f=6800,\
acompressor=threshold=0.1:ratio=4:attack=8:release=160:makeup=3,alimiter=limit=0.95:level=false" song.wav
```

One that loops must end where it begins, in the beat and in the wave. A minute is 0.9 MB, of an app's 8 MB at most.

A recording belongs to somebody: put in an app only what is yours, or what its licence lets you give away. The voices
of a computer have a licence too.

## The interface

`rp/src/include/sample.h`. In [your entry](menu.md#the-interface): `fbsound_rom` and `fbsound_ntsc_rom` as its ROMs, in
place of the framebuffer's, and `.sends` true. In its `start`:

```c
fb_start(rom, standard);
sample_start(rom, standard);
```

In its `frame`, called when a frame begins:

```c
fb_copy();                            // first
sample_frame();                       // and at once the sound
if (opened) sample_play(&door);       // when it happens
fbPicture.sound = effect_frame(standard);
// draw, and fb_show()
```

- **`sample_play()`** starts a clip with the next frame, over the ones that sound already. A fifth one takes the place
  of the one that started first.
- **`sample_frame()`** returns the frame's levels, from 0 to 15, for each line: the demo draws them.
- **`sample_loop()`**, once, is for the music: the clip plays on and on under the others, which never take its place.
- `sample_stop()`: silence, the music too.
- `fbPicture.sound` and [the effects](sound.md) work as with the framebuffer, on the 2600's other channel.

`vcsromSample`, read over SWD: the `frames` written, the ones that were `late`, the clips `cut` before their end, and
`maxUs`, the longest `sample_frame()`.

## The rules

- **`sample_frame()` once in every frame**, right after `fb_copy()`, also when nothing sounds. Never later: the 6507 is
  about to play what it writes.
- **All of a frame's work in a frame**: `late` must stay at 0. A picture that is hard to draw is drawn in pieces; the
  sound does not wait for it.
- **Clips at full volume are too loud together**: what passes the 16 levels is cut, and sounds broken. Convert the ones
  that sound together with less `--volume`: the demo's music is at 60, its cymbal at 45, the other drums at 85.
- **The clips stay where they are**, as the `static const` of their header: the player keeps no copy.
- **A change in `fbsoundrom.asm` keeps the cycle.** Every line ends with `SAMPLE`, whose store is 58 cycles after the
  line's `WSYNC`; what a line does before it is counted, and takes the same time whichever way it goes.

## What it costs

- **The image**, release builds on 2026-12-28, against the same app before it: `.text` 31,020 to 32,188 bytes, `.rodata`
  263,132 to 419,676, of which the demo's music is 124,800, its drums 23,442 and the two ROMs 8,192; `.bss` 11,028 to
  12,056, `.data` the same.
- **On the 6507**: all of the lines. The framebuffer's program waits in VBLANK and overscan; this one has nothing left
  there but the 50 cycles before each sample.
- **On the board**: nothing of core 1, the PIO or the DMA beside [the capture](capture.md#what-it-costs)'s.
  `sample_frame()` shares VBLANK with `fb_copy()`: 74 µs and 11 µs at most, in a PAL console on 2026-12-28, with
  the music alone.

## How it is checked

In `make check`, for PAL and NTSC:

1. **The program alone, on Stella**: `sample_check.py` follows every store of the volume: 76 cycles from one to the
   next, without a hole, each with its line's sample. Two builds must fail: one with a line that has no store, and one
   with a store 2 cycles late. `fb_check.py` compares the picture, as the framebuffer's.
2. **The player, on the host**: `tests/host/test_sample.c`, where each sample goes, how clips add up, which one is cut,
   and the music's loop. `clip.py selftest`: WAVs of every kind, their pitch, and what must not be left of them.
3. **The demo, on emuMD2600** (`sampled()` in `tests/emu/app_test.py`): `tests/emu/samples.py` has the mixer and the pad
   written apart. The level of every line must be the same, also with fire held, and so must the other channel's sound,
   and the picture in one frame of every 23. The build that writes over the samples that are playing
   (`emu/playing_samples.c`) must fail.

How it sounds is for the ear: `mdfw run` plays it, and with `--record` films it.

The idea is vcs-rom-emulator's, whose test program plays samples with no picture. Its page,
[Sound](https://github.com/sidecartridge/vcs-rom-emulator/blob/v0.1.4/docs/sound.md), has how it was measured on a
console. That repository is private: the link needs access to it.