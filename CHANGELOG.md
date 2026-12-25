# Changelog

## v1.0.0 (unreleased)

The first version of the template for the SidecarTridge Multi-device for Atari 2600.

- **The developer tools**: build, flash and check the firmware through the Raspberry Pi Debug
  Probe (`tools/dev/flash.sh`, `tools/dev/swd.py`), capture its debug console
  (`tools/dev/console.py`), lint it (`tools/dev/tidy.sh`) and measure it; the host tests; the
  2600 programs assembled and checked on emuMD2600's Stella for PAL and NTSC; one command
  for every check (`make check`).
- **An app Booster installs and launches**: linked at the app slot with Booster's boot stage 2,
  the power-on check first in `main()`, the way back to Booster; the UF2 and its descriptor in
  `dist/` (`./build.sh`); the DEV APP's build sent to Booster over Wi-Fi (`make deploy`).
- **A ROM served first**: the bus engine taken from vcs-rom-emulator serves the hand-over test
  ROM about 0.4 ms after a cold power-on, with its bench test and boot trace; the start shown on
  the EMUL LED (steady when the app serves, an error code blinked when it cannot start).
- **The hand-over**: before every reboot with a console running, the console waits in its own
  RAM while the board reboots, back to Booster or into the app with a kept word choosing what it
  serves; no power cycle.
- **PAL and NTSC in one image**: both builds of every ROM linked, and the console's standard read
  from Booster's `TV_STANDARD` setting before serving (PAL when absent); each standard's figures
  as data; the emulator checks both, and a frame timer from the other standard fails its check.
  NTSC is checked on the emulator and the bench only.
- **The frame**: the board follows the console's frames one by one (`frame.h`), counts the ones it
  missed and measures their length; the page of the ROM where the two sides signal each other is
  written down once (`markpage.h`) and every ROM checked against it.
- **The capture**: the 2600 sends the board bytes by reading addresses, and the board answers in
  the ROM it serves; core 1 takes the bytes. Its demo is a rainbow that moves while every byte
  comes back. `channel_check.py` checks that a ROM sends whole commands and nothing else.
- **The command channel**: an app adds commands of its own with one function (`commands.h`), and the 2600 sends
  them and looks at the answers with four macros (`command.inc`). Its demo shows what the 2600 read of an answer,
  and why a command must be safe to do twice.
- **The input windows**: the joysticks, the fire buttons and the console's switches reach the board once
  a frame, a whole set or none (`input.h`). Its demo lights a band for each input held, drawn by the
  board.
- **Bank switching**: a program of 8 banks of 4 KB, switched by core 1, and a function of the app's
  called once a frame while nothing switches (`banks.h`). Its demo draws a band from each bank, in
  colours the board writes into their code. `banks_check.py` checks a ROM's banks and how it switches,
  and `make sram-check` that core 1's code and its tables are not in flash.
- **The menu**: the app's first screen lists its demos; the joystick chooses, fire starts. A demo is an
  entry in a table (`demos.h`), and SELECT, the board's or the console's, goes back to the menu, with the
  cursor where it was, and from there to Booster. The joystick's code is Booster's.
- **Text**: twelve lines of 32 or 12 columns, with one call (`text.h`). Core 1 keeps them on the TV while
  the app is busy. Its demo shows both widths, the time and the joystick. The generator and the font are
  vcs-rom-emulator's, the 32 columns' code PlusCart's.
- **The framebuffer**: a picture of 40 cells by 113 rows (95 on NTSC), a colour a row, drawn in C and shown
  by the 2600's playfield, a new one every frame (`fb.h`). Its demo shows the time it took, and what a
  picture put in too late looks like. The kernel is vcs-rom-emulator's.
- **Snake**: a whole game in C on the framebuffer, at the same speed on PAL and on NTSC, with three sounds
  (`docs/games.md`). A picture now carries the sound that the 2600 plays with it (`fbPicture.sound`), for any app.
- **An app of your own**: `examples/hello/apply.sh` takes the demos out and leaves a small game with its checks,
  for a person and for an agent to start from (`docs/your-game.md`), and `--undo` brings the demos back. `make check` tries it on a
  copy.
- **The board's buttons**: SELECT goes one level up from every demo, through the hand-over, and held
  10 s it is a factory reset, as on the Atari ST (`select.h`); UP and DOWN are the app's.
- **The app checked with no board**: its own C runs as the cartridge of a console in emuMD2600
  (`make emu-check`, in `make check`), for PAL and NTSC: what it serves, the settings, the
  hand-over and the ways it refuses to start. The board and the console are for before a release.
