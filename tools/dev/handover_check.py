#!/usr/bin/env python3
"""handover_check: the hand-over's contract, and the hand-over test ROM's
accesses to the cartridge on Stella.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/handover_check.py at commit 3ad0d6d, unchanged.

    handover_check.py agree SYM
    handover_check.py [--tv PAL|NTSC] [--frames N] go|stay ROM

agree: the board's and the 6507's definitions (rp/src/include/handover.h
against target/atari2600/src/handover.inc) give the same go word, trigger
and RAM address; the routine in the built test ROM (found through SYM, its
.sym, beside its .bin) is the header's, byte for byte; and those bytes, run
here cycle by cycle, read the trigger once, touch no other cartridge address
and read the reset vector HANDOVER_WAIT_CYCLES cycles later. Then the
header's handover_go, compiled for this machine with byte entries and with
the drive mask's 16-bit ones: it changes the go word's entry alone, to the go
value, and with the mask leaves it driven. Needs a host C compiler (`cc`).

go, stay: runs ROM (src/handrom.asm) for N frames with every access to the
cartridge traced, and looks at those an instruction in RAM makes (the
routine's: the trace names the instruction of each access), at the program's
reads of the go word, at the frame mark, and at any access to the trigger's
address, whoever makes it.
- stay: the go word is read every frame from GO_FRAMES on, nothing touches
  the trigger's address and nothing in RAM touches the cartridge; the last
  frame has the standard's lines and the frame counter is N.
- go: the go word is read once, then the trigger once, then nothing of the
  cartridge, not a fetch either, until the reset vector's two bytes,
  HANDOVER_WAIT_CYCLES cycles after the trigger; the ROM starts again (its
  frame counter restarts) and no frame mark is read meanwhile.

Exit status 0 on PASS, 3 on FAIL, 1 when the emulator cannot be run.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_check  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
HEADER = REPO / "rp/src/include/handover.h"
INCLUDE = REPO / "target/atari2600/src/handover.inc"
LINES = {"PAL": 312, "NTSC": 262}
GO_FRAMES = 60            # handrom.asm's: the go word is read from here on
MARK_PAGE = 0xE
FRAME_MARK = 0xFE10
VECTOR = 0x1FFC
CARTRIDGE = 0x1000        # A12
BUS = 0x1FFF              # the 6507's 13 address lines


def header() -> dict:
    text = HEADER.read_text()
    found = {m.group(1): int(m.group(2), 0) for m in re.finditer(
        r"^#define HANDOVER_(\w+) (0x[0-9A-Fa-f]+|\d+)U", text, re.M)}
    body = re.search(r"#define HANDOVER_ROUTINE\s*\\\n(.*?)\n\n", text, re.S)
    found["ROUTINE"] = bytes(int(b, 16) for b in re.findall(
        r"0x([0-9A-Fa-f]{2})", body.group(1))) if body else b""
    return found


def include() -> dict:
    return {m.group(1): int(m.group(2).lstrip("$"),
                            16 if m.group(2).startswith("$") else 10)
            for m in re.finditer(r"^HANDOVER_(\w+)\s*=\s*(\$[0-9A-Fa-f]+|\d+)",
                                 INCLUDE.read_text(), re.M)}


def walk(code: bytes, base: int) -> tuple[list, list]:
    """The routine run cycle by cycle from `base`: every address the 6507
    puts on the bus, as (cycle, address), until it has read a vector; and
    the vector's address. Only its seven instructions are known."""
    mem = {base + i: b for i, b in enumerate(code)}
    bus, pc, x, y, zero, cycle = [], base, 0xFF, 0xFF, False, 0

    def read(addr: int) -> int:
        nonlocal cycle
        cycle += 1
        bus.append((cycle, addr))
        return mem.get(addr, 0)

    while True:
        op = read(pc)
        if op == 0xAD:                       # lda abs
            read(read(pc + 1) | read(pc + 2) << 8)
            pc += 3
        elif op in (0xA0, 0xA2):             # ldy #, ldx #
            value = read(pc + 1)
            if op == 0xA0:
                y = value
            else:
                x = value
            zero = value == 0
            pc += 2
        elif op in (0xCA, 0x88):             # dex, dey
            read(pc + 1)
            if op == 0xCA:
                x = (x - 1) & 0xFF
                zero = x == 0
            else:
                y = (y - 1) & 0xFF
                zero = y == 0
            pc += 1
        elif op == 0xD0:                     # bne
            offset = read(pc + 1)
            pc += 2
            if not zero:
                read(pc)
                pc += offset - 256 if offset & 0x80 else offset
        elif op == 0x6C:                     # jmp (abs)
            vector = read(pc + 1) | read(pc + 2) << 8
            read(vector)
            read(vector + 1)
            return bus, vector
        else:
            raise ValueError(f"${op:02X} at ${pc:02X}: not the routine's")


# handover_go on a bank of zeroes: the entry's size, the entries changed, the
# first of them and its value.
GO_DRIVER = r"""
#include <stdio.h>

#include "handover.h"

int main(void) {
  static RomemulEntry bank[ROMEMUL_ROM_SIZE];
  handover_go(bank);
  unsigned changed = 0;
  unsigned first = 0;
  for (unsigned i = ROMEMUL_ROM_SIZE; i-- > 0;) {
    if (bank[i] != 0) {
      changed++;
      first = i;
    }
  }
  printf("%u %u %u %u\n", (unsigned)sizeof(RomemulEntry), changed, first,
         (unsigned)bank[first]);
  return 0;
}
"""
DRIVEN = 0xFF00  # an entry's direction byte with the drive mask: all driven


def go_entries(rp: dict) -> list[str]:
    """The header's handover_go, run on this machine for both entry sizes."""
    cc = shutil.which("cc")
    if not cc:
        sys.exit("needs a host C compiler (cc)")
    problems, seen = [], []
    with tempfile.TemporaryDirectory() as tmp:
        driver = os.path.join(tmp, "driver.c")
        Path(driver).write_text(GO_DRIVER)
        for flags, size, entry in (
                ([], 1, rp["GO_VALUE"]),
                (["-DVCSROM_MASK=1"], 2, DRIVEN | rp["GO_VALUE"])):
            exe = os.path.join(tmp, f"go{size}")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                            *flags, "-I", str(HEADER.parent), driver, "-o",
                            exe], check=True)
            got = [int(v) for v in subprocess.run(
                [exe], capture_output=True, text=True, check=True
            ).stdout.split()]
            if got != [size, 1, rp["GO_OFFSET"], entry]:
                problems.append(
                    f"handover_go with {size}-byte entries: {got[1]} changed, "
                    f"the first ${got[2]:03X} = ${got[3]:X}; expected one, "
                    f"${rp['GO_OFFSET']:03X} = ${entry:X}")
            seen.append(f"${got[3]:X}")
    if not problems:
        print(f"handover_go writes the go word's entry alone: {seen[0]} as a "
              f"byte, {seen[1]} with the drive mask")
    return problems


def agree(sym: str) -> list[str]:
    rp, asm = header(), include()
    problems = []
    for what, a, b in (
            ("the go word", rp.get("GO_OFFSET"), asm.get("GO", 0) & 0xFFF),
            ("the go value", rp.get("GO_VALUE"), asm.get("GO_VALUE")),
            ("the trigger", rp.get("TRIGGER_ADDR"),
             asm.get("TRIGGER", 0) & 0xFFF),
            ("the RAM address", rp.get("RAM_ADDR"), asm.get("RAM")),
            ("the routine's size", rp.get("ROUTINE_BYTES"), asm.get("BYTES"))):
        if a is None or a != b:
            problems.append(f"{what}: the RP's {a}, the 6507's {b}")
    if problems:
        return problems
    if not asm["GO"] & CARTRIDGE or asm["GO"] >> 8 & 0xF != MARK_PAGE:
        problems.append(f"the go word ${asm['GO']:04X}: not in the mark page")
    if not asm["TRIGGER"] & CARTRIDGE or asm.get("VECTOR") != VECTOR:
        problems.append("the trigger or the vector is not a cartridge address")
    if rp["GO_VALUE"] in (0x00, 0xFF):
        problems.append("the go value is an empty ROM's byte")
    names = dict(re.findall(r"^(\w+)\s+([0-9a-f]{4})", Path(sym).read_text(),
                            re.M))
    if "HandoverRoutine" not in names:
        return problems + [f"{sym}: no HandoverRoutine"]
    at = int(names["HandoverRoutine"], 16) & 0xFFF
    rom = Path(sym).with_suffix(".bin").read_bytes()
    built = rom[at:at + rp["ROUTINE_BYTES"]]
    if built != rp["ROUTINE"] or len(built) != rp["ROUTINE_BYTES"]:
        problems.append(f"the routine: the ROM's {built.hex(' ')}, the RP's "
                        f"{rp['ROUTINE'].hex(' ')}")
        return problems
    if rom[rp["GO_OFFSET"]] == rp["GO_VALUE"]:
        problems.append(f"{sym}: the ROM is built with \"go\"")
    bus, vector = walk(built, rp["RAM_ADDR"])
    last = rp["RAM_ADDR"] + len(built) - 1
    cart = [(c, a) for c, a in bus if a & CARTRIDGE]
    stray = [a for c, a in bus
             if not a & CARTRIDGE and not rp["RAM_ADDR"] <= a <= last + 1]
    if [a for _, a in cart] != [asm["TRIGGER"], VECTOR, VECTOR + 1] \
            or vector != VECTOR:
        problems.append("the routine's cartridge reads: " + ", ".join(
            f"${a:04X}" for _, a in cart[:8]))
    elif cart[1][0] - cart[0][0] != rp["WAIT_CYCLES"]:
        problems.append(f"the wait: {cart[1][0] - cart[0][0]} cycles from the "
                        f"trigger to the vector, not {rp['WAIT_CYCLES']}")
    if stray:
        problems.append(f"the routine leaves its RAM: ${stray[0]:04X}")
    if not problems:
        print(f"the go word ${asm['GO']:04X} = ${rp['GO_VALUE']:02X}, the "
              f"trigger ${asm['TRIGGER']:04X}, the routine's {len(built)} "
              f"bytes at ${rp['RAM_ADDR']:02X}: one read of the trigger, "
              f"{rp['WAIT_CYCLES']} cycles in RAM, the reset vector")
        problems += go_entries(rp)
    return problems


def traced(rom: str, tv: str, frames: int, go: int, trigger: int):
    """The run, its trace holding of every access to the cartridge, in order:
    those an instruction in RAM makes (the routine's), the program's reads
    of the go word and of the frame mark, any access at all to the trigger's
    address (the board watches the bus, not who reads), and the first fetch
    from the cartridge after a trigger whose vector was not read (the 6507
    back another way)."""
    away = False

    def keep(access) -> bool:
        nonlocal away
        at = access.addr & BUS
        if access.kind in ("op", "arg"):
            back, away = away, False
            return back or at == trigger & BUS
        if access.pc is not None and not access.pc & CARTRIDGE:
            if at == trigger & BUS:
                away = True
            elif at == VECTOR + 1:
                away = False
            return True
        return at in (go & BUS, FRAME_MARK & BUS, trigger & BUS)

    return emu_check.run(rom, tv, frames, trace_at="1000-1FFF", keep=keep)


def run(mode: str, rom: str, tv: str, frames: int) -> list[str]:
    asm = include()
    go, trigger = asm["GO"], asm["TRIGGER"]
    result = traced(rom, tv, frames, go, trigger)
    problems = []
    ram = result.report["ram"]
    count = ram[0x82 - 0x80] | ram[0x83 - 0x80] << 8

    def by_program(access, addr: int) -> bool:
        return access.kind == "read" and access.addr & BUS == addr & BUS \
            and access.pc is not None and bool(access.pc & CARTRIDGE)

    def by_routine(access, addr: int) -> bool:
        return access.kind == "read" and access.addr & BUS == addr & BUS \
            and access.pc is not None and not access.pc & CARTRIDGE

    marks = sum(1 for a in result.trace if by_program(a, FRAME_MARK))
    seen = [a for a in result.trace if not by_program(a, FRAME_MARK)]
    checks = sum(1 for a in seen if by_program(a, go))
    if mode == "stay":
        lines = result.report["lines"][-1]
        if lines != LINES[tv]:
            problems.append(f"frame: {lines} lines")
        if abs(count - frames) > 1:
            problems.append(f"frame counter: {count} at frame {frames}")
        if abs(checks - (frames - GO_FRAMES)) > 2:
            problems.append(f"the go word read {checks} times in "
                            f"{frames - GO_FRAMES} frames")
        others = sorted({a.addr for a in seen if not by_program(a, go)})
        if others:
            problems.append("a cartridge read that is not the go word's: "
                            + ", ".join(f"${a:04X}" for a in others[:6]))
        print(f"stay: {frames} frames, {marks} frame marks, the go word read "
              f"{checks} times, the trigger never" if not problems else
              f"stay: {frames} frames, {marks} frame marks")
        return problems
    if len(seen) < 2 or not by_program(seen[0], go) \
            or not by_routine(seen[1], trigger):
        problems.append("no hand-over: the first reads are " + ", ".join(
            f"${a.addr:04X}" for a in seen[:4]))
        return problems
    after = seen[2:]
    back = next((i for i in range(len(after) - 1)
                 if by_routine(after[i], VECTOR)
                 and by_routine(after[i + 1], VECTOR + 1)), None)
    inside = after if back is None else after[:back]
    data = [a for a in inside if a.kind not in ("op", "arg")]
    if data:
        problems.append(f"a cartridge read while away: {len(data)}, the "
                        f"first ${data[0].addr:04X}")
    fetched = [a for a in inside if a.kind in ("op", "arg")]
    if fetched:
        problems.append(f"back in the cartridge at ${fetched[0].addr:04X} "
                        "by another way than the reset vector")
    wait = None
    if back is None:
        problems.append("the reset vector is not read after the trigger")
    else:
        wait = after[back].cycle - seen[1].cycle
        if wait != header()["WAIT_CYCLES"]:
            problems.append(f"the wait: {wait} cycles from the trigger to "
                            f"the vector, not {header()['WAIT_CYCLES']}")
    if marks != GO_FRAMES + count:
        problems.append(f"{marks} frame marks, not {GO_FRAMES + count}: the "
                        "marks were read while away, or a frame missed its")
    print(f"go: the go word at frame {GO_FRAMES}, the trigger "
          f"${trigger:04X} once, {wait} cycles away, back through the reset "
          f"vector; {count} frames since" if not problems else
          f"go: {len(seen)} accesses, {wait} cycles away")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=("agree", "go", "stay"))
    ap.add_argument("file", help="agree: the test ROM's .sym; go, stay: a ROM")
    ap.add_argument("--tv", default="PAL", choices=sorted(LINES))
    ap.add_argument("--frames", type=int, default=100)
    args = ap.parse_args()
    if args.mode == "agree":
        problems = agree(args.file)
    else:
        try:
            problems = run(args.mode, os.path.abspath(args.file), args.tv,
                           args.frames)
        except emu_check.EmulatorError as e:
            print(f"handover_check: {e}", file=sys.stderr)
            return 1
    for problem in problems:
        print("  " + problem)
    print("FAIL" if problems else "PASS")
    return 3 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
