# The radio: joining Wi-Fi

Your app joins the network that the player set up in Booster, while the TV goes on.

- **Use it** for what lives elsewhere: high scores, levels of the day, the time, another player.
- **Do not** make a game need it. Many boards never see a network, and the console has to play all the same.

## The demo

`rp/src/radiodemo.c`, on [the text](text.md) that core 1 keeps on the TV by itself: the network's name, how the join goes, and then the
address and the signal. The seconds at the bottom never stop for a join, and a join that fails is tried again.

In [the menu](menu.md) it is "The radio", demo 20.

## The interface

`rp/src/include/wifi.h`, from your entry's `.poll`, on core 0:

```c
wifi_start();                          // once: the radio takes a second to start

if (wifi_poll() == WIFI_JOINED) {      // on every turn from then on
  // lwIP is yours; for a file there is docs/network.md
}
```

- **There is nothing to set up.** The name, the password, the country and a fixed address come from Booster's settings, read in place.
  The app has no screen for them, and never changes them.
- `wifi_poll()` says how it goes: `WIFI_JOINING`, `WIFI_JOINED`, or why not: `WIFI_NOT_SET_UP`, `WIFI_NOT_FOUND`, `WIFI_BAD_PASSWORD`,
  `WIFI_FAILED`, `WIFI_NO_ANSWER` after thirty seconds, `WIFI_NO_FIRMWARE`, `WIFI_NO_RADIO`. A join that ended badly is tried again ten
  seconds later.
- `vcsromWifi` has the address, the signal in dBm, and how long the start and the join took.

## The rules

- **`wifi_poll()` on every turn.** The radio's work and lwIP's callbacks run in it, and nowhere else. Nothing of lwIP is called from core 1,
  the page work or an interrupt.
- **`wifi_start()` under a screen that core 1 keeps**, once the app serves: [the banked text](text.md). It is the long wait.
- **There are short ones too.** Each new join gives the chip a dozen commands, and the signal one more every two seconds: the driver waits for
  every answer, up to a millisecond each as a rule. So join before the game starts, and in a game that draws every frame
  ([the framebuffer](framebuffer.md)) expect a late frame when the network goes away.
- **Tell the player** what `wifi_poll()` says, and go on without the network.
- **Never print the password**, on the TV or on the debug console: its captures are files.
- **Memory that may run out**: lwIP's buffers come from the heap, up to 13 KB with files moving. Its calls say so in their answer: look at it.
- **The radio's firmware is Booster's**, one copy in flash that every app reads (`cyw43_shared_firmware.h`). An app does not carry its own
  225 KB, and on a board without Booster 3 there is none: `WIFI_NO_FIRMWARE`.
- **Only 2.4 GHz networks**: the board does not see the others.
- **Leave as always**: the reboot switches the radio off.

## On the emulator

The app's own code joins through this computer's connection, whatever the password: its address is 10.0.2.15, and this computer is
10.0.2.2. `-O wifi=badauth`, `nonet` and `fail` are the joins that go wrong. The network's name comes from Booster's settings in a flash
image, `-O flash=FILE`, which also needs the header of the radio's firmware: `flash()` in `tests/emu/common.py` makes one, with `radio=True`.
Without it the demo says that there is no firmware. The radio itself, its start and its times are only on the board.

## What it costs

- **The image**, release builds on 2026-12-29, with the demo, against the same app before it: `.text` 81,808 to 124,460 bytes,
  `.rodata` 457,940 to 466,404, `.data` 13,512 to 13,848, `.bss` 17,800 to 22,256. lwIP's buffers, 21 KB more, are RAM that is not
  cleared before the app serves (`lwipopts.h`).
- **The chip**: 6 instructions and a state machine of pio2, two DMA channels, GPIO 23, 24, 25 and 29, and an interrupt, once it starts.
- **Core 0's stack**: about 1.5 KB at the deepest, by the compiler's own figures (`stackdepth.py`), and lwIP's callbacks on top.
- **Time**: vcs-rom-emulator measured [0.8 s](https://github.com/sidecartridge/vcs-rom-emulator/blob/ac5a887/docs/peripherals.md#the-wi-fi)
  for the start, with the same radio. What `wifi_poll()` takes is measured before the release: `vcsromWifi.pollMaxUs`.

## How it is checked

1. **On the host**: `tests/host/test_wifi.c`, with a radio that answers what the test says: each way that a join ends, the network that goes
   away and comes back, and all that Booster's settings may have.
2. **On the emulator**, PAL and NTSC, in `make emu-check`: the app's own lwIP joins, and the address on the TV; a fixed address; every reason
   not to join, and the join ten seconds later. `emu/blocking_wifi.c`, which waits for the join, must fail: the main loop is away.
3. **On the board**, before the release: a real network, its signal, the times, and a wrong password.
