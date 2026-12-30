#!/usr/bin/env python3
"""
swd — read, check and drive the running RP2350B of the SidecarTridge
Multi-device for Atari 2600 through the Raspberry Pi Debug Probe.

Single-file, stdlib-only (Python >= 3.10). Runs OpenOCD with the CMSIS-DAP
probe and target/rp2350.cfg for each command. It never uses the firmware's
own services: memory is read through the debug port while the CPU keeps
running, so it works on a release build as on a debug one, and on a hung RP.
Ported from sidecartos's tools/dev/swd.py, keeping its generic commands.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/swd.py at commit ec99bee. Changed: the app is `rp` (its ELFs
rp-<type>-<build id>.elf), and Booster is known at its own flash origin, so
`program` writes the app and Booster in one run and `build-id` finds either;
`build-id` with no ELF passes when one of the two matches. Added from
rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
tools/dev/swd.py at commit 417a118: `bootsel`. Added here: `stack`. The vcsrom* symbols and
gdb/vcsrom.gdb are kept: this firmware keeps those names. `state`, `bench`,
`trigger`, `handover` and `margin` read the bus engine's symbols, so they work
once the firmware serves a ROM.

Usage:
    python3 tools/dev/swd.py running ELF [--timeout S]
    python3 tools/dev/swd.py verify ELF...
    python3 tools/dev/swd.py build-id [ELF ...]
    python3 tools/dev/swd.py read ADDRESS LENGTH OUTFILE
    python3 tools/dev/swd.py word SYMBOL|ADDRESS [--elf ELF]
    python3 tools/dev/swd.py program ELF
    python3 tools/dev/swd.py reset
    python3 tools/dev/swd.py bootsel
    python3 tools/dev/swd.py resume
    python3 tools/dev/swd.py board
    python3 tools/dev/swd.py crash [--elf ELF]
    python3 tools/dev/swd.py heap [--elf ELF] [--watch SECONDS] [--csv FILE]
    python3 tools/dev/swd.py stack [--elf ELF] [--mark]
    python3 tools/dev/swd.py postmortem [--elf ELF] [--leave-halted]
    python3 tools/dev/swd.py pio
    python3 tools/dev/swd.py clock
    python3 tools/dev/swd.py state
    python3 tools/dev/swd.py bench --not-in-console
    python3 tools/dev/swd.py margin [--dwell S] [--max DIV]
    python3 tools/dev/swd.py gdb [--script F] [--ex CMD] [--seconds S] [--elf ELF]

`running` waits until the vector table register (VTOR) holds the ELF's RAM
vector table, which the SDK's runtime init installs, and core 0 is not
halted: the RP runs that build past its startup code. `verify` compares the
flash with the ELF. `build-id` reads the `release_build_id` string from
flash; with no ELF it tries the cached ELFs in tools/dev/builds/elf.
`program` flashes the ELF and resets the chip; `reset` only resets it;
`bootsel` resets it into the boot ROM's BOOTSEL mode (USB), for picotool,
with no button; `resume` releases both cores after a debugger left them
halted. `word`
reads one 32-bit word, at an address or at a symbol of the running build.

`board` says which RP2350 package it is (this board is the QFN-80 RP2350B),
which build runs, and its build ID. `crash` explains the last reset: the
power manager's reset causes, the watchdog's reason and its scratch
registers (scratch 4-7 the SDK's reboot vector), resolving code addresses to
source lines. `heap` reads newlib's malloc state. `stack --mark`
writes a mark in the lowest three quarters of core 0's stack, which the main loop
does not reach by itself (never while the app fetches a file), and `stack` says later how deep it was used. `postmortem` halts the RP,
prints both cores' backtraces, registers and the firmware's state variables
through GDB, then resumes it. Halting stops the cores, not the cartridge
bus: PIO and DMA keep serving the ROM. `pio` lists the running state
machines; `clock` the system clock, core voltage and flash interface.
Commands that need symbols use the cached ELF of the running build whose
build ID the RP carries, unless --elf is given.

Three rules, from the siblings:

- No OpenOCD work area except while writing flash. OpenOCD's RP2350 work
  area, 64 KB at 0x20010000, can land on SRAM the live ROM image uses.
  Every run that does not write flash disables it: `verify_image` then
  compares on the host.
- Reset through the watchdog, never with OpenOCD's `reset`: a watchdog-style
  reset restarts both cores together and leaves PIO and DMA stopped, as a
  power-on does.
- Flash only with both cores halted and every PIO state machine and DMA
  channel stopped: halting the cores does not stop the cartridge bus.

OpenOCD is $OPENOCD, `openocd` on PATH, or ../pico/openocd/src/openocd; its
scripts come from $PICO_OPENOCD_PATH. Close any VS Code debug session first:
only one program can use the probe.

Exit codes: 0 success, 1 error, 2 usage, 3 the check failed (not running,
flash differs, no build ID).
"""

from __future__ import annotations

import argparse
import ast
import glob
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
ELF_CACHE = os.path.join(HERE, "builds", "elf")

CORES = ("rp2350.cm0", "rp2350.cm1")
VTOR = 0xE000ED08
DHCSR = 0xE000EDF0
DHCSR_S_HALT = 1 << 17
DHCSR_RELEASE = 0xA05F0000  # DBGKEY; clears C_HALT and C_DEBUGEN
BUILD_ID_SYMBOL = "release_build_id"

# RP2350 register map (pico-sdk src/rp2350/hardware_regs).
PSM_WDSEL = 0x40018008
PSM_WDSEL_ALL_BUT_OSCILLATORS = 0x01FFFFF3  # what watchdog_reboot() selects
WATCHDOG_CTRL = 0x400D8000
WATCHDOG_CTRL_TRIGGER = 0x80000000
DMA_BASE = 0x50000000
DMA_CHANNELS = 16
DMA_AL1_CTRL = 0x10      # CTRL alias that does not trigger the channel
DMA_CHAN_ABORT = 0x50000464
PIO_CTRL = (0x50200000, 0x50300000, 0x50400000)
# TIMER0 and TIMER1 DBGPAUSE: both timers stop while a core is halted in
# debug unless cleared (0x7 after every reset).
TIMER_DBGPAUSE = (0x400B002C, 0x400B802C)
RESETS_RESET = 0x40020000
RESETS_DMA_BIT = 1 << 2
RESETS_PIO_BITS = (1 << 11, 1 << 12, 1 << 13)  # PIO0, PIO1, PIO2

# Where each image starts in flash: the app at the SDK's default, where
# Booster launches it, and Booster in its own region. The cached ELFs are
# named <app>-<type>-<build id>.elf.
APP_FLASH = {"rp": 0x10000000, "booster": 0x10800000}

SYSINFO_CHIP_ID = 0x40000000
SYSINFO_PACKAGE_SEL = 0x40000004  # 1 = QFN-60 (RP2350A), 0 = QFN-80; wrong on A2
OTP_NUM_GPIOS = 0x40130030        # OTP row 0x18, ECC window: 30 = QFN-60, 48 = QFN-80
WATCHDOG_REASON = 0x400D8008      # followed by SCRATCH0-7
POWMAN_CHIP_RESET = 0x4010002C
CHIP_RESET_CAUSES = (            # POWMAN CHIP_RESET HAD_* bits
    (1 << 28, "watchdog (RSM)"), (1 << 27, "SYSRESETREQ (hazard)"),
    (1 << 26, "glitch detector"), (1 << 25, "switched-core power-down"),
    (1 << 24, "watchdog (switched core)"), (1 << 23, "watchdog (power manager)"),
    (1 << 22, "watchdog (power manager, async)"), (1 << 21, "debugger rescue"),
    (1 << 19, "debug port reset request"), (1 << 18, "RUN pin low"),
    (1 << 17, "brown-out"), (1 << 16, "power-on"))
SDK_REBOOT_MAGIC = 0xB007C0D3    # watchdog_reboot() with a PC: scratch 4
# The boot ROM's one-shot watchdog boot types (RP2350 datasheet, "Watchdog
# Boot Vector"): SCRATCH4 and SCRATCH7 the magic, SCRATCH5 the entry point
# (the magic again, for a boot type) XORed with -magic, SCRATCH6 the type,
# SCRATCH2 and SCRATCH3 its two parameters. The boot ROM clears SCRATCH4.
WATCHDOG_SCRATCH2 = 0x400D8014
WATCHDOG_BOOT_XOR = 0x4FF83F2D
WATCHDOG_BOOT_BOOTSEL = 2
GDB_PORT = 3333
# The firmware's state, printed by postmortem when the ELF has them.
POSTMORTEM_VARIABLES = ("vcsromHeartbeat", "vcsromLive", "vcsromReadyUs",
                        "vcsromBenchRequest", "vcsromBench")
# The cartridge's data bus, D0-D7 (board header DATA_GPIO_BASE, 8 pins).
DATA_GPIOS = range(32, 40)
PADS_BANK0 = 0x40038000         # GPIOn pad control at +4 + 4n
PADS_OD = 1 << 7                # output disable
RESETS_PADS_BANK0_BIT = 1 << 9
ATOMIC_SET = 0x2000             # register alias that sets the bits written


class SwdError(Exception):
    pass


def openocd_command(work_area: bool = False, core0_only: bool = False) -> list[str]:
    ocd = os.environ.get("OPENOCD") or shutil.which("openocd")
    if not ocd:
        local = os.path.join(REPO, "..", "pico", "openocd", "src", "openocd")
        if os.access(local, os.X_OK):
            ocd = local
    if not ocd:
        raise SwdError("no openocd: set OPENOCD")
    cmd = [ocd]
    scripts = os.environ.get("PICO_OPENOCD_PATH") or os.path.join(
        os.path.dirname(os.path.realpath(ocd)), "..", "tcl")
    if os.path.isfile(os.path.join(scripts, "interface", "cmsis-dap.cfg")):
        cmd += ["-s", scripts]
    if core0_only:
        # Core 0 alone, without the SMP pairing: halt and resume act on it only.
        cmd += ["-c", "set USE_CORE cm0"]
    cmd += ["-f", "interface/cmsis-dap.cfg", "-f", "target/rp2350.cfg",
            "-c", "adapter speed 5000"]
    # The default work area (64 KB at 0x20010000) can land on SRAM the live
    # ROM image uses. Only a flash write, with the cores halted and the bus
    # stopped (quiesce_commands) and a reset after, may use it.
    if not work_area:
        cmd += ["-c", f"{CORES[0]} configure -work-area-size 0"]
    return cmd


# The debug port can drop for a moment, for example while the firmware changes
# the clock and core voltage early in boot. OpenOCD then reports one of these.
TRANSIENT = re.compile(r"Failed to read memory|Error connecting DP|"
                       r"Examination failed|DP initialisation failed")
ATTEMPTS = 4


# What a flash-guarded run (flash_guard) echoes: how it found core 0, and that
# it reached its last command, the one after its resume.
GUARD_FOUND = re.compile(r"^swd_was_halted=([01])\s*$", re.M)
GUARD_END = "swd_guard_done"


def release_core0() -> bool:
    """Take core 0 out of a debug halt, a halt request still pending included,
    and out of debug mode, in a run of its own. DHCSR is written, not
    `resume`: OpenOCD refuses it for a target it holds as running. True when
    core 0 then reads as running."""
    args = openocd_command(core0_only=True) + [
        "-c", "init", "-c", f"targets {CORES[0]}",
        "-c", f"mww 0x{DHCSR:08x} 0x{DHCSR_RELEASE:08x}",
        "-c", f"mdw 0x{DHCSR:08x}", "-c", "exit"]
    proc = subprocess.run(args, capture_output=True, text=True)
    m = re.search(rf"0x{DHCSR:08x}:\s+([0-9a-fA-F]{{8}})",
                  proc.stdout + proc.stderr)
    return (proc.returncode == 0 and m is not None
            and not int(m.group(1), 16) & DHCSR_S_HALT)


def openocd(*commands: str, check: bool = True, work_area: bool = False,
            core0_only: bool = False) -> str:
    """Run OpenOCD with `init`, the commands and `exit`; return its output.
    A run that failed on a transient debug-port error is repeated.

    OpenOCD ends a run at the first command that fails, so a flash-guarded
    run (`core0_only`) that fails after its halt never reaches its resume: a
    `verify_image` that finds a difference, a read, a halt that times out.
    Core 0 is then released here, before a repeat reads it as halted by
    someone else and leaves it so."""
    args = openocd_command(work_area, core0_only) + ["-c", "init"]
    for c in commands:
        args += ["-c", c]
    args += ["-c", "exit"]
    owed = False  # a guarded run halted core 0 and did not resume it
    for attempt in range(ATTEMPTS):
        proc = subprocess.run(args, capture_output=True, text=True)
        out = proc.stdout + proc.stderr
        if core0_only:
            found = GUARD_FOUND.search(out)
            if found and found.group(1) == "0" and GUARD_END not in out:
                owed = True
            if owed:
                owed = not release_core0()
        failed = proc.returncode != 0 or "Failed to read memory" in out
        if not (failed and TRANSIENT.search(out)) or attempt == ATTEMPTS - 1:
            break
        print(f"swd: transient debug-port error, retrying ({attempt + 1}/"
              f"{ATTEMPTS - 1})", file=sys.stderr)
        time.sleep(0.5)
    for _ in range(ATTEMPTS - 1):
        if not owed:
            break
        time.sleep(0.5)
        owed = not release_core0()
    if owed:
        raise SwdError("a flash read left core 0 halted and it could not be "
                       "released: run swd.py resume")
    if check and proc.returncode != 0:
        lines = [l for l in out.splitlines()
                 if l.startswith("Error") and "algo" not in l]
        raise SwdError("openocd failed: " + (" / ".join(lines[-3:]) or
                                             out.strip()[-300:]))
    return out


# Reading the flash's memory-mapped window over SWD while the firmware erases
# or programs the flash wedges the QMI: the bootrom drives the flash in direct
# mode then, and a debug read landing meanwhile left the direct transfer BUSY
# for good, the firmware stuck in the bootrom with interrupts off (seen on
# sidecartos, whose firmware writes its flash at run time). So a read that
# touches the window first halts core 0, the only one that writes the flash,
# waits until the QMI is
# out of direct mode, reads, and resumes it as it was. The guarded run attaches
# to core 0 alone (USE_CORE): with the SMP pairing, halt and resume act on both
# cores and left core 1 halted.
QMI_DIRECT_CSR = 0x400D0000  # bit 0: direct mode enabled
XIP_WINDOW = (0x10000000, 0x20000000)


def touches_flash(ranges) -> bool:
    return any(a < XIP_WINDOW[1] and a + max(n, 1) > XIP_WINDOW[0]
               for a, n in ranges)


def flash_guard(commands: list[str]) -> list[str]:
    """`commands` wrapped so they run with core 0 halted outside a flash
    operation. Run them with `openocd(..., core0_only=True)`, which reads the
    two echoes to release core 0 when the run fails before its resume."""
    return [
        f"targets {CORES[0]}",
        "set swd_was_halted [expr {([lindex [read_memory 0x%08x 32 1] 0] >> 17)"
        " & 1}]" % DHCSR,
        'echo "swd_was_halted=$swd_was_halted"',
        "if {!$swd_was_halted} { halt 100 }",
        "set swd_ok 0",
        "for {set i 0} {$i < 100} {incr i} { if {([lindex [read_memory "
        "0x%08x 32 1] 0] & 1) == 0} { set swd_ok 1; break }; resume; "
        "sleep 10; halt 100 }" % QMI_DIRECT_CSR,
        "if {!$swd_ok} { if {!$swd_was_halted} { resume }; "
        "error \"the flash stays in direct mode: not read\" }",
        *commands,
        f"targets {CORES[0]}",
        "if {!$swd_was_halted} { resume; mww 0x%08x 0x%08x }"
        % (DHCSR, DHCSR_RELEASE),
        f"echo {GUARD_END}",
    ]


def read_word(address: int, core: str = CORES[0]) -> int:
    cmds = [f"targets {core}", f"mdw 0x{address:08x}"]
    guarded = touches_flash([(address, 4)])
    out = openocd(*(flash_guard(cmds) if guarded else cmds), core0_only=guarded)
    m = re.search(rf"0x{address:08x}:\s+([0-9a-fA-F]{{8}})", out)
    if not m:
        raise SwdError(f"cannot read 0x{address:08x}")
    return int(m.group(1), 16)


def read_memory(address: int, length: int) -> bytes:
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "dump.bin")
        cmds = [f"dump_image {path} 0x{address:08x} {length}"]
        guarded = touches_flash([(address, length)])
        openocd(*(flash_guard(cmds) if guarded else cmds), core0_only=guarded)
        with open(path, "rb") as f:
            data = f.read()
    if len(data) != length:
        raise SwdError(f"read {len(data)} of {length} bytes")
    return data


def elf_symbols(elf: str, *names: str) -> dict[str, tuple[int, int]]:
    """Address and size of each named symbol present in the ELF."""
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        raise SwdError("arm-none-eabi-nm not on PATH")
    out = subprocess.run([nm, "-S", elf], capture_output=True, text=True,
                         check=True).stdout
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3] in names:
            found[parts[3]] = (int(parts[0], 16), int(parts[1], 16))
        elif len(parts) == 3 and parts[2] in names:
            found.setdefault(parts[2], (int(parts[0], 16), 0))
    return found


def elf_app(elf: str) -> str:
    """The app name ('rp' or 'booster'), from where the image starts in
    flash."""
    start = elf_symbols(elf, "__flash_binary_start").get("__flash_binary_start")
    for app, address in APP_FLASH.items():
        if start and start[0] == address:
            return app
    raise SwdError(f"{elf}: does not start where this firmware does")


def elf_build_id(elf: str) -> str | None:
    """The build ID string stored in the ELF file itself."""
    sym = elf_symbols(elf, BUILD_ID_SYMBOL).get(BUILD_ID_SYMBOL)
    if not sym:
        return None
    headers = subprocess.run(["arm-none-eabi-objdump", "-h", elf],
                             capture_output=True, text=True, check=True).stdout
    for m in re.finditer(r"^\s*\d+\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)",
                         headers, re.M):
        name, size, vma = m.group(1), int(m.group(2), 16), int(m.group(3), 16)
        if vma <= sym[0] < vma + size:
            with tempfile.TemporaryDirectory() as tmp:
                path = os.path.join(tmp, "section.bin")
                subprocess.run(["arm-none-eabi-objcopy", "-O", "binary",
                                f"--only-section={name}", elf, path],
                               check=True)
                with open(path, "rb") as f:
                    f.seek(sym[0] - vma)
                    data = f.read(sym[1])
            return data.split(b"\0", 1)[0].decode("ascii", errors="replace")
    return None


def read_build_id(elf: str) -> str | None:
    """The build ID string in flash, at the address this ELF puts it."""
    sym = elf_symbols(elf, BUILD_ID_SYMBOL).get(BUILD_ID_SYMBOL)
    if not sym or sym[1] == 0:
        return None
    data = read_memory(sym[0], sym[1])
    return data.split(b"\0", 1)[0].decode("ascii", errors="replace")


def elf_head_in_flash(elf: str, length: int = 4096) -> bool:
    """True when the first bytes of the ELF's image are what flash holds. A
    build ID string alone can match a stale copy: a smaller build flashed over
    a larger one leaves the larger one's string intact past its own end. 4 KB,
    because the vector table and crt0 at the start are the same in every
    build type."""
    start = elf_symbols(elf, "__flash_binary_start").get("__flash_binary_start")
    if not start:
        return False
    headers = subprocess.run(["arm-none-eabi-objdump", "-h", elf],
                             capture_output=True, text=True, check=True).stdout
    sections = sorted((int(m.group(3), 16), int(m.group(2), 16), m.group(1))
                      for m in re.finditer(
                          r"^\s*\d+\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)",
                          headers, re.M))
    for vma, size, name in sections:
        if size and start[0] <= vma < start[0] + 0x20000:
            with tempfile.TemporaryDirectory() as tmp:
                path = os.path.join(tmp, "head.bin")
                subprocess.run(["arm-none-eabi-objcopy", "-O", "binary",
                                f"--only-section={name}", elf, path], check=True)
                with open(path, "rb") as f:
                    want = f.read(length)
            return read_memory(vma, len(want)) == want
    return False


def cached_elfs(app: str | None = None) -> list[str]:
    """Cached ELFs, newest first; only one app's when `app` is given."""
    pattern = f"{app}-*.elf" if app else "*.elf"
    return sorted(glob.glob(os.path.join(ELF_CACHE, pattern)),
                  key=os.path.getmtime, reverse=True)


def matching_elf(explicit: str | None, app: str = "rp") -> str:
    """The ELF given, or the cached ELF of `app` whose build ID the RP
    carries in flash."""
    if explicit:
        return explicit
    for elf in cached_elfs(app):
        expected = elf_build_id(elf)
        if (expected and read_build_id(elf) == expected
                and elf_head_in_flash(elf)):
            return elf
    raise SwdError(f"no cached {app} ELF matches the RP's build ID: "
                   "flash with tools/dev/flash.sh or pass --elf")


def running_elf(explicit: str | None) -> str:
    """The ELF given, or the cached ELF of whichever app runs: its RAM
    vector table is what VTOR holds and its build ID is the one in flash."""
    if explicit:
        return explicit
    vtor = read_word(VTOR)
    for elf in cached_elfs():
        table = elf_symbols(elf, "ram_vector_table").get("ram_vector_table")
        if not table or table[0] != vtor:
            continue
        expected = elf_build_id(elf)
        if (expected and read_build_id(elf) == expected
                and elf_head_in_flash(elf)):
            return elf
    raise SwdError(f"no cached ELF for the running app (VTOR 0x{vtor:08x}): "
                   "flash with tools/dev/flash.sh or pass --elf")


def resolve_address(elf: str, address: int) -> str:
    """`function at file:line` for a code address, or '' when not code."""
    if not (0x10000000 <= address < 0x11000000 or
            0x20000000 <= address < 0x20082000):
        return ""
    out = subprocess.run(["arm-none-eabi-addr2line", "-f", "-i", "-p", "-e",
                          elf, f"0x{address & ~1:08x}"],
                         capture_output=True, text=True).stdout.strip()
    return "" if out.startswith("??") else out.replace("\n", "; ")


def cmd_board(args: argparse.Namespace) -> int:
    out = openocd(f"mdw 0x{SYSINFO_CHIP_ID:08x}", f"mdw 0x{SYSINFO_PACKAGE_SEL:08x}",
                  f"mdw 0x{OTP_NUM_GPIOS:08x}",
                  f"mdw 0x{VTOR:08x}", f"targets {CORES[0]}", f"mdw 0x{DHCSR:08x}",
                  f"targets {CORES[1]}", f"mdw 0x{DHCSR:08x}")
    words = [int(w, 16) for w in re.findall(r"^0x[0-9a-f]{8}:\s+([0-9a-f]{8})",
                                           out, re.M)]
    if len(words) != 6:
        raise SwdError("cannot read the chip: " + out.strip()[-200:])
    chip_id, package, num_gpios, vtor, dhcsr0, dhcsr1 = words
    board = ("QFN-60 (an RP2350A: not this board)" if qfn60(package, num_gpios)
             else "RP2350B (QFN-80)")
    print(f"chip: RP2350 rev {chip_id >> 28}, CHIP_ID 0x{chip_id:08x}; {board}")
    try:
        elf = running_elf(None)
        app = elf_app(elf)
        # Cached ELFs are <app>-<type>-<build id>.elf (tools/dev/flash.sh).
        kind = os.path.basename(elf).split("-")[1] if os.path.basename(
            elf).count("-") >= 2 else "?"
        print(f"running: {app} {kind}, build {elf_build_id(elf)} "
              f"(VTOR 0x{vtor:08x})")
    except SwdError as exc:
        print(f"running: VTOR 0x{vtor:08x}; {exc}")
    states = ["halted" if d & DHCSR_S_HALT else "running" for d in (dhcsr0, dhcsr1)]
    print(f"cores: {CORES[0]} {states[0]}, {CORES[1]} {states[1]}")
    return 0


def cmd_crash(args: argparse.Namespace) -> int:
    try:
        elf = running_elf(args.elf)
    except SwdError:
        elf = None
    data = read_memory(WATCHDOG_REASON, 36)
    reason, *scratch = struct.unpack("<9I", data)
    chip_reset = read_word(POWMAN_CHIP_RESET)
    causes = [name for bit, name in CHIP_RESET_CAUSES if chip_reset & bit]
    # The watchdog's REASON is zero after a chip-level reset, so a non-zero
    # value means the watchdog caused the last reset; the power manager's
    # CHIP_RESET only records chip-level resets and keeps them across
    # watchdog resets.
    if reason & 3:
        # The firmware does not arm the watchdog yet: a forced reset is a
        # tool's (swd.py reset, program), a timeout a watchdog_reboot().
        how = ("forced: a tool's reset (swd.py reset or program)"
               if reason & 2 else "its timer expired: a watchdog_reboot() "
               "or a hang with the watchdog armed")
        print(f"last reset: the watchdog, {how} (REASON 0x{reason:08x})")
        print("last chip-level reset before it: " +
              (", ".join(causes) or "none recorded") +
              f" (POWMAN CHIP_RESET 0x{chip_reset:08x})")
    else:
        print("last reset: chip-level: " + (", ".join(causes) or "none recorded")
              + f" (POWMAN CHIP_RESET 0x{chip_reset:08x})")
    print("scratch 0-7: " + " ".join(f"0x{v:08x}" for v in scratch))
    if scratch[4] == SDK_REBOOT_MAGIC:
        print(f"  scratch 4-7: SDK reboot to PC 0x{scratch[7]:08x}, "
              f"SP 0x{scratch[6]:08x}")
    if elf:
        for i, v in enumerate(scratch):
            where = resolve_address(elf, v)
            if where:
                print(f"  scratch {i}: {where}")
    return 0


HEAP_SYMBOLS = ("end", "__HeapLimit", "__StackLimit", "heap_end.0",
                "__malloc_sbrk_base", "__malloc_max_sbrked_mem", "__malloc_av_")


def heap_snapshot(elf: str) -> dict:
    """Heap figures read from newlib's own malloc state, no firmware help.

    The heap grows by sbrk from `end` towards __HeapLimit, the end of the
    app's RAM window, and never gives memory back, so __malloc_max_sbrked_mem
    is the peak it ever reached. Free space inside it comes from walking the
    chunks: each chunk's size word carries PREV_INUSE for the chunk before
    it, and the walk ends at the top chunk (av_[2]). The walk reads RAM while
    the CPU runs, so a chunk that changes mid-read can break it: `walk_ok` is
    False then and the caller may simply read again.

    The SDK's sbrk stops at __StackLimit, not __HeapLimit; when a linker
    script puts __StackLimit beyond __HeapLimit an overflow there would not
    fail. `sbrk_beyond` reports it."""
    sym = elf_symbols(elf, *HEAP_SYMBOLS)
    if "__malloc_av_" not in sym:
        return {"no_malloc": True}
    missing = [n for n in HEAP_SYMBOLS if n not in sym]
    if missing:
        raise SwdError(f"{os.path.basename(elf)} lacks {', '.join(missing)}")
    start, limit = sym["end"][0], sym["__HeapLimit"][0]
    brk, base, peak, top = struct.unpack("<4I", b"".join(
        read_memory(sym[n][0] + off, 4) for n, off in
        (("heap_end.0", 0), ("__malloc_sbrk_base", 0),
         ("__malloc_max_sbrked_mem", 0), ("__malloc_av_", 8))))
    snap = {"size": limit - start, "arena": (brk - start) if brk else 0,
            "peak": peak, "headroom": limit - (brk or start),
            "peak_headroom": limit - start - peak, "walk_ok": False,
            "sbrk_beyond": sym["__StackLimit"][0] - limit}
    if not brk:
        snap["unused"] = True  # sbrk never called: nothing allocated yet
        return snap
    if base in (0, 0xFFFFFFFF) or not (base <= top < brk):
        return snap
    heap = read_memory(base, brk - base)

    def word(addr: int) -> int:
        return struct.unpack_from("<I", heap, addr - base)[0]

    used = free = largest = free_chunks = 0
    # The first chunk is not always at the sbrk base: malloc moves it forward
    # so that its user pointer (chunk + 8) is 8-byte aligned.
    p = base + (-(base + 8) & 7)
    while p < top:
        size = word(p + 4) & ~3
        if size < 16 or p + size > top:
            return snap
        if word(p + size + 4) & 1:
            used += size
        else:
            free += size
            free_chunks += 1
            largest = max(largest, size)
        p += size
    top_size = word(top + 4) & ~3
    if p != top or top + top_size > brk + 16:
        return snap
    snap.update(walk_ok=True, used=used, free=free + top_size,
                largest=max(largest, top_size), free_chunks=free_chunks)
    return snap


def heap_line(snap: dict) -> str:
    kb = lambda n: f"{n / 1024:.1f} KB"
    line = (f"heap {kb(snap['size'])}: arena {kb(snap['arena'])}, "
            f"peak {kb(snap['peak'])} (closest to the limit: "
            f"{kb(snap['peak_headroom'])}), never used {kb(snap['headroom'])}")
    if snap.get("unused"):
        line += "; malloc has not been called yet"
    elif snap["walk_ok"]:
        line += (f"; in use {kb(snap['used'])}, free in arena "
                 f"{kb(snap['free'])} in {snap['free_chunks'] + 1} blocks, "
                 f"largest {kb(snap['largest'])}")
    else:
        line += "; chunk walk failed (heap changed while reading)"
    return line


def cmd_heap(args: argparse.Namespace) -> int:
    elf = running_elf(args.elf)
    csv = None
    if args.csv:
        new = not os.path.exists(args.csv)
        csv = open(args.csv, "a")
        if new:
            csv.write("time,arena,peak,peak_headroom,headroom,used,free,"
                      "largest,free_blocks\n")
    try:
        warned = False
        while True:
            snap = heap_snapshot(elf)
            if snap.get("no_malloc"):
                print(f"{os.path.basename(elf)} does not link malloc: no heap")
                return 0
            if not snap["walk_ok"] and not snap.get("unused"):
                snap = heap_snapshot(elf)
            print(time.strftime("%H:%M:%S ") + heap_line(snap), flush=True)
            if snap["sbrk_beyond"] > 0 and not warned:
                print(f"  note: sbrk stops at __StackLimit, "
                      f"{snap['sbrk_beyond'] / 1024:.0f} KB past __HeapLimit: "
                      "a heap overflow would not fail", flush=True)
                warned = True
            if csv:
                csv.write(",".join([time.strftime("%Y-%m-%d %H:%M:%S")] + [
                    str(snap.get(k, "")) for k in
                    ("arena", "peak", "peak_headroom", "headroom", "used",
                     "free", "largest")] +
                    [str(snap["free_chunks"] + 1) if snap["walk_ok"] else ""])
                    + "\n")
                csv.flush()
            if not args.watch:
                return 0
            time.sleep(args.watch)
    except KeyboardInterrupt:
        return 0
    finally:
        if csv:
            csv.close()


STACK_MARK = 0x5AFE5AFE


def stack_used(marked: bytes, size: int) -> int | None:
    """The deepest use of a stack of `size` bytes whose lowest part was marked, by
    its first word that is no mark any more; None when none is."""
    for i, (word,) in enumerate(struct.iter_unpack("<I", marked)):
        if word != STACK_MARK:
            return size - 4 * i
    return None


def cmd_stack(args: argparse.Namespace) -> int:
    """How deep core 0's stack went since `--mark`. No halt with --elf."""
    elf = running_elf(args.elf)
    sym = elf_symbols(elf, "__StackBottom", "__StackTop")
    bottom, size = sym["__StackBottom"][0], sym["__StackTop"][0] - sym["__StackBottom"][0]
    part = size * 3 // 4
    if args.mark:
        openocd(f"mww 0x{bottom:08x} 0x{STACK_MARK:08x} {part // 4}")
    marked = read_memory(bottom, part)
    used = stack_used(marked, size)
    if used == size:
        print(f"core 0's stack: full, {size} bytes, or never marked (--mark)")
        return 1
    print(f"core 0's stack: {'under ' if used is None else ''}{used or size - part} "
          f"of {size} bytes used since the mark")
    return 0


def gdb_command() -> str:
    gdb_dir = os.environ.get("ARM_GDB_PATH")
    candidates = [os.path.join(gdb_dir, "bin", "arm-none-eabi-gdb")] if gdb_dir else []
    candidates.append(shutil.which("arm-none-eabi-gdb") or "")
    for c in candidates:
        if c and os.access(c, os.X_OK):
            return c
    raise SwdError("no arm-none-eabi-gdb: set ARM_GDB_PATH")


def cmd_postmortem(args: argparse.Namespace) -> int:
    elf = running_elf(args.elf)
    gdb = gdb_command()
    # No GDB memory map: to build one, OpenOCD probes the flash on connect
    # with a routine in its work area, which here is disabled. GDB
    # needs no memory map to read the stacks and variables.
    server = openocd_command() + [
        "-c", f"gdb_port {GDB_PORT}", "-c", "tcl_port disabled",
        "-c", "telnet_port disabled", "-c", "gdb_memory_map disable"]
    if args.leave_halted:
        # OpenOCD resumes the target when GDB detaches, unless told not to.
        for core in CORES:
            server += ["-c", f"{core} configure -event gdb-detach {{}}"]
    proc = subprocess.Popen(server, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    try:
        deadline = time.monotonic() + 10
        ready = False
        while time.monotonic() < deadline:
            line = proc.stdout.readline()
            if not line:
                break
            if f"port {GDB_PORT}" in line:
                ready = True
                break
        if not ready:
            raise SwdError("OpenOCD did not start its GDB server")
        present = elf_symbols(elf, *POSTMORTEM_VARIABLES)
        gdb_cmds = ["set pagination off", "set confirm off",
                    "set print pretty on",
                    f"target extended-remote localhost:{GDB_PORT}",
                    "monitor halt",
                    "echo \\n=== threads (one per core)\\n", "info threads",
                    "echo \\n=== backtraces\\n", "thread apply all bt",
                    "echo \\n=== registers (current core)\\n",
                    "info registers",
                    "echo \\n=== watchdog reason and scratch 0-7\\n",
                    f"x/9xw 0x{WATCHDOG_REASON:08x}"]
        if present:
            gdb_cmds.append("echo \\n=== variables\\n")
            for name in POSTMORTEM_VARIABLES:
                if name in present:
                    gdb_cmds += [f"echo {name} = ", f"output {name}",
                                 "echo \\n"]
        if not args.leave_halted:
            gdb_cmds.append("monitor resume")
        gdb_cmds.append("detach")
        argv = [gdb, "-nx", "-batch", elf]
        for c in gdb_cmds:
            argv += ["-ex", c]
        out = subprocess.run(argv, capture_output=True, text=True, timeout=60)
        print(out.stdout.rstrip())
        errors = [l for l in out.stderr.splitlines()
                  if l.strip() and "warning" not in l.lower()]
        if errors:
            print("\n".join(errors[-5:]), file=sys.stderr)
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
    if args.leave_halted:
        halted = [c for c in CORES if read_word(DHCSR, c) & DHCSR_S_HALT]
        print("\nleft halted: " + (", ".join(halted) or "nothing") +
              " (swd.py resume to continue)")
        return 0
    # OpenOCD leaves debug mode enabled (C_DEBUGEN) after GDB detaches; clear
    # it on both cores so the RP runs exactly as before the halt.
    return cmd_resume(args)


def cmd_running(args: argparse.Namespace) -> int:
    # boot2 points VTOR at the flash vector table before the firmware starts;
    # the SDK's runtime init then moves it to RAM. Only the RAM table proves
    # this app got past its startup, and its address tells the app and the
    # build type apart.
    table = elf_symbols(args.elf, "ram_vector_table").get("ram_vector_table")
    if not table:
        raise SwdError(f"{args.elf} has no ram_vector_table symbol")
    deadline = time.monotonic() + args.timeout
    last = "no answer"
    while True:
        try:
            vtor = read_word(VTOR)
            halted = read_word(DHCSR) & DHCSR_S_HALT
            if vtor == table[0] and not halted:
                print(f"running: {elf_app(args.elf)} (VTOR 0x{vtor:08x})")
                return 0
            last = f"VTOR 0x{vtor:08x}" + (", core 0 halted" if halted else "")
        except SwdError as exc:
            last = str(exc)
        if time.monotonic() >= deadline:
            print(f"not running {args.elf} after {args.timeout:g} s ({last})",
                  file=sys.stderr)
            return 3
        time.sleep(0.5)


def cmd_verify(args: argparse.Namespace) -> int:
    status = 0
    for elf in args.elf:
        # No work area: OpenOCD warns that it cannot checksum on the target
        # and compares on the host instead.
        out = openocd(*flash_guard([f"verify_image {elf}"]), check=False,
                      core0_only=True)
        m = re.search(r"verified (\d+) bytes in ([\d.]+)s", out)
        if m:
            print(f"flash matches {elf} ({m.group(1)} bytes)")
            continue
        diffs = len(re.findall(r"^diff \d+ address", out, re.M))
        if diffs:
            print(f"flash differs from {elf} (at least {diffs} bytes)",
                  file=sys.stderr)
            status = 3
            continue
        raise SwdError("verify failed: " + out.strip()[-300:])
    return status


def cmd_build_id(args: argparse.Namespace) -> int:
    if args.elf:
        status = 0
        for elf in args.elf:
            in_flash = read_build_id(elf)
            built = elf_build_id(elf)
            note = "" if in_flash == built else f" (the ELF has {built})"
            print(f"{elf_app(elf)}: {in_flash or 'none'}{note}")
            if not in_flash or in_flash != built:
                status = 3
        return status
    found = 0
    for app in APP_FLASH:
        tried = set()
        for elf in cached_elfs(app):
            sym = elf_symbols(elf, BUILD_ID_SYMBOL).get(BUILD_ID_SYMBOL)
            if not sym or (sym, elf_build_id(elf)) in tried:
                continue
            tried.add((sym, elf_build_id(elf)))
            build_id = read_build_id(elf)
            if (build_id and build_id == elf_build_id(elf)
                    and elf_head_in_flash(elf)):
                print(f"{app}: {build_id}")
                found += 1
                break
        else:
            print(f"{app}: no cached ELF matches the build ID in flash",
                  file=sys.stderr)
    return 0 if found else 3


def cmd_read(args: argparse.Namespace) -> int:
    data = read_memory(int(args.address, 0), int(args.length, 0))
    with open(args.outfile, "wb") as f:
        f.write(data)
    print(f"read {len(data)} bytes from {args.address} into {args.outfile}")
    return 0


def release_cores() -> None:
    commands = []
    for core in CORES:
        commands += [f"targets {core}", f"mww 0x{DHCSR:08x} 0x{DHCSR_RELEASE:08x}"]
    openocd(*commands)


def cmd_resume(args: argparse.Namespace) -> int:
    """Release both cores from a debug halt and leave debug mode."""
    release_cores()
    states = [read_word(DHCSR, core) & DHCSR_S_HALT for core in CORES]
    if any(states):
        print("still halted: " + ", ".join(
            c for c, h in zip(CORES, states) if h), file=sys.stderr)
        return 3
    print("both cores released")
    return 0


def chip_reset() -> None:
    """Reset the whole chip at once, the way the watchdog does.

    Not OpenOCD's own `reset`: its multi-core sequence touches core 1 again
    after core 0 has started. A watchdog-style reset restarts both cores
    together, like a power-on reset, with PIO and DMA stopped. OpenOCD exits
    with an error on this run, as the chip resets under it."""
    openocd(f"mww 0x{PSM_WDSEL:08x} 0x{PSM_WDSEL_ALL_BUT_OSCILLATORS:08x}",
            f"mww 0x{WATCHDOG_CTRL:08x} 0x{WATCHDOG_CTRL_TRIGGER:08x}",
            check=False)
    time.sleep(0.5)
    # `program` leaves the cores halted and every OpenOCD run leaves debug
    # mode on; release both so the RP runs exactly as after a power-on.
    try:
        release_cores()
    except SwdError:
        pass  # the debug port can blink while the chip restarts


def quiesce_commands() -> list[str]:
    """Let go of D0-D7, halt both cores, then stop every PIO state machine and
    DMA channel.

    First the pads' output disable on D0-D7: a halt or a flash write that
    starts while CE is high would otherwise leave the console's data bus
    driven for as long as it lasts. The next reset clears it.

    Halting the cores does not stop the cartridge bus: PIO and DMA keep
    serving the ROM, and on the RP2350B the upper-half lookups read the flash
    being written. PIO first, so no new DREQ arrives; then clear each
    channel's enable without triggering it, then abort whatever is in
    flight.

    A block held in reset is skipped: it is stopped already, and a write to
    it faults on the bus. The bootrom (a blank board, or one in BOOTSEL)
    leaves DMA and every PIO in reset."""
    def unless_in_reset(bit: int, writes: list[str]) -> str:
        return ("if {([lindex [read_memory 0x%08x 32 1] 0] & 0x%x) == 0} { %s }"
                % (RESETS_RESET, bit, "; ".join(writes)))

    cmds = [unless_in_reset(RESETS_PADS_BANK0_BIT, [
        f"mww 0x{PADS_BANK0 + ATOMIC_SET + 4 + 4 * gpio:08x} 0x{PADS_OD:x}"
        for gpio in DATA_GPIOS])]
    for core in CORES:
        cmds += [f"targets {core}", "halt"]
    cmds += [unless_in_reset(bit, [f"mww 0x{ctrl:08x} 0"])
             for ctrl, bit in zip(PIO_CTRL, RESETS_PIO_BITS)]
    cmds.append(unless_in_reset(RESETS_DMA_BIT, [
        *(f"mww 0x{DMA_BASE + 0x40 * n + DMA_AL1_CTRL:08x} 0"
          for n in range(DMA_CHANNELS)),
        f"mww 0x{DMA_CHAN_ABORT:08x} 0x{(1 << DMA_CHANNELS) - 1:x}"]))
    cmds.append(f"targets {CORES[0]}")
    return cmds


def cmd_program(args: argparse.Namespace) -> int:
    # Not OpenOCD's `program`: it resets with OpenOCD's own sequence first,
    # which leaves DMA running and touches core 1.
    writes = []
    for elf in args.elf:
        elf_app(elf)  # refuse anything that is not one of the two apps
        writes += [f"flash write_image erase {elf}", f"verify_image {elf}"]
    out = openocd(*quiesce_commands(), *writes, check=False, work_area=True)
    verified = re.findall(r"verified \d+ bytes", out)
    if len(verified) != len(args.elf):
        chip_reset()
        raise SwdError("flash write did not verify: " + " / ".join(
            l.strip() for l in out.splitlines() if l.startswith("Error"))[-300:])
    chip_reset()
    for elf in args.elf:
        print(f"flashed {elf_app(elf)}: {elf}")
    return 0


def cmd_bootsel(args: argparse.Namespace) -> int:
    # The one-shot BOOTSEL boot type in the watchdog's scratch registers,
    # then the same reset: the boot ROM finds it and starts its USB boot (no
    # parameters: the drive and picotool's interface both on, no activity
    # LED). Nothing of the firmware's is needed, and nothing is written to
    # flash or OTP. Like `reset`, it drops the bus: the cartridge is not
    # served until the next reset.
    words = (0, 0, SDK_REBOOT_MAGIC, SDK_REBOOT_MAGIC ^ WATCHDOG_BOOT_XOR,
             WATCHDOG_BOOT_BOOTSEL, SDK_REBOOT_MAGIC)
    openocd(*(f"mww 0x{WATCHDOG_SCRATCH2 + 4 * i:08x} 0x{w:08x}"
              for i, w in enumerate(words)))
    chip_reset()
    print("chip reset into BOOTSEL (picotool info should see it; "
          "picotool reboot or swd.py reset leaves it)")
    return 0


def cmd_reset(args: argparse.Namespace) -> int:
    chip_reset()
    print("chip reset (watchdog-style, both cores together)")
    return 0


def read_words(addresses: list[int]) -> list[int]:
    """Several 32-bit words in one OpenOCD run."""
    cmds = [f"targets {CORES[0]}", *(f"mdw 0x{a:08x}" for a in addresses)]
    guarded = touches_flash([(a, 4) for a in addresses])
    out = openocd(*(flash_guard(cmds) if guarded else cmds), core0_only=guarded)
    values = []
    for a in addresses:
        m = re.search(rf"0x{a:08x}:\s+([0-9a-fA-F]{{8}})", out)
        if not m:
            raise SwdError(f"cannot read 0x{a:08x}")
        values.append(int(m.group(1), 16))
    return values


def qfn60(package_sel: int, num_gpios: int) -> bool:
    """Whether the chip is the QFN-60 package (an RP2350A). The OTP's
    GPIO count decides: on A2 chips PACKAGE_SEL reads 0 whatever the package,
    as picotool notes; PACKAGE_SEL only when the OTP row reads neither count."""
    count = num_gpios & 0xFF
    if count in (30, 48):
        return count == 30
    return bool(package_sel & 1)


PIO_BASES = (0x50200000, 0x50300000, 0x50400000)


def cmd_pio(args: argparse.Namespace) -> int:
    addrs = []
    for base in PIO_BASES:
        addrs += [base + 0x000, base + 0x00C, base + 0x168]  # CTRL FLEVEL GPIOBASE
        for sm in range(4):
            sm_base = base + 0x0C8 + 0x18 * sm
            addrs += [sm_base + o for o in (0x0, 0x4, 0x8, 0xC, 0x10, 0x14)]
    words = read_words(addrs)
    k = 0
    for p, base in enumerate(PIO_BASES):
        ctrl, flevel, gpiobase = words[k:k + 3]
        k += 3
        sms = []
        for sm in range(4):
            clkdiv, execctrl, shiftctrl, addr, instr, pinctrl = words[k:k + 6]
            k += 6
            if ctrl & (1 << sm):
                sms.append((sm, clkdiv, execctrl, shiftctrl, addr, instr, pinctrl))
        if not sms:
            continue
        print(f"pio{p}: GPIO base {gpiobase & 0x10}, enabled SMs "
              f"{[s[0] for s in sms]}")
        for sm, clkdiv, execctrl, shiftctrl, addr, instr, pinctrl in sms:
            wrap_top = (execctrl >> 12) & 0x1F
            wrap_bottom = (execctrl >> 7) & 0x1F
            jmp_pin = (execctrl >> 24) & 0x1F
            side_en = (execctrl >> 30) & 1
            # With side-set optional (SIDE_EN) one of the counted bits is
            # the enable, not a pin.
            side_count = ((pinctrl >> 29) & 7) - side_en
            side_base = (pinctrl >> 10) & 0x1F
            in_base = (pinctrl >> 15) & 0x1F
            out_base, out_count = pinctrl & 0x1F, (pinctrl >> 20) & 0x3F
            tx = (flevel >> (8 * sm)) & 0xF
            rx = (flevel >> (8 * sm + 4)) & 0xF
            g = gpiobase & 0x10
            print(f"  sm{sm}: pc {addr}, instr 0x{instr:04x}, wrap {wrap_bottom}-"
                  f"{wrap_top}, clkdiv {clkdiv >> 16}.{(clkdiv >> 8) & 0xFF}, "
                  f"in GPIO {in_base + g}, out GPIO {out_base + g}+{out_count}, "
                  f"side-set {side_count} pin(s) at GPIO {side_base + g}"
                  f"{' (optional)' if side_en else ''}"
                  + (f", jmp pin GPIO {jmp_pin + g}" if jmp_pin else "")
                  + f", FIFO tx {tx} rx {rx}")
    return 0


VREG_V = [0.55 + 0.05 * i for i in range(16)] + [
    1.35, 1.40, 1.50, 1.60, 1.65, 1.70, 1.80, 1.90, 2.00, 2.35, 2.50, 2.65,
    2.80, 3.00, 3.15, 3.30]


def qmi_timing(t: int, clk_khz: float) -> str:
    div = t & 0xFF
    sck = f"{clk_khz / div / 1000:.1f} MHz" if div else "?"
    pagebreak = ("none", "256 B", "1 KB", "4 KB")[(t >> 28) & 3]
    return (f"clkdiv {div} ({sck}), rxdelay {(t >> 8) & 7}, min deselect "
            f"{(t >> 12) & 0x1F}, max select {(t >> 17) & 0x3F}, page break "
            f"{pagebreak}, cooldown {(t >> 30) & 3}")


def qmi_format(f: int, cmd: int) -> str:
    widths = ("single", "dual", "quad", "?")
    prefix = (f"0x{cmd & 0xFF:02x}" if (f >> 12) & 1 else
              f"none: continuous mode, entered with 0x{cmd & 0xFF:02x}")
    suffix = f"0x{(cmd >> 8) & 0xFF:02x}" if (f >> 14) & 3 else "none"
    return (f"command {prefix}, mode {suffix}, dummy {((f >> 16) & 7) * 4} bits, "
            f"address {widths[(f >> 2) & 3]}, data {widths[(f >> 8) & 3]}"
            + (", DTR" if f & (1 << 28) else ""))


def cmd_clock(args: argparse.Namespace) -> int:
    (pll_cs, pll_pwr, fbdiv, prim, sys_ctrl, sys_div, vreg,
     m0t, m0f, m0c) = read_words([
        0x40050000, 0x40050004, 0x40050008, 0x4005000C,
        0x4001003C, 0x40010040, 0x4010000C,
        0x400D000C, 0x400D0010, 0x400D0014])
    refdiv = pll_cs & 0x3F
    pd1, pd2 = (prim >> 16) & 7, (prim >> 12) & 7
    vco = 12000 * fbdiv / refdiv if refdiv else 0
    pll_khz = vco / (pd1 * pd2) if pd1 and pd2 else 0
    on_pll = (sys_ctrl & 1) and ((sys_ctrl >> 5) & 7) == 0
    div = (sys_div >> 16) or 1
    clk_khz = pll_khz / div if on_pll else 0
    vsel = (vreg >> 4) & 0x1F
    print(f"clk_sys: {clk_khz / 1000:.1f} MHz" if on_pll else
          "clk_sys: not on PLL_SYS")
    print(f"  PLL_SYS: 12 MHz / {refdiv} x {fbdiv} = VCO {vco / 1000:.0f} MHz, "
          f"/ {pd1} / {pd2}" + (f", clk_sys / {div}" if div > 1 else ""))
    print(f"core voltage: {VREG_V[vsel]:.2f} V (VSEL {vsel})")
    print(f"flash (QMI M0): {qmi_timing(m0t, clk_khz)}")
    print(f"  read: {qmi_format(m0f, m0c)}")
    return 0


GDB_DIR = os.path.join(HERE, "gdb")
# No GDB memory map from OpenOCD (building one probes the flash with a
# routine in the disabled work area); GDB gets the flash as a read-only region
# of its own instead, so breakpoints there are hardware ones.
GDB_FLASH_REGION = ["-ex", "set mem inaccessible-by-default off",
                    "-ex", "mem 0x10000000 0x11000000 ro"]


def cmd_gdb(args: argparse.Namespace) -> int:
    """GDB on the running RP, through an OpenOCD GDB server as postmortem's.

    Loads tools/dev/gdb/vcsrom.gdb (this firmware's commands) and each
    --script. With --ex, runs those commands in batch and leaves the RP
    running. With --seconds, the scripts set their breakpoints and the RP runs
    for that long, printing what each breakpoint's commands print; then GDB
    interrupts, resumes both cores and detaches. With neither, an interactive
    session. Both timers keep running while GDB holds the cores, so the
    firmware's waits do not stretch. Only one program can hold the probe: no
    other swd.py command works while a session is open. From
    md-rom-emulator's swd.py gdb."""
    elf = running_elf(args.elf)
    gdb = gdb_command()
    server = openocd_command() + [
        "-c", f"gdb_port {GDB_PORT}", "-c", "tcl_port disabled",
        "-c", "telnet_port disabled", "-c", "gdb_memory_map disable"]
    proc = subprocess.Popen(server, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    try:
        deadline = time.monotonic() + 10
        ready = False
        while time.monotonic() < deadline:
            line = proc.stdout.readline()
            if not line:
                break
            if f"port {GDB_PORT}" in line:
                ready = True
                break
        if not ready:
            raise SwdError("OpenOCD did not start its GDB server")
        # Drain OpenOCD's output so it never blocks on a full pipe.
        threading.Thread(target=proc.stdout.read, daemon=True).start()
        argv = [gdb, "-nx", "-q", elf,
                "-ex", "set pagination off", "-ex", "set confirm off",
                *GDB_FLASH_REGION,
                "-ex", f"target extended-remote localhost:{GDB_PORT}",
                *(a for t in TIMER_DBGPAUSE
                  for a in ("-ex", f"monitor mww 0x{t:08x} 0")),
                "-x", os.path.join(GDB_DIR, "vcsrom.gdb")]
        for script in args.script:
            argv += ["-x", script]
        if args.ex:
            argv[1:1] = ["-batch"]
            for c in args.ex:
                argv += ["-ex", c]
            argv += ["-ex", "monitor resume", "-ex", "detach"]
            subprocess.call(argv, timeout=120)
        elif args.seconds is None:
            subprocess.call(argv)
        else:
            gdb_proc = subprocess.Popen(argv + ["-ex", "continue"],
                                        stdin=subprocess.PIPE, text=True)
            time.sleep(args.seconds)
            gdb_proc.send_signal(signal.SIGINT)
            time.sleep(1)
            gdb_proc.communicate("monitor resume\ndetach\nquit\n", timeout=30)
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
    # As after postmortem: clear the debug enable GDB leaves on both cores.
    return cmd_resume(args)


BENCH_FIELDS = ("runs", "checked", "mismatches", "firstBadAddr", "firstBadGot",
                "firstBadWant", "walkMaxCycles", "walkSumCycles",
                "selectMaxCycles", "selectSumCycles", "releaseMaxCycles",
                "releaseFailures", "idleDriven", "clkSysHz", "walkMaxAddr",
                "walkMaxStep", "bankGaps", "bankTrials")
BENCH_BANK_GAPS = 12  # benchtest.h; then bankGapNs[], bankFails[], bankSyncFails
BENCH_SC_DATA = 6        # benchtest.h: BenchSuperchip's data times
BENCH_SC_TRANSIENTS = 5  # and its transients
BENCH_SC_SKEWS = 3       # and its skewed writes
BENCH_TIGER_CASES = 4    # benchtest.h: BenchTiger's cases
BENCH_FE_CASES = 3       # benchtest.h: BenchFe's cases
BENCH_DPC_CASES = 2      # benchtest.h: BenchDpc's cases
BENCH_DPC_SKEWS = 3      # and its skewed writes
BENCH_DPC_READS = 16     # benchtest.c: DPC_BENCH_READS
BENCH_CHAN_STAYS = 5       # benchtest.h: BenchChannel's stays
BENCH_CHAN_SKEWS = 4       # its skews
BENCH_CHAN_TRANSIENTS = 8  # its transients
BENCH_INPUT_WINDOWS = 4    # benchtest.h: BenchInput's reads, by page
BENCH_INPUT_NAMES = ("FRAME", "SWCHB", "FIRE", "SWCHA")  # $F8-$FB
BENCH_CHAN_CHECKS = ("HELLO (the build ID back)",
                     "a one-way LOG (its bytes, no answer)",
                     "a bad checksum (counted, no answer; the next answered)",
                     "a gap in a frame (counted; the next answered)",
                     "an unknown command (answered with no data)")
BENCH_TIMEOUT_CYCLES = 20000  # benchtest.c: TIMEOUT_CYCLES
BENCH_TRACE_SAMPLES = 16  # benchtest.h: a trace's samples
BENCH_STUFF_FIELDS = ("stuffChecked", "stuffWrong", "stuffFirstWant",
                      "stuffFirstGot", "stuffLowMaxCycles",
                      "stuffLowSumCycles", "stuffEndMaxCycles",
                      "stuffPlainDriven", "stuffDmaLeft",
                      "stuffFifoAtStart", "stuffMirrorMaxCycles",
                      "stuffMirrorMaxTrial")  # after bankSyncFails


def cmd_state(args: argparse.Namespace) -> int:
    """The firmware's own variables: is the ROM served, since when."""
    elf = running_elf(args.elf)
    names = ("vcsromLive", "vcsromMainUs", "vcsromReadyUs", "vcsromHeartbeat")
    sym = elf_symbols(elf, *names)
    missing = [n for n in names if n not in sym]
    if missing:
        raise SwdError(f"{os.path.basename(elf)} lacks {', '.join(missing)}")
    live, main_us, ready, beat = read_words([sym[n][0] for n in names])
    print(f"ROM served: {'yes' if live else 'NO (the engine did not start)'}; "
          f"main() at {main_us} us, serving at {ready} us (the timer starts "
          f"in the SDK's runtime init); heartbeat {beat}")
    marks = ("vcsromFrameMarks", "vcsromFrameRate", "vcsromFailMarks",
             "vcsromFirstAddrCount")
    msym = elf_symbols(elf, *marks, "vcsromFirstAddr", "vcsromFirstAddrUs")
    if all(n in msym for n in marks):
        frames, rate, fails, nfirst = read_words([msym[n][0] for n in marks])
        print(f"test ROM marks: {frames} frames ({rate} in the last second), "
              f"{fails} fail marks")
        if nfirst:
            n = min(nfirst, 8)
            addrs = struct.unpack(f"<{n}I", read_memory(
                msym["vcsromFirstAddr"][0], 4 * n))
            times = struct.unpack(f"<{n}I", read_memory(
                msym["vcsromFirstAddrUs"][0], 4 * n))
            print("first addresses after serving: " + ", ".join(
                f"${0xF000 | a:04X} ({u - ready} us)"
                for a, u in zip(addrs, times)))
            print("  reset vector first: " + (
                "yes, the ROM was served in time" if addrs[0] in (0xFFC, 0xFFD)
                else "no"))
        else:
            print("first addresses after serving: none (no console?)")
    fb = elf_symbols(elf, "vcsromFb").get("vcsromFb")
    # FbStats: six counters, seven with the QR size (older builds have none).
    # A firmware built on the board may have a smaller vcsromFb of its own,
    # whose words are not these: nothing is printed for it.
    if fb and fb[1] >= 6 * 4:
        count = min(fb[1] // 4, 7)
        words = struct.unpack(f"<{count}I", read_memory(fb[0], 4 * count))
        copied, skipped, drawn, copy_us, draw_us, stress = words[:6]
        qr = words[6] if count > 6 else 0
        print(f"framebuffer: {copied} frames copied, {skipped} frame marks "
              f"with no new frame, {drawn} drawn; longest copy {copy_us} us, "
              f"longest draw {draw_us} us"
              + (f"; {stress} stress copies" if stress else "")
              + (f"; QR code {qr} x {qr} modules" if qr else ""))
    txt = elf_symbols(elf, "vcsromTxt").get("vcsromTxt")
    # TxtStats: five counters. As with vcsromFb, a smaller vcsromTxt is a
    # firmware's own: reading 20 bytes of it would print what lies after it.
    if txt and txt[1] >= 5 * 4:
        pages, failed, gen_us, size, cols = struct.unpack(
            "<5I", read_memory(txt[0], 20))
        print(f"text: {pages} pages generated ({cols} columns, {size} bytes), "
              f"{failed} that did not fit; longest generation {gen_us} us")
    return 0 if live else 3


def cmd_bench(args: argparse.Namespace) -> int:
    """The loopback test: only with the board OUT of the console."""
    if not args.not_in_console:
        print("bench drives A0-A11 and CE: run it only with the board out of "
              "the console, and say so with --not-in-console", file=sys.stderr)
        return 2
    elf = running_elf(args.elf)
    sym = elf_symbols(elf, "vcsromBenchRequest", "vcsromBench")
    if len(sym) != 2:
        raise SwdError(f"{os.path.basename(elf)} has no bench test")
    request, results = sym["vcsromBenchRequest"][0], sym["vcsromBench"][0]
    # 1: the bench; 2: the same under a DMA load (benchtest.c).
    openocd(f"mww 0x{request:08x} {2 if args.dma_load else 1}")
    deadline = time.monotonic() + args.timeout
    while read_word(request) != 0:
        if time.monotonic() > deadline:
            raise SwdError("the bench test did not finish (is the main loop "
                           "running?)")
        time.sleep(0.2)
    r = dict(zip(BENCH_FIELDS, struct.unpack(
        f"<{len(BENCH_FIELDS)}I", read_memory(results, 4 * len(BENCH_FIELDS)))))
    ns = 1e9 / r["clkSysHz"] if r["clkSysHz"] else 0
    # The timed lookups (those whose byte differed from what D0-D7 showed),
    # at the end of the results: after the bank and stuffing fields and the
    # two traces (2 wanted bytes, 2 x 16 samples).
    timed_at = results + 4 * (len(BENCH_FIELDS) + 2 * BENCH_BANK_GAPS + 1 +
                              len(BENCH_STUFF_FIELDS) + 2 + 2 * 16)
    walk_n, sel_n, load_words, raw_start, raw_stop, ctrl_stop = struct.unpack(
        "<6I", read_memory(timed_at, 24))
    walk_n, sel_n = max(walk_n, 1), max(sel_n, 1)
    if args.dma_load:
        print(f"  under a DMA load: the channel "
              f"{'ran through' if load_words else 'did NOT run through'} the "
              f"walk and the selects (write address 0x{raw_start:08x} at the "
              f"start, 0x{raw_stop:08x} at the stop, CTRL 0x{ctrl_stop:08x})")

    def cyc(c: float) -> str:
        return f"{c:.0f} cycles ({c * ns:.0f} ns)"
    print(f"run {r['runs']} at {r['clkSysHz'] / 1e6:.0f} MHz: {r['checked']} "
          f"lookups, {r['mismatches']} wrong or late")
    if r["mismatches"]:
        print(f"  first: address ${r['firstBadAddr']:03X}, D0-D7 "
              f"${r['firstBadGot']:02X}, wanted ${r['firstBadWant']:02X}")
    print(f"  CE high, address changed -> byte: max {cyc(r['walkMaxCycles'])} "
          f"(address ${r['walkMaxAddr']:03X}, step {r['walkMaxStep']}), "
          f"mean {cyc(r['walkSumCycles'] / walk_n)} over {walk_n} changes")
    print(f"  CE raised -> byte: max {cyc(r['selectMaxCycles'])}, "
          f"mean {cyc(r['selectSumCycles'] / sel_n)} over {sel_n} changes")
    print(f"  CE lowered -> D0-D7 released: max {cyc(r['releaseMaxCycles'])}, "
          f"{r['releaseFailures']} not released")
    print(f"  D0-D7 driven before the test with CE low: "
          f"{'YES' if r['idleDriven'] else 'no'}")
    print("  (times include the polling loop and the pads' input path)")
    ok = (r["mismatches"] == 0 and r["releaseFailures"] == 0
          and not r["idleDriven"])
    if r["bankGaps"]:
        tail = struct.unpack(
            f"<{2 * BENCH_BANK_GAPS + 1}I",
            read_memory(results + 4 * len(BENCH_FIELDS),
                        4 * (2 * BENCH_BANK_GAPS + 1)))
        gaps, fails = tail[:BENCH_BANK_GAPS], tail[BENCH_BANK_GAPS:-1]
        print(f"  bank switching, hotspot -> next address after a gap "
              f"({r['bankTrials']} switches each; the 6507's gap is a cycle, "
              "~838 ns on NTSC; "
              "late: the byte over 400 ns after the next address, or never):")
        for gap, bad in list(zip(gaps, fails))[:r["bankGaps"]]:
            print(f"    {gap:4d} ns: {bad:3d} late")
        print(f"  re-syncs that failed: {tail[-1]}")
        # The switch must land at every gap down to 600 ns (the 6507 gives
        # ~838 ns on NTSC and the byte must follow in under ~250 ns).
        ok = ok and tail[-1] == 0 and all(
            bad == 0 for gap, bad in zip(gaps, fails) if gap >= 600)
    pw = elf_symbols(elf, "vcsromPageWork").get("vcsromPageWork")
    if pw:
        # banks.h's PageWorkStats (a --pagework build), counted since boot.
        calls, longest, last, late = struct.unpack(
            "<4I", read_memory(pw[0], 16))
        print(f"  page work, after a switch to bank 0 (since boot): {calls} "
              f"runs, longest {cyc(longest)}, last {cyc(last)}; {late} ended "
              "with a hotspot report waiting")
    stuff_at = results + 4 * (len(BENCH_FIELDS) + 2 * BENCH_BANK_GAPS + 1)
    s = dict(zip(BENCH_STUFF_FIELDS, struct.unpack(
        f"<{len(BENCH_STUFF_FIELDS)}I",
        read_memory(stuff_at, 4 * len(BENCH_STUFF_FIELDS)))))
    if s["stuffChecked"]:
        good = s["stuffChecked"] - s["stuffWrong"] - 2  # 2 traced: not timed
        print(f"  bus stuffing: {s['stuffChecked']} stuffed writes, "
              f"{s['stuffWrong']} wrong; plain writes driven: "
              f"{s['stuffPlainDriven']}")
        if s["stuffWrong"]:
            got = s["stuffFirstGot"]
            print(f"    first: wanted ${s['stuffFirstWant']:02X}, D0-D7 read "
                  f"${got & 0xFF:02X}, driven ${got >> 8:02X}")
        print(f"    CE low -> zero bits low: max {cyc(s['stuffLowMaxCycles'])}"
              f", mean {cyc(s['stuffLowSumCycles'] / max(good, 1))}")
        print(f"    CE high -> the next fetch's byte: max "
              f"{cyc(s['stuffEndMaxCycles'])}; stream bytes never taken: "
              f"{s['stuffDmaLeft']}; FIFO at the start: "
              f"{s['stuffFifoAtStart']}")
        print(f"    the write's address after CE fell: latest "
              f"{cyc(s['stuffMirrorMaxCycles'])} (trial "
              f"{s['stuffMirrorMaxTrial']})")
        traces = 2
        samples = 16
        trace_at = stuff_at + 4 * len(BENCH_STUFF_FIELDS)
        raw = struct.unpack(f"<{traces + traces * samples}I",
                            read_memory(trace_at,
                                        4 * (traces + traces * samples)))
        for t, trial in enumerate((0, 100)):
            want = raw[t]
            row = raw[traces + t * samples:traces + (t + 1) * samples]
            print(f"    trace, trial {trial} (want ${want:02X}): " + " ".join(
                f"{(v >> 16) * ns:.0f}ns:{(v >> 8) & 0xFF:02X}/{v & 0xFF:02X}"
                for v in row))
        # The address-first case and the transient sweep, after the
        # DMA-load fields (6 words).
        tail = struct.unpack("<19I", read_memory(timed_at + 24, 4 * 19))
        first_n, first_bad = tail[0], tail[1]
        t_ns, t_false, t_trials = tail[2:10], tail[10:18], tail[18]
        print(f"    the address first (CE falls 100 ns after it): {first_n} "
              f"stuffed writes, {first_bad} wrong")
        print(f"    a transient through the mirror address, then a plain "
              f"write ({t_trials} each): " + ", ".join(
                  f"{n} ns: {f} stuffed" for n, f in zip(t_ns, t_false)))
        ok = ok and first_bad == 0 and all(
            f == 0 for n, f in zip(t_ns, t_false) if n <= 250)
        ok = ok and s["stuffWrong"] == 0 and s["stuffPlainDriven"] == 0
    # The drive mask: the struct's last three words (benchtest.h), read from
    # the symbol's size; older builds end before them.
    size = sym["vcsromBench"][1]
    m_checked, m_driven, m_release = struct.unpack(
        "<3I", read_memory(results + size - 12, 12))
    if 0 < m_checked <= 1 << 16:
        print(f"  drive mask: {m_checked} hotspots held with CE high, "
              f"{m_driven} driven (late or again); released at most "
              f"{cyc(m_release)} after the hotspot")
        ok = ok and m_driven == 0
    # Slices (benchtest.h's BenchSlices, its own symbol): builds with E0.
    sl = elf_symbols(elf, "vcsromBenchSlices").get("vcsromBenchSlices")
    if sl:
        n = 5 + 2 + 3 * BENCH_BANK_GAPS + 1 + 3
        w = struct.unpack(f"<{n}I", read_memory(sl[0], 4 * n))
        if sl[1] >= 4 * (n + 7):
            f = struct.unpack("<7I", read_memory(sl[0] + 4 * n, 28))
            if f[6]:
                print(f"  slice switches whose byte never came: {f[6]}; the "
                      f"first: group {f[0]}, slice {f[1]}, address "
                      f"${f[2]:03X}, wanted ${f[3]:02X}, D0-D7 ${f[4]:02X}, "
                      f"core 1's slices 0x{f[5]:03X}")
        runs, c_n, c_late, c_max, c_sum = w[:5]
        gaps, trials = w[5:7]
        g = BENCH_BANK_GAPS
        gap_ns, gap_late, gap_max = w[7:7 + g], w[7 + g:7 + 2 * g], \
            w[7 + 2 * g:7 + 3 * g]
        sync_fails = w[7 + 3 * g]
        sm_checked, sm_driven, sm_release = w[8 + 3 * g:]
        if not runs:
            print("  slices: not measured (the switching did not start?)")
            return 3
        print(f"  slices, a new quarter (its byte not the old quarter's "
              f"slice's): {c_n} crossings, {c_late} late (over 400 ns) or "
              f"never; max {cyc(c_max)}, mean {cyc(c_sum / max(c_n, 1))}")
        print(f"  slice switches, hotspot -> next address after a gap "
              f"({trials} each; the byte late over 400 ns, or never):")
        for gap, bad, worst in list(zip(gap_ns, gap_late, gap_max))[:gaps]:
            print(f"    {gap:4d} ns: {bad:3d} late; slowest that came "
                  f"{cyc(worst)}")
        print(f"  slices selected with a long gap that did not show: "
              f"{sync_fails}")
        print(f"  drive mask (slices): {sm_checked} hotspots held with CE "
              f"high, {sm_driven} driven (late or again); released at most "
              f"{cyc(sm_release)} after the hotspot")
        ok = ok and c_late == 0 and sync_fails == 0 and sm_driven == 0 and \
            all(bad == 0 for gap, bad in zip(gap_ns, gap_late) if gap >= 600)
    sc = elf_symbols(elf, "vcsromBenchSuperchip").get("vcsromBenchSuperchip")
    if sc:
        d, t = BENCH_SC_DATA, BENCH_SC_TRANSIENTS
        n = 3 + 2 * d + 2 + 2 * t + 5
        w = struct.unpack(f"<{n}I", read_memory(sc[0], 4 * n))
        runs, gaps, trials = w[:3]
        data_ns, data_wrong = w[3:3 + d], w[3 + d:3 + 2 * d]
        at = 3 + 2 * d
        transients, t_trials = w[at:at + 2]
        t_ns, t_writes = w[at + 2:at + 2 + t], w[at + 2 + t:at + 2 + 2 * t]
        m_checked, m_driven, m_release, writes, rejects = w[at + 2 + 2 * t:]
        if not runs:
            print("  superchip: not measured (the switching did not start?)")
            return 3
        print(f"  superchip writes, the byte driven only for the cycle's last "
              f"N ns ({trials} each, read back through the read port):")
        for nsec, bad in list(zip(data_ns, data_wrong))[:gaps]:
            print(f"    {nsec:4d} ns: {bad:3d} wrong")
        print(f"  superchip transients through a write-port address, nothing "
              f"driven ({t_trials} each): " + ", ".join(
                  f"{nsec} ns: {wr} written"
                  for nsec, wr in list(zip(t_ns, t_writes))[:transients]))
        print(f"  superchip write port: {m_checked} addresses held with CE "
              f"high, {m_driven} driven (late or again); released at most "
              f"{cyc(m_release)}")
        print(f"  core 1: {writes} writes, {rejects} stays too short to be one")
        k = BENCH_SC_SKEWS
        if sc[1] >= 4 * (n + 2 + 3 * k):
            s = struct.unpack(f"<{2 + 3 * k}I",
                              read_memory(sc[0] + 4 * n, 4 * (2 + 3 * k)))
            skews, s_trials = s[:2]
            s_ns, s_wrong, s_corrupt = s[2:2 + k], s[2 + k:2 + 2 * k], \
                s[2 + 2 * k:]
            print(f"  superchip skewed writes, another write-port address "
                  f"first ({s_trials} each): " + ", ".join(
                      f"{nsec} ns: {bad} wrong, {cor} other bytes changed"
                      for nsec, bad, cor in
                      list(zip(s_ns, s_wrong, s_corrupt))[:skews]))
            ok = ok and all(bad == 0 for bad in s_wrong[:skews])
        # The 6507's byte is valid for ~200 ns before the address changes.
        ok = ok and m_driven == 0 and all(
            bad == 0 for nsec, bad in zip(data_ns, data_wrong)
            if nsec >= 150) and all(
                wr == 0 for nsec, wr in zip(t_ns, t_writes) if nsec <= 80)
    tg = elf_symbols(elf, "vcsromBenchTiger").get("vcsromBenchTiger")
    if tg:
        c = BENCH_TIGER_CASES
        n = 2 + 5 * c + 3 + 4 * c + 2 * c + c * BENCH_TRACE_SAMPLES
        w = struct.unpack(f"<{n}I", read_memory(tg[0], 4 * n))
        runs, trials = w[:2]
        gap_ns, data_ns, switched, late, slowest = (
            w[2 + k * c:2 + (k + 1) * c] for k in range(5))
        switches, strays, force = w[2 + 5 * c:2 + 5 * c + 3]
        at = 2 + 5 * c + 3
        f_stale, f_mixed = w[at:at + c], w[at + c:at + 2 * c]
        at += 2 * c
        not_landed, f_not_landed = w[at:at + c], w[at + c:at + 2 * c]
        at += 2 * c
        t_old, t_want = w[at:at + c], w[at + c:at + 2 * c]
        at += 2 * c
        traces = [w[at + k * BENCH_TRACE_SAMPLES:at + (k + 1) *
                    BENCH_TRACE_SAMPLES] for k in range(c)]
        if runs:
            print(f"  3F switches, the 6507's write to $03F (another slice's "
                  f"number first) then an address in the switched half "
                  f"({trials} each; late: over 400 ns, or never):")
            for gap, data, inside, bad, worst in zip(gap_ns, data_ns,
                                                     switched, late, slowest):
                start = ("code in the switched half" if inside
                         else "code in the fixed half")
                what = (f"after a fetch in the fixed half ({gap} ns)" if gap
                        else "straight after the write")
                print(f"    {start}, {what}, the number the last {data} ns: "
                      f"{bad:3d} late; slowest {cyc(worst)}")
            for k in range(c):
                if f_stale[k] or f_mixed[k] or not_landed[k]:
                    print(f"    case {k + 1}'s never: core 1 on the other "
                          f"number {f_stale[k]}, on neither {f_mixed[k]}; "
                          f"the number not on the pins at the cycle's end "
                          f"{not_landed[k]} (of the never: "
                          f"{f_not_landed[k]})")
            print(f"  core 1: {switches} switches, {strays} stays too short; "
                  f"the bench's forcing on the pins within {cyc(force)}")
            for k in range(c):
                steps = " ".join(f"{e >> 8}:${e & 0xFF:02X}"
                                 for e in traces[k] if e)
                print(f"    traced, case {k + 1} (old ${t_old[k]:02X}, new "
                      f"${t_want[k]:02X}), cycles:D0-D7: {steps}")
            # The 6507's write data holds ~218 ns: the 100 ns cases are a
            # margin (benchtest.c), reported, not required.
            ok = ok and all(bad == 0 for data, bad in zip(data_ns, late)
                            if data >= 200)
    fe = elf_symbols(elf, "vcsromBenchFe").get("vcsromBenchFe")
    if fe:
        c = BENCH_FE_CASES
        n = 2 + 4 * c + 3
        w = struct.unpack(f"<{n}I", read_memory(fe[0], 4 * n))
        runs, trials = w[:2]
        late, never, slowest, total = (w[2 + k * c:2 + (k + 1) * c]
                                       for k in range(4))
        switches, strays, force = w[2 + 4 * c:]
        if runs:
            print(f"  FE switches, the 6507's JSR and RTS at the top of the "
                  f"stack, each to the other bank ({trials} each; late: the "
                  f"byte over 400 ns after the address that follows the "
                  f"deciding cycle, or never):")
            for name, bad, gone, worst, summed in zip(
                    ("JSR (the target after the operand's fetch)",
                     "RTS (the RIOT's D5 the cycle's last 200 ns; the next "
                     "fetch at once)",
                     "JSR with the stack at $FE (two cycles on $1FE: the "
                     "second's D5, as Stella; the fetch after $1FD)"),
                    late, never, slowest, total):
                came = trials - gone
                mean = f", mean {cyc(summed // came)}" if came else ""
                print(f"    {name}: {bad} late ({gone} never); slowest "
                      f"{cyc(worst)}{mean}")
            print(f"  core 1: {switches} decisions, {strays} stays on $1FE "
                  f"too short; the bench's forcing of D5 within {cyc(force)}")
            ok = ok and not any(late)
    dp = elf_symbols(elf, "vcsromBenchDpc").get("vcsromBenchDpc")
    if dp:
        c = BENCH_DPC_CASES
        s = BENCH_DPC_SKEWS
        n = 2 + 5 * c + 2 + 4 + (1 + 3 * s) + 6
        w = struct.unpack(f"<{n}I", read_memory(dp[0], 4 * n))
        runs, trials = w[:2]
        reads, wrong, late, slowest, total = (w[2 + k * c:2 + (k + 1) * c]
                                              for k in range(5))
        at = 2 + 5 * c
        first, refill = w[at:at + 2]
        earliest, margin, w_trials, w_wrong = w[at + 2:at + 6]
        margin = margin - (1 << 32) if margin >= 1 << 31 else margin
        at += 6
        s_trials = w[at]
        s_ns, s_wrong, s_corrupt = (w[at + 1 + k * s:at + 1 + (k + 1) * s]
                                    for k in range(3))
        at += 1 + 3 * s
        c_reads, c_writes, c_ignored, c_rejects, r_pins, r_cycles = \
            w[at:at + 6]
        if runs:
            print(f"  DPC+ data fetchers, {trials} pointers set a case by "
                  f"DFxLOW and DFxHI (the byte the cycle's last 200 ns), then "
                  f"{BENCH_DPC_READS} reads each (wrong: the byte never "
                  f"came; late: over 300 ns after the address):")
            for name, r, bad, slow, worst, summed in zip(
                    ("every 4 cycles (lda DFxDATA)",
                     "every 2 cycles (a fast fetch's lda #)"),
                    reads, wrong, late, slowest, total):
                came = r - bad
                mean = f", mean {cyc(summed // came)}" if came else ""
                print(f"    {name}: {r} reads, {bad} wrong, {slow} late; "
                      f"slowest {cyc(worst)}{mean}")
            if first:
                print(f"    first wrong: fetcher {first >> 24}, counter "
                      f"${(first >> 8) & 0xFFF:03X}, seen ${first & 0xFF:02X}")
            print(f"  core 1's refill after the DFxHI write: at most "
                  f"{cyc(refill)}")
            if earliest >= BENCH_TIMEOUT_CYCLES:
                print("  the race on each read (every 4 cycles): the entry "
                      "never refilled during the read (core 1 waits for the "
                      "address to leave)")
            else:
                print(f"  the race on each read (every 4 cycles): the entry "
                      f"refilled {cyc(earliest)} after the address at the "
                      f"earliest; refill minus the byte on the pins at least "
                      f"{margin} cycles ({margin * 1000 // 240} ns)")
            print(f"  DFxWRITE and DFxPUSH: {w_trials} trials (4 written where "
                  f"another fetcher points, read back; 2 pushed, read back): "
                  f"{w_wrong} bytes wrong")
            print(f"  skewed pointer writes (DFxLOW and DFxHI each through "
                  f"another fetcher's DFxWRITE first; {s_trials} each): "
                  + ", ".join(f"{ns} ns: {bad} read wrong, {cor} transients "
                              f"written" for ns, bad, cor in
                              zip(s_ns, s_wrong, s_corrupt)))
            print(f"  core 1: {c_reads} reads, {c_writes} writes, {c_ignored} "
                  f"ignored, {c_rejects} stays too short")
            if c_rejects:
                print(f"    the last: ${(r_pins >> 6) & 0xFFF:03X} with CE "
                      f"{'high' if r_pins & (1 << 30) else 'low'}, seen "
                      f"{cyc(r_cycles)}")
            ok = (ok and not any(wrong) and not any(late) and w_wrong == 0
                  and not any(s_wrong) and not any(s_corrupt))
    ch = elf_symbols(elf, "vcsromBenchChannel").get("vcsromBenchChannel")
    if ch:
        st, sk, tr = BENCH_CHAN_STAYS, BENCH_CHAN_SKEWS, BENCH_CHAN_TRANSIENTS
        n = 2 + 2 * st + 2 * sk + 1 + 2 * tr + 3 + 5 + 1 + 9
        w = struct.unpack(f"<{n}I", read_memory(ch[0], 4 * n))
        runs, commands = w[:2]
        at = 2
        stay_ns, stay_wrong = w[at:at + st], w[at + st:at + 2 * st]
        at += 2 * st
        skew_ns, skew_wrong = w[at:at + sk], w[at + sk:at + 2 * sk]
        at += 2 * sk
        t_trials = w[at]
        t_ns, t_taken = w[at + 1:at + 1 + tr], w[at + 1 + tr:at + 1 + 2 * tr]
        at += 1 + 2 * tr
        a_max, a_sum, a_count = w[at:at + 3]
        f_case, f_cmd, f_off, f_got, f_want = w[at + 3:at + 8]
        checks = w[at + 8]
        (c_bytes, c_frames, c_answered, c_oneway, c_unknown, c_sum, c_gaps,
         c_repeated, c_overruns) = w[at + 9:at + 18]
        if runs:
            print(f"  command channel, {commands} echoes a case (every size "
                  f"0-255, every byte value), each byte a read of the command "
                  f"page then 3 fetches, an 838 ns bus cycle each; wrong: no "
                  f"answer, or a byte of it wrong:")
            print("    on the page for " + ", ".join(
                f"{ns} ns: {bad} wrong" for ns, bad in zip(stay_ns,
                                                           stay_wrong)))
            print("    another byte of the page first for " + ", ".join(
                f"{ns} ns: {bad} wrong" for ns, bad in zip(skew_ns,
                                                           skew_wrong)))
            print(f"    passes through the page from outside it ({t_trials} "
                  f"each), bytes taken: " + ", ".join(
                      f"{ns} ns: {k}" for ns, k in zip(t_ns, t_taken)))
            if a_count:
                print(f"    the checksum's read -> the token on the pins "
                      f"(838 ns): mean {cyc(a_sum // a_count)}, slowest "
                      f"{cyc(a_max)} ({a_count} answers)")
            if f_case != 0xFFFFFFFF:
                where = ("no answer" if f_off == 0xFF else
                         f"reply byte {f_off}: ${f_got:02X}, wanted "
                         f"${f_want:02X}")
                print(f"    first wrong: case {f_case}, command {f_cmd}, "
                      f"{where}")
            for bit, name in enumerate(BENCH_CHAN_CHECKS):
                print(f"    {name}: "
                      f"{'right' if checks & (1 << bit) else 'WRONG'}")
            print(f"  the channel: {c_bytes} bytes, {c_frames} frames, "
                  f"{c_answered} answered, {c_oneway} one-way, {c_unknown} "
                  f"unknown, {c_sum} bad checksums, {c_gaps} gaps, "
                  f"{c_repeated} repeated, {c_overruns} overruns")
            # The 6507 holds a read's address its whole cycle, settling
            # within ~300 ns: stays from 500 ns, skews to 200 ns required;
            # the shorter stays and the longer skews are margins, reported.
            ok = (ok and all(bad == 0 for ns, bad in zip(stay_ns, stay_wrong)
                             if ns >= 500)
                  and all(bad == 0 for ns, bad in zip(skew_ns, skew_wrong)
                          if ns <= 200)
                  and checks == (1 << len(BENCH_CHAN_CHECKS)) - 1
                  and c_overruns == 0)
    inp = elf_symbols(elf, "vcsromBenchInput").get("vcsromBenchInput")
    if inp:
        n = 6 + 1 + BENCH_INPUT_WINDOWS + 2
        w = struct.unpack(f"<{n}I", read_memory(inp[0], 4 * n))
        runs, frames, wrong, f_frame, f_got, f_want, sets = w[:7]
        reads = w[7:7 + BENCH_INPUT_WINDOWS]
        partial, missed = w[7 + BENCH_INPUT_WINDOWS:]
        if runs:
            print(f"  input windows, {frames} frames (SWCHA, FIRE, SWCHB, "
                  f"FRAME: a read each, an 838 ns bus cycle and the next "
                  f"read's fetches between; every SWCHA and SWCHB value): "
                  f"{wrong} frames wrong; sets published {sets}, reads "
                  + ", ".join(f"{name} {k}" for name, k in
                              zip(BENCH_INPUT_NAMES, reads))
                  + f", {partial} partial, {missed} frames missed")
            if f_frame != 0xFFFFFFFF:
                print(f"    first wrong: frame {f_frame}, published "
                      f"{f_got:08X}, sent {f_want:08X} (FRAME SWCHB FIRE "
                      f"SWCHA)")
            ok = (ok and wrong == 0 and sets == frames and partial == 0
                  and missed == 0 and all(k == frames for k in reads))
    return 0 if ok else 3


# benchtest.h's BenchTrigger, word by word.
TRIGGER_FIELDS = ("periodUs", "periodCycles", "pulseCycles", "clkSysHz",
                  "hotspot", "rest", "startedAtUs", "stoppedAtUs",
                  "switchesAtStart", "switchesAtStop", "callsAtStart",
                  "callsAtStop", "refused")
TIMER0_TIMERAWL = 0x400B0028  # the microsecond timer time_us_32() reads


def cmd_trigger(args: argparse.Namespace) -> int:
    """The paced trigger of a --pagework build: the board reads bank 0's
    hotspot itself once a period, so core 1 switches and runs the page work
    with nothing in the port. Starting it drives A0-A11 and CE: only with the
    board OUT of the console. No halt."""
    elf = running_elf(args.elf)
    names = ("vcsromBenchTrigger", "vcsromBenchTriggerState", "vcsromBanks",
             "vcsromPageWork")
    sym = elf_symbols(elf, *names)
    if len(sym) != len(names):
        raise SwdError(f"{os.path.basename(elf)} has no paced trigger (it "
                       "comes with --pagework)")
    wanted_at, state_at, banks_at, work_at = (sym[n][0] for n in names)

    def state() -> dict[str, int]:
        return dict(zip(TRIGGER_FIELDS, struct.unpack(
            f"<{len(TRIGGER_FIELDS)}I",
            read_memory(state_at, 4 * len(TRIGGER_FIELDS)))))

    if args.period_us is not None and not args.not_in_console:
        print("the trigger drives A0-A11 and CE: start it only with the "
              "board out of the console, and say so with --not-in-console",
              file=sys.stderr)
        return 2
    if args.period_us is not None and args.period_us <= 0:
        print("--period-us: a period in microseconds, above 0 (--off stops "
              "it)", file=sys.stderr)
        return 2
    if args.clear:
        # The page work's longest, last and late (banks.h's PageWorkStats)
        # back to zero. Its runs are left: a running trigger counts from them.
        openocd(*(f"mww 0x{work_at + 4 * i:08x} 0" for i in range(1, 4)))
    if args.period_us is not None or args.off:
        wanted = 0 if args.off else args.period_us
        refused = state()["refused"]
        openocd(f"mww 0x{wanted_at:08x} {wanted}")
        deadline = time.monotonic() + args.timeout
        while True:
            now = state()
            if now["refused"] != refused:
                print("the firmware refused to start the trigger: this "
                      "build's banks are not switched by reads with CE high, "
                      "or bank 0's hotspot has no line to pulse")
                return 3
            if now["periodUs"] == wanted:
                break
            if time.monotonic() > deadline:
                raise SwdError("the trigger was not taken (is the main loop "
                               "running?)")
            time.sleep(0.2)

    # The counters, the firmware's timer and the state in one OpenOCD run:
    # read in runs apart, a running trigger moves on by several pulses
    # between them.
    words = read_words(
        [banks_at + 4 * i for i in range(3)]
        + [work_at + 4 * i for i in range(4)] + [TIMER0_TIMERAWL]
        + [state_at + 4 * i for i in range(len(TRIGGER_FIELDS))])
    switches, _current, strays = words[0:3]
    calls, longest, last, late = words[3:7]
    timer = words[7]
    s = dict(zip(TRIGGER_FIELDS, words[8:]))
    if not s["periodCycles"]:
        print("trigger: never started since boot")
    else:
        ns = 1e9 / s["clkSysHz"]
        bit = (s["hotspot"] ^ s["rest"]).bit_length() - 1
        running = s["periodUs"] != 0
        if running:
            elapsed = (timer - s["startedAtUs"]) & 0xFFFFFFFF
            done, runs = switches - s["switchesAtStart"], \
                calls - s["callsAtStart"]
        else:
            elapsed = (s["stoppedAtUs"] - s["startedAtUs"]) & 0xFFFFFFFF
            done, runs = s["switchesAtStop"] - s["switchesAtStart"], \
                s["callsAtStop"] - s["callsAtStart"]
        period_us = s["periodCycles"] * ns / 1e3
        pulses = elapsed / period_us
        print(f"trigger: {'running' if running else 'stopped'}; a read of "
              f"${s['hotspot']:03X} every {period_us:.1f} us "
              f"({s['periodCycles']} cycles), held "
              f"{s['pulseCycles'] * ns:.0f} ns, ${s['rest']:03X} between "
              f"(A{bit} pulsed)")
        print(f"  {'for' if running else 'ran'} {elapsed / 1e6:.3f} s: "
              f"{pulses:.1f} periods, {done & 0xFFFFFFFF} switches, "
              f"{runs & 0xFFFFFFFF} runs of the work")
    print(f"  banks: {switches} switches, {strays} strays; page work: "
          f"{calls} runs, longest {longest} cycles, last {last}, {late} "
          "ended with a hotspot report waiting")
    if s["refused"]:
        print(f"  starts refused since boot: {s['refused']}")
    return 0


# main.c's VcsromHandover and benchtest.h's BenchHandover, word by word.
HANDOVER_FIELDS = ("mark", "asked", "triggered", "timeouts", "outcome",
                   "triggerUs")
HANDOVER_PULSE_FIELDS = ("widthNs", "pulseCycles", "periodCycles", "clkSysHz",
                         "rest", "line", "watches", "taken", "runs", "refused")
HANDOVER_OUTCOMES = {0: "in progress", 1: "TRIGGERED", 3: "TIMEOUT"}
HANDOVER_TRIGGERED = 1
HANDOVER_TRIGGER = 0xFF0       # handover.h: A0-A11 of the routine's one read
HANDOVER_WAIT_CYCLES = 329221  # handover.h: the trigger to the reset vector
CPU_HZ = {"PAL": 1182298, "NTSC": 1193182}  # the 6507's clock
NTSC_FRAMES_FROM = 55          # frames a second: 50 is PAL, 60 NTSC
HANDOVER_REBOOT_S = 2.6        # the reboot, then main()'s first-address wait


def cmd_handover(args: argparse.Namespace) -> int:
    """The hand-over of a --handover build. Alone: its record. --ask: the
    board writes the go word, watches for the trigger and reboots when the
    6507 read it (a console running the build's ROM, or the bench's pulses).
    --pulse-ns and --sweep make the board read the trigger's address itself
    by pulsing one address line: they drive A0-A11 and CE, only with the
    board OUT of the console. No halt."""
    elf = running_elf(args.elf)
    names = ("vcsromHandoverAsk", "vcsromHandover", "vcsromBenchHandover",
             "vcsromBenchHandoverWatch", "vcsromBenchHandoverState")
    sym = elf_symbols(elf, *names)
    if len(sym) != len(names):
        raise SwdError(f"{os.path.basename(elf)} has no hand-over (it comes "
                       "with --handover)")
    ask_at, record_at, pulse_at, watch_at, state_at = (sym[n][0]
                                                       for n in names)

    def record() -> dict[str, int]:
        return dict(zip(HANDOVER_FIELDS, struct.unpack(
            f"<{len(HANDOVER_FIELDS)}I",
            read_memory(record_at, 4 * len(HANDOVER_FIELDS)))))

    def state() -> dict[str, int]:
        return dict(zip(HANDOVER_PULSE_FIELDS, struct.unpack(
            f"<{len(HANDOVER_PULSE_FIELDS)}I",
            read_memory(state_at, 4 * len(HANDOVER_PULSE_FIELDS)))))

    def pulse(width_ns: int) -> dict[str, int] | None:
        """Start the pulses at `width_ns` (0 stops them): the state once the
        firmware took it, None when it refused."""
        refused = state()["refused"]
        openocd(f"mww 0x{pulse_at:08x} {width_ns}")
        deadline = time.monotonic() + args.timeout
        while True:
            now = state()
            if now["refused"] != refused:
                return None
            if now["widthNs"] == width_ns:
                return now
            if time.monotonic() > deadline:
                raise SwdError("the pulses were not taken (is the main loop "
                               "running?)")
            time.sleep(0.1)

    if (args.pulse_ns is not None or args.sweep) and not args.not_in_console:
        print("the pulses drive A0-A11 and CE: start them only with the "
              "board out of the console, and say so with --not-in-console",
              file=sys.stderr)
        return 2
    if args.pulse_ns is not None and args.pulse_ns <= 0:
        print("--pulse-ns: a width in nanoseconds, above 0 (--off stops the "
              "pulses)", file=sys.stderr)
        return 2

    status = 0
    if args.off:
        pulse(0)
    if args.pulse_ns is not None and pulse(args.pulse_ns) is None:
        print("the firmware refused the pulse: too short or too long for "
              "the slice")
        return 3
    if args.sweep:
        # Each width: the pulses, then a counted run of watches, one a period.
        print(f"the stay, {args.watches} watches a width (HANDOVER_STAY_NS "
              "is what a read must hold):")
        # Never: every width up to it had no watch taken. Always: every
        # width from it up had all of them (between the two, some).
        always, never, some = None, None, False
        for width in range(args.sweep_from, args.sweep_to + 1,
                           args.sweep_step):
            if pulse(width) is None:
                print(f"  {width} ns: refused")
                continue
            runs = state()["runs"]
            openocd(f"mww 0x{watch_at:08x} {args.watches}")
            deadline = time.monotonic() + args.timeout
            while state()["runs"] == runs:
                if time.monotonic() > deadline:
                    raise SwdError("the watches did not end")
                time.sleep(0.1)
            s = state()
            made = s["pulseCycles"] * 1e9 / s["clkSysHz"]
            print(f"  {made:6.1f} ns ({s['pulseCycles']} cycles): taken "
                  f"{s['taken']} of {s['watches']}")
            if s["taken"] == 0 and not some:
                never = made
            else:
                some = True
            if s["taken"] != s["watches"]:
                always = None
            elif always is None:
                always = made
        pulse(0)
        print("  never taken up to: "
              + (f"{never:.1f} ns" if never is not None else "none")
              + "; always taken from: "
              + (f"{always:.1f} ns" if always is not None else "none"))
        status = 0 if always is not None and never is not None else 3

    if args.ask:
        before = record()
        openocd(f"mww 0x{ask_at:08x} 1")
        deadline = time.monotonic() + args.timeout
        while True:
            now = record()
            if now["asked"] != before["asked"] and now["outcome"] != 0:
                break
            if time.monotonic() > deadline:
                raise SwdError("the hand-over was not taken (is the main "
                               "loop running?)")
            time.sleep(0.1)
        if now["outcome"] == HANDOVER_TRIGGERED:
            time.sleep(HANDOVER_REBOOT_S)
        else:
            status = 3

    r = record()
    print(f"hand-over: asked {r['asked']} times since power-on, "
          f"{r['triggered']} triggered (the board rebooted), "
          f"{r['timeouts']} with no trigger (nothing changed)")
    if r["asked"]:
        outcome = HANDOVER_OUTCOMES.get(r["outcome"], f"?{r['outcome']}")
        print(f"  the last: {outcome}, {r['triggerUs']} us after the go "
              "word")
    if args.ask and r["outcome"] == HANDOVER_TRIGGERED:
        # After the reboot: when the board served again, and the 6507's
        # first read, which is the reset vector 329,221 cycles after the
        # trigger. From the two, how long no ROM was served.
        boot = ("vcsromLive", "vcsromReadyUs", "vcsromFirstAddrCount",
                "vcsromFirstAddr", "vcsromFirstAddrUs", "vcsromFrameRate")
        bsym = elf_symbols(elf, *boot)
        live, ready, nfirst, first, first_us, rate = read_words(
            [bsym[n][0] for n in boot])
        print(f"  after the reboot: ROM served {'yes' if live else 'NO'}, "
              f"{ready} us after the timer started")
        if nfirst and first in (0xFFC, 0xFFD):
            tv = "NTSC" if rate >= NTSC_FRAMES_FROM else "PAL"
            wait_us = HANDOVER_WAIT_CYCLES * 1e6 / CPU_HZ[tv]
            gap_us = wait_us - first_us + ready
            print(f"  the 6507 came back through its reset vector "
                  f"(${0xF000 | first:04X}) {first_us - ready} us after the "
                  f"board served; with {tv}'s wait of {wait_us / 1e3:.1f} ms "
                  f"the board served nothing for about {gap_us / 1e3:.1f} ms")
        elif nfirst:
            print(f"  the first address after serving: ${0xF000 | first:04X}"
                  ": NOT the reset vector")
            status = 3
        else:
            print("  no address after serving: no console (the bench's "
                  "pulses end with the reboot)")
    s = state()
    if s["widthNs"]:
        ns = 1e9 / s["clkSysHz"]
        print(f"  pulses: running; ${HANDOVER_TRIGGER:03X} for "
              f"{s['pulseCycles'] * ns:.1f} ns every "
              f"{s['periodCycles'] * ns / 1e3:.1f} us, ${s['rest']:03X} "
              f"between (A{s['line']} pulsed)")
    return status


MARGIN_STEPS = (1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0,
                8.0, 10.0, 12.0, 16.0)


def cmd_margin(args: argparse.Namespace) -> int:
    """Slow the engine's state machines step by step while the console runs
    the test ROM, until it fails (fail marks) or stops (frame rate). The
    divider goes back to 1.0 at the end; a console that stopped needs a power
    cycle."""
    elf = running_elf(args.elf)
    names = ("vcsromPioClkdiv", "vcsromFrameMarks", "vcsromFrameRate",
             "vcsromFailMarks")
    sym = elf_symbols(elf, *names)
    if len(sym) != len(names):
        raise SwdError(f"{os.path.basename(elf)} has no margin knob")
    knob = sym["vcsromPioClkdiv"][0]
    marks = [sym[n][0] for n in names[1:]]
    frames0, rate0, fails0 = read_words(marks)
    if rate0 < args.min_rate:
        raise SwdError(f"the console is not running the test ROM ({rate0} "
                       "frames in the last second)")
    print(f"start: {rate0} frames a second, {fails0} fail marks")
    failed_at = None
    try:
        for div in MARGIN_STEPS:
            if div > args.max:
                break
            fixed = round(div * 256)
            openocd(f"mww 0x{knob:08x} 0x{fixed:x}")
            time.sleep(args.dwell)
            frames, rate, fails = read_words(marks)
            ok = fails == fails0 and rate >= args.min_rate
            print(f"divider {div:5.2f}: {rate} frames a second, "
                  f"{fails - fails0} new fail marks -> {'ok' if ok else 'FAILED'}")
            if not ok:
                failed_at = div
                break
            frames0, fails0 = frames, fails
    finally:
        openocd(f"mww 0x{knob:08x} 0x100")
    if failed_at is None:
        print("no failure up to the last divider tried")
        return 0
    print(f"first failure at divider {failed_at:.2f}; the console may need a "
          "power cycle")
    return 3


def cmd_word(args: argparse.Namespace) -> int:
    try:
        address = int(args.what, 0)
        label = f"0x{address:08x}"
    except ValueError:
        elf = running_elf(args.elf)
        sym = elf_symbols(elf, args.what).get(args.what)
        if not sym:
            raise SwdError(f"{os.path.basename(elf)} has no symbol {args.what}")
        address = sym[0]
        label = f"{args.what} (0x{address:08x})"
    if args.set is not None:
        # A plain write over the bus, no halt: the RP keeps serving. Only
        # SRAM: a write into the flash window does nothing useful.
        if touches_flash([(address, 4)]):
            raise SwdError(f"{label} is in the flash window: not written")
        openocd(f"mww 0x{address:08x} 0x{int(args.set, 0) & 0xFFFFFFFF:08x}")
    value = read_word(address)
    print(f"{label}: 0x{value:08x} ({value})")
    return 0


def cmd_load(args: argparse.Namespace) -> int:
    """A file written into SRAM at a symbol (its whole size) or an address,
    with plain writes over the bus as `word --set`: no halt, the RP keeps
    serving. Read back and compared."""
    with open(args.file, "rb") as f:
        data = f.read()
    try:
        address = int(args.what, 0)
        label = f"0x{address:08x}"
    except ValueError:
        elf = running_elf(args.elf)
        sym = elf_symbols(elf, args.what).get(args.what)
        if not sym:
            raise SwdError(f"{os.path.basename(elf)} has no symbol {args.what}")
        address, size = sym
        label = f"{args.what} (0x{address:08x})"
        if len(data) != size:
            raise SwdError(f"{args.file} is {len(data)} bytes, {args.what} "
                           f"{size}: not written")
    if not data or len(data) % 4:
        raise SwdError(f"{args.file}: {len(data)} bytes, not whole words")
    if address % 4:
        raise SwdError(f"{label} is not word-aligned: not written")
    if touches_flash([(address, len(data))]):
        raise SwdError(f"{label} is in the flash window: not written")
    words = struct.unpack(f"<{len(data) // 4}I", data)
    openocd(*(f"mww 0x{address + 4 * i:08x} 0x{w:08x}"
              for i, w in enumerate(words)))
    back = read_memory(address, len(data))
    if back != data:
        raise SwdError(f"{label}: read back differs from {args.file}")
    print(f"{label}: {len(data)} bytes written from {args.file}, read back")
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="swd.py",
        description="Read, check and drive the RP2350 through the Debug Probe.")
    sub = p.add_subparsers(dest="cmd", required=True)

    r = sub.add_parser("running", help="wait until the RP runs the ELF")
    r.add_argument("elf")
    r.add_argument("--timeout", type=float, default=10.0)
    r.set_defaults(func=cmd_running)

    v = sub.add_parser("verify", help="compare the flash with each ELF")
    v.add_argument("elf", nargs="+")
    v.set_defaults(func=cmd_verify)

    b = sub.add_parser("build-id", help="read the build ID from flash")
    b.add_argument("elf", nargs="*")
    b.set_defaults(func=cmd_build_id)

    m = sub.add_parser("read", help="dump a memory range to a file")
    m.add_argument("address")
    m.add_argument("length")
    m.add_argument("outfile")
    m.set_defaults(func=cmd_read)

    w = sub.add_parser("word", help="one 32-bit word, at an address or a symbol")
    w.add_argument("what", metavar="SYMBOL|ADDRESS")
    w.add_argument("--elf", help="take the symbol from this ELF: no flash "
                   "read, so the cores are not halted")
    w.add_argument("--set", metavar="VALUE",
                   help="write VALUE first (SRAM only, no halt)")
    w.set_defaults(func=cmd_word)

    ld = sub.add_parser("load", help="write a file into SRAM, no halt")
    ld.add_argument("file")
    ld.add_argument("what", metavar="SYMBOL|ADDRESS",
                    help="a symbol (the file must be its size) or an address")
    ld.add_argument("--elf", help="take the symbol from this ELF: no flash "
                    "read, so the cores are not halted")
    ld.set_defaults(func=cmd_load)

    g = sub.add_parser("program", help="flash the ELF and reset")
    g.add_argument("elf", nargs="+")
    g.set_defaults(func=cmd_program)

    rs = sub.add_parser("resume", help="release both cores from a debug halt")
    rs.set_defaults(func=cmd_resume)

    rst = sub.add_parser("reset", help="reset the whole chip, watchdog-style")
    rst.set_defaults(func=cmd_reset)
    bs = sub.add_parser("bootsel", help="reset into the boot ROM's BOOTSEL "
                        "mode, for picotool")
    bs.set_defaults(func=cmd_bootsel)

    bd = sub.add_parser("board", help="which board, build type and build")
    bd.set_defaults(func=cmd_board)

    cr = sub.add_parser("crash", help="explain the last reset")
    cr.add_argument("--elf")
    cr.set_defaults(func=cmd_crash)

    hp = sub.add_parser("heap", help="heap size, peak and free space")
    hp.add_argument("--elf")
    hp.add_argument("--watch", type=float, metavar="SECONDS")
    hp.add_argument("--csv", metavar="FILE")
    hp.set_defaults(func=cmd_heap)

    sk = sub.add_parser("stack", help="how deep core 0's stack went")
    sk.add_argument("--elf")
    sk.add_argument("--mark", action="store_true",
                    help="start again: mark what is free, no halt")
    sk.set_defaults(func=cmd_stack)

    pm = sub.add_parser("postmortem", help="halt, dump backtraces, resume")
    pm.add_argument("--elf")
    pm.add_argument("--leave-halted", action="store_true")
    pm.set_defaults(func=cmd_postmortem)

    pi = sub.add_parser("pio", help="the running state machines")
    pi.set_defaults(func=cmd_pio)

    ck = sub.add_parser("clock", help="clk_sys, core voltage and the flash "
                        "interface")
    ck.set_defaults(func=cmd_clock)

    st = sub.add_parser("state", help="is the ROM served, and since when")
    st.add_argument("--elf")
    st.set_defaults(func=cmd_state)

    bn = sub.add_parser("bench", help="the loopback test of the bus engine "
                        "(board OUT of the console)")
    bn.add_argument("--not-in-console", action="store_true",
                    help="confirm the board is not in the console")
    bn.add_argument("--dma-load", action="store_true",
                    help="run the walk and the selects with a DMA channel "
                    "copying SRAM flat out")
    bn.add_argument("--timeout", type=float, default=20.0)
    bn.add_argument("--elf")
    bn.set_defaults(func=cmd_bench)

    tr = sub.add_parser("trigger", help="the paced trigger of a --pagework "
                        "build: bank 0's hotspot read once a period (board "
                        "OUT of the console to start it); alone, its state")
    tr.add_argument("--period-us", type=int, metavar="US",
                    help="start it, or change its period")
    tr.add_argument("--off", action="store_true", help="stop it")
    tr.add_argument("--clear", action="store_true",
                    help="zero the page work's longest, last and late first")
    tr.add_argument("--not-in-console", action="store_true",
                    help="confirm the board is not in the console")
    tr.add_argument("--timeout", type=float, default=10.0)
    tr.add_argument("--elf")
    tr.set_defaults(func=cmd_trigger)

    ho = sub.add_parser("handover", help="the hand-over of a --handover "
                        "build: --ask for it; --pulse-ns and --sweep read "
                        "the trigger's address from the board itself (board "
                        "OUT of the console); alone, its record")
    ho.add_argument("--ask", action="store_true",
                    help="write the go word, watch for the trigger, reboot "
                    "when the 6507 read it")
    ho.add_argument("--pulse-ns", type=int, metavar="NS",
                    help="start the pulses: the trigger's address held NS "
                    "every period")
    ho.add_argument("--off", action="store_true", help="stop the pulses")
    ho.add_argument("--sweep", action="store_true",
                    help="count the watches that take a pulse, width by "
                    "width: the stay as the board measures it")
    ho.add_argument("--sweep-from", type=int, default=200, metavar="NS")
    ho.add_argument("--sweep-to", type=int, default=420, metavar="NS")
    ho.add_argument("--sweep-step", type=int, default=10, metavar="NS")
    ho.add_argument("--watches", type=int, default=2000, metavar="N",
                    help="watches a width in --sweep")
    ho.add_argument("--not-in-console", action="store_true",
                    help="confirm the board is not in the console")
    ho.add_argument("--timeout", type=float, default=10.0)
    ho.add_argument("--elf")
    ho.set_defaults(func=cmd_handover)

    mg = sub.add_parser("margin", help="slow the engine step by step while "
                        "the console runs the test ROM, until it fails")
    mg.add_argument("--dwell", type=float, default=3.0,
                    help="seconds at each divider")
    mg.add_argument("--max", type=float, default=16.0,
                    help="the largest divider to try")
    mg.add_argument("--min-rate", type=int, default=45,
                    help="frames a second below which the console stopped")
    mg.add_argument("--elf")
    mg.set_defaults(func=cmd_margin)

    gd = sub.add_parser("gdb", help="GDB on the running RP, with this "
                        "firmware's commands (tools/dev/gdb); --ex for batch "
                        "commands, --seconds for a timed run of breakpoint "
                        "scripts")
    gd.add_argument("--script", action="append", default=[],
                    help="a GDB script to load (repeatable)")
    gd.add_argument("--ex", action="append", default=[],
                    help="a GDB command to run in batch (repeatable)")
    gd.add_argument("--seconds", type=float,
                    help="run the scripts' breakpoints for this long, then "
                    "resume and detach")
    gd.add_argument("--elf")
    gd.set_defaults(func=cmd_gdb)
    return p


def main() -> int:
    args = build_parser().parse_args()
    try:
        return args.func(args)
    except (SwdError, subprocess.CalledProcessError, OSError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
