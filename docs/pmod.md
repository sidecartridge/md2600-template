# The expansion pins

The board has a place for a PMOD connector, two rows of six, with eight pins of the chip that nothing else uses. Your app reads and drives
them while the console runs: a switch, a LED, a sensor, a potentiometer for a paddle.

- **Use it** for hardware of your own.
- **Do not** make a game need it: most boards have nothing there, and some not even the connector.

## The demo

In [the menu](menu.md) it is "The expansion pins", demo 23: the eight pins, what each is and what it reads. Up and down choose a pin; right and left go
through pulled down, pulled up and analogue; fire makes it an output, low, and then high, and low again. It drives a pin only with fire, and pin 1 never.

## The pins

The connector's numbers, as the board's sheet has them:

| Pin | Chip | Analogue | Pin | Chip | Analogue |
| --- | --- | --- | --- | --- | --- |
| 1 | GPIO 21 | no | 2 | GPIO 44 | yes |
| 3 | GPIO 40 | yes | 4 | GPIO 45 | yes |
| 5 | GPIO 42 | yes | 6 | GPIO 46 | yes |
| 7 | GPIO 43 | yes | 8 | GPIO 47 | yes |
| 9 | Ground | | 10 | Ground | |
| 11 | 3.3 V | | 12 | 3.3 V | |

These numbers go across the two rows. A PMOD module's own go along each row: its 1 to 6 are 1, 3, 5, 7, 9 and 11 here, and its 7 to 12 the
even ones. Check that its ground and its 3.3 V fall on the board's before you plug it in.

GPIO 41 is not here: it is [the microSD card](microsd.md)'s.

## The interface

`rp/src/include/pmod.h`, from your entry's `.poll` or `.frame`, on core 0. A pin is its number on the connector.

```c
if (!ready) {  // on the first turn, not in the start
  ready = true;
  pmod_input(3, PMOD_UP);  // a switch from pin 3 to ground
  pmod_output(2, false);   // a LED, with its resistor, from pin 2 to ground
}
pmod_put(2, !pmod_get(3));                                // pressed is low
paddle = pmod_analogue(4) * width / PMOD_ANALOGUE_MAX;  // 3.3 V, pin 4, ground
```

- `pmod_input()` and `pmod_output()` say what a pin is, each as often as you like. An output starts at the level you give.
- `pmod_analogue()` makes the pin analogue by itself. For a switch there again, call `pmod_input()`.

## The rules

- **Never more than 3.3 V, on any pin.** They go straight to the chip, with nothing between: 5 V from the console's own parts may break it.
- **Nobody drives a pin that something else drives.** Look at what is connected before `pmod_output()`.
- **A LED needs its resistor**, 330 ohms as the board's own; a motor or a relay needs its own power and a transistor.
- **Not in the start**: the 6507 is waiting ([serving](serving.md#the-rules)). In the first turn of `.poll`.
- **Every start of an app lets the pins go**, as inputs, low: also SELECT, which leaves for the menu by a reboot. What you connect must be
  safe like that.
- **With a switch, `PMOD_UP` and ground**, not `PMOD_DOWN` and 3.3 V. In the chip's version A2 an input that is pulled down by the
  chip, or by nothing, may stay high once it was high (RP2350-E9 in Raspberry Pi's datasheet): there it needs a resistor to ground, 8.2 kilohms at most.
- **Never the chip's own calls on other pins**: the console's bus is on them.

## In your game's host test

```c
#include "include/pmod.h"

static bool level[PMOD_PINS + 1];
void pmod_input(uint32_t pin, PmodPull pull) { level[pin] = pull == PMOD_UP; }
bool pmod_get(uint32_t pin) { return level[pin]; }
void pmod_output(uint32_t pin, bool on) { level[pin] = on; }
void pmod_put(uint32_t pin, bool on) { level[pin] = on; }
uint32_t pmod_analogue(uint32_t pin) { return level[pin] ? PMOD_ANALOGUE_MAX : 0U; }
```

## On the emulator

Nothing is connected: an input reads its pull, an output its own level. It does not know that a pin made analogue is no digital one until
`pmod_input()`, where `pmod_get()` is false on the board. The analogue ones read what you say, GPIO 40 to 47 in order, from
`emu/adc.c`:

```sh
emu/emumd2600/tools/mdfw run --tv pal -O adc=0,0,0,0,2048
```

is the half of 3.3 V on GPIO 44, pin 2.

## What it costs

- **The image**, release builds on 2026-12-30, with the demo, against the same app before it: `.text` 212,684 to 213,772 bytes,
  `.rodata` 515,216 to 515,464, `.data` the same 13,888, `.bss` 22,832 to 23,196.
- **The chip**: the analogue converter, from the first `pmod_analogue()`. No PIO, DMA, interrupt or core 1.
- **Time**: a reading takes 2 microseconds, by the datasheet.

## How it is checked

1. **On emuMD2600**, in `make emu-check`, for PAL and NTSC (`pinned()` in `tests/emu/app_test.py`): the whole screen, after a script that makes
   pins of every kind and lets them go again, with a different voltage on each. The build that never chooses which one to read
   (`emu/one_reading.c`) must fail.
2. **On the board**, before the release: the eight pins, with nothing connected but what is there already.
