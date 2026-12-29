# LEDs: the board says something with no TV

The board has two LEDs, EMUL and VOL. EMUL says that [the app started](booster.md#the-start-on-the-emul-led). VOL is yours: a
file being read, a player who joined, an error in the middle of a game.

- **Use them** for what you want to see with the TV off or the console's picture broken.
- **Do not** for what the player needs: the board is in the console, and they look at the TV.

## The demo

`rp/src/ledsdemo.c`: up and down choose what VOL says: nothing, on, a flash every second, a flash or three blinks when you press
fire. EMUL is on, and goes dark for a moment every second: the main loop runs.

In [the menu](menu.md) it is "The LEDs", demo 17.

## The interface

`rp/src/include/leds.h`:

```c
leds_init();                           // once, in the first turn of the app
leds_set(LED_EMUL, true);              // it was on: leds_init() puts both out

leds_poll();                           // in every turn: it ends the flashes
leds_set(LED_VOL, true);               // on, or off with false
leds_activityPulse(LED_VOL);           // a flash of 25 ms
leds_startCountSequence(LED_VOL, 3);   // three blinks of 200 ms
```

A flash asked again before its end lasts longer; during a count of blinks it is not seen. `leds_set()` ends either. **Both end with
the LED dark**, though it was on before.

## The rules

- **Not before the app runs.** The first calls go in your entry's `.poll`, not in its `.start` or in `main()`: until
  then EMUL is the start's, and a start that fails blinks its error there.
- **Leave EMUL on**, and use only `leds_set()` with it. An app may put it out for a moment, as the demo does. Dark, it says that
  nothing started; a count of blinks looks like a start's error code.
- **Never wait for a light.** A `sleep_ms()` in the main loop loses the console's frames: ask for the flash, and `leds_poll()` ends it.
- **From the main loop only**: not from core 1, an interrupt or the page work.
- **`leds_poll()` goes in `.poll`**, which runs on every turn. `.frame` runs only while the console sends its frames: with the
  picture broken, a flash would not end.

## In your game's host test

`tests/host/test_game.c` builds your game with no board, so it gives the functions that the game calls:

```c
#include "include/leds.h"

static bool lit[LED_COUNT];
void leds_init(void) { lit[LED_EMUL] = lit[LED_VOL] = false; }
void leds_set(uint32_t led, bool on) { lit[led] = on; }
void leds_activityPulse(uint32_t led) { lit[led] = false; }
void leds_startCountSequence(uint32_t led, uint32_t count) { lit[led] = count == 0U && lit[led]; }
void leds_poll(void) {}
```

## What it costs

- **The image**, release builds on 2026-12-29, with the demo, against the same app before it: `.text` 39,436 to 40,516 bytes,
  `.rodata` 421,464 to 421,712, `.data` 10,976 to 11,048, `.bss` 12,508 to 12,548.
- Two pins, GPIO 4 and 5. No PIO, DMA, interrupt or core 1.

## How it is checked

All in `make check`:

1. **On the host**: `tests/host/test_leds.c`, how long each light is, what ends it, and that one LED does not touch the other.
2. **On emuMD2600**, for PAL and NTSC (`leds_lit()` in `tests/emu/app_test.py`): each change of both LEDs at its time, while the
   joystick goes through what VOL says, and no frame missed. The build that waits for a flash's end (`emu/waiting_led.c`) must
   fail.
