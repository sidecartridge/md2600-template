# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# tools/dev/gdb/vcsrom.gdb at commit e8574f6, unchanged.
# This firmware's own GDB commands, loaded by `tools/dev/swd.py gdb`.
# Plain GDB command language: the arm-none-eabi-gdb in use may have no Python.

# vcs-state: the firmware's state variables.
define vcs-state
  printf "  vcsromHeartbeat  %u\n", vcsromHeartbeat
end
document vcs-state
The firmware's state variables (the heartbeat for now).
end
