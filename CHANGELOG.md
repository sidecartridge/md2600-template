# Changelog

## v1.0.0 (unreleased)

The first version of the template for the SidecarTridge Multi-device for Atari 2600.

- **The developer tools**: build, flash and check the firmware through the Raspberry Pi Debug
  Probe (`tools/dev/flash.sh`, `tools/dev/swd.py`), capture its debug console
  (`tools/dev/console.py`), lint it (`tools/dev/tidy.sh`) and measure it; the host tests; the
  2600 programs assembled and checked on the Gopher2600 emulator for PAL and NTSC; one command
  for every check (`make check`).
- **A minimal firmware** (`rp/src`) that touches no cartridge bus pin, for the tools to run on.
