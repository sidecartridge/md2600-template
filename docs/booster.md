# The app under Booster: the boot path

Booster installs this app from its UF2, launches it, and gets the console back from it. This page
is what an app must do for that, how a developer gets a build onto the board, and what it costs.
Booster's own account, with its measurements, is its page
[The boot, the launch and the way back](https://github.com/sidecartridge/rp2350-booster-bootloader/blob/4954b89/docs/boot.md).

## What it is

The board's 16 MB flash holds the app at `0x10000000` (the app slot, 8 MB) and Booster at
`0x10800000`. At every power-on the boot ROM starts whatever is in the slot. So the app starts
first, and decides at once whether Booster runs instead: that is **the power-on check**.

- **Choose it always**: every app made from this template is started this way. There is no other
  way onto a board with Booster.

## The interface

`rp/src/include/poweron.h` (Booster's, taken unchanged):

- `poweronCheck(CURRENT_APP_UUID_KEY)`: first thing in `main()`. It answers `POWERON_RUN_APP`, or
  why Booster runs instead: SELECT held (`POWERON_SELECT`), Booster's flag set by the app's own
  way back (`POWERON_FLAG`), no global settings (`POWERON_NO_SETTINGS`), another app or Booster
  selected (`POWERON_NOT_SELECTED`).
- `poweronJumpToBooster()`: on any answer but `POWERON_RUN_APP`. It returns only when no Booster
  is in flash.
- `poweronTvStandard()` and `poweronSettingValue(key)`: the global settings read in place, safe
  before serving: the TV standard, the one the user forces or the console's as Booster last measured it ([PAL and
  NTSC](pal-and-ntsc.md)), and any other setting. An app never writes them; it
  erases them only for [the factory reset](buttons.md).
- `poweronSetFlag()` then `watchdog_reboot(0, 0, 0)`: the way back. The next start finds the flag
  and enters Booster, by the same path as a power-on with SELECT held.

`rp/src/main.c` does exactly this. The board's SELECT asks for the way back ([the
buttons](buttons.md)), and `vcsromBackToBooster` does over SWD.

The app's UUID is `CURRENT_APP_UUID_KEY`, from `APP_UUID_KEY` in the environment (`build.sh`
passes it), by default the developer API's DEV APP, `44444444-4444-4444-8444-444444444444`. It is
what Booster selects the app by, and what its descriptor names.

## The rules

- **Decide before anything else.** The check comes before the app serves a byte, starts a core,
  or touches a pin but SELECT's: an app that served and then jumped could give the 6507 its reset
  vector from a ROM that changes under it.
- **Write no flash before serving.** A sector takes 64 ms; the 6507 reads its reset vector about
  15 ms after the board serves.
- **Keep large static RAM out of crt0's work** (on the heap, or `__uninitialized_ram`): crt0 runs
  on the boot ROM's slow clock, before the app can serve.
- **Use no watchdog scratch register but Booster's flag** (scratch 1). Never read the slot past
  the app's own image: Booster's copy leaves whatever lay there.
- **The image:** linked at `0x10000000`, with Booster's boot stage 2 (`rp/src/boot2_xosc.S`: the
  crystal started at the image's entry, XIP restored after a flash write;
  `PICO_EMBED_XIP_SETUP=1`), and the SDK's image definition left in place. Booster takes a UF2 of
  RP2350 Arm-S blocks that start at `0x10000000` and run on with no gap, 8 MB at most:
  `tools/uf2_check.py` checks a UF2 the same way.

## The start on the EMUL LED

Every app made from this template shows its start on the board's EMUL (green) LED, so a start can
be told apart with no probe and no console (`rp/src/include/startup.h`):

- **On, steady**: the app started and serves its ROM (`startup_ok()`, once serving).
- **An error code**: the app could not start. It blinks the code's number of short blinks
  (200 ms on, 200 ms off), pauses 1.5 s, and again, for ever (`startup_fail(code)`). The code is
  also in `vcsromStartupError` over SWD (`swd.py word vcsromStartupError --elf ELF`).

| Blinks | Code | What happened |
| --- | --- | --- |
| 1 | `STARTUP_NO_BOOSTER` | The power-on check said Booster runs instead, but no Booster is in flash: nothing is served |
| 2 | `STARTUP_NO_ENGINE` | The bus engine did not start: nothing is served |
| 3 | `STARTUP_NO_BANKS` | The [bank switching](bank-switching.md) did not start, only bank 0 is served; or [the streaming](text.md#twelve-lines-streamed) did not |

Nothing else in the critical path drives the LEDs; driving them as part of an app is a sample of
its own. A new error an app can meet at its start gets the next number here.

## Getting a build onto the board

- **The development loop**: deploy the DEV APP once (`make deploy`, below, or launch it from
  Booster's Apps page), so that it is the selected app; from then on, flash each new build through
  the Debug Probe (`tools/dev/flash.sh debug` or `release`) as often as needed. The probe's reset
  starts the slot, the power-on check finds the app selected, and it runs: Booster is not entered
  again. Only the way back, SELECT at power-on, or a launch from Booster leaves the loop; launching
  the DEV APP again writes the upload kept on the card over the probe's build.
- **With the probe, before any deploy**: `tools/dev/flash.sh debug` writes the slot. Then launch
  the DEV APP from Booster's Apps page: with no upload on the card, Booster boots what is in the
  slot.
- **Over Wi-Fi, with no probe**: `./build.sh sidecartridge_vcs_16mb_rp2350b release
  44444444-4444-4444-8444-444444444444`, then `make deploy` (or `make deploy DEVICE=<address>`).
  The upload is kept on the card and written into the slot at every launch of the DEV APP, until
  the DEV APP is deleted. Booster's developer API answers only while Booster is on the
  Development catalogue with the DEV APP installed; its page is Booster's
  [Developer deploy API](https://github.com/sidecartridge/rp2350-booster-bootloader/blob/8918a56/docs/DEPLOY-API.md).
- **For a catalogue**: `./build.sh <board> <release|debug> <app_uuid>` leaves
  `dist/<app_uuid>-<version>.uf2` and `dist/<app_uuid>.json`, the descriptor from `desc/app.json`
  with its UUID, version, binary address (`APP_BINARY_URL`) and MD5 filled in. Its fields, and
  how to make your app's: [the descriptor](../desc/README.md).

## What it costs

Measured on the board on 2026-12-20, this firmware:

- **The check**: 61 µs (63 to 66 on 2026-12-25) from `main()` to its answer when the app is the selected one
  (`vcsromPoweronUs - vcsromMainUs`); Booster measured 22-60 µs for its three answers.
- **The image**: release `.text` 6,032 bytes against 4,704 without the check and the boot stage 2;
  `.bss` 528 against 512; the deepest stack from `main()` 72 bytes against 32.

## How it is checked

`make emu-check` runs the check's answers on emuMD2600: the app selected, SELECT held, another app
selected, no settings, and no Booster in flash. On the bench, the board on USB with Booster's
factory image (the levels are in [How a change is checked](verification.md)):

1. Flashed into the slot while another app is selected: the app hands over to Booster before it
   prints anything.
2. Launched from Booster as the DEV APP: the check answers `POWERON_RUN_APP` and the heartbeat
   moves (`swd.py word vcsromPoweronReason --elf ELF`, no halt).
3. The way back asked over SWD (`swd.py word vcsromBackToBooster --set 1 --elf ELF`): Booster runs.
4. SELECT held through a power-on, with the app selected: Booster runs.
5. `make deploy`: the slot then matches the build byte for byte (`swd.py verify ELF`).
6. After the deploy, new builds flashed through the probe one after another: each runs as the
  selected app, with no Booster in between.

Until the store lists a DEV APP for the 2600, it is installed from a catalogue of one's own:
Booster's test server (its `tools/dev/testserver.py`) serving the build, entered as the custom
catalogue on Booster's Config page; then the Development catalogue opens the developer API.
