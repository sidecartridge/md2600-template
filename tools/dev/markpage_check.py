#!/usr/bin/env python3
"""markpage_check: a 2600 program uses the mark page as the board expects.

    markpage_check.py [--tv PAL|NTSC] check ROM.bin      ROM.sym beside it
    markpage_check.py [--tv PAL|NTSC] selftest ROM.bin   faults it must catch

rp/src/include/markpage.h names every byte of $FE00-$FEFF in use. check needs
all of:

- the names: the frame mark's and the go word's in the ROM's symbols, at the
  header's addresses; any other name the ROM has on the page, in the header
  too (MARKPAGE_X is the ROM's MARK_X, MARKPAGE_GO its HANDOVER_GO, a
  MARKPAGE_TEXT_X its TEXT_X; MARKPAGE_X_BYTES says X is that many bytes);
- the image: the page's bytes with no name empty ($00, or the assembler's
  $FF), so no code and no data;
- the reads, over FRAMES frames on emuMD2600's Stella, by any of the page's
  addresses with A12 high ($1Exx to $FExx): the frame mark in its order, once
  a frame; the go word at most once a frame; no fail mark; no write and no
  fetch of code; no other read, nor a dummy one, which an index that crosses a
  page makes; the standard's lines in the last frame;
- the place: the frame mark on the scanline where VSYNC ends, at the same
  cycle every frame.

selftest puts one fault at a time into a copy of the ROM, or its names, and
needs check to say that and nothing else.

Exit 0 when all of it holds, 3 when not, 1 when the emulator cannot be run.
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

import emu_check

REPO = Path(__file__).resolve().parents[2]
PAGE = 0xE00
FRAMES = 90        # the hand-over test ROM reads its go word from frame 60 on
PLACE_FRAMES = 8
VSYNC = 0x00       # the TIA's
LINE_CYCLES = 76
EMPTY = (0x00, 0xFF)
SELFTEST_FRAMES = 20
FREE = 0x700       # selftest's code goes here: $F700, free in the ROM


def header() -> dict[str, int]:
    text = "".join((REPO / "rp/src/include" / name).read_text()
                   for name in ("handover.h", "markpage.h"))
    values = dict(re.findall(r"^\s*#\s*define\s+(\w+)\s+(\w+)", text, re.M))
    page = {name[len("MARKPAGE_"):]: int(values.get(value, value).rstrip("Uu"), 0)
            for name, value in values.items() if name.startswith("MARKPAGE_")}
    # X_BYTES makes X a run of bytes: X, X+1, X+2...
    for name in [n for n in page if n.endswith("_BYTES")]:
        first, count = name[:-len("_BYTES")], page.pop(name)
        page.update({f"{first}+{i}": page[first] + i for i in range(1, count)})
    return page


def in_rom(name: str) -> str:
    """The ROM's name for one of the header's."""
    if name == "GO":
        return "HANDOVER_GO"
    return name if name.startswith("TEXT_") else "MARK_" + name


def symbols(text: str) -> dict[str, int]:
    return {n: int(v, 16) for n, v in
            re.findall(r"^(\w+)\s+([0-9a-f]{4})\b", text, re.M)}


def names(page: dict, sym: dict) -> list[str]:
    problems = []
    # The board's marks and the ones emu_check.py looks for.
    for mark, known in (("FRAME", emu_check.FRAME_MARK), ("FAIL", emu_check.FAIL_MARK)):
        if tuple(page.get(f"{mark}_{i}") for i in (1, 2, 3)) != known:
            problems.append(f"markpage.h's {mark} mark is not emu_check.py's")
    if len(set(page.values())) != len(page):
        problems.append("two names of markpage.h on one byte")
    problems += [f"MARKPAGE_{n} is not on the mark page"
                 for n, offset in page.items() if offset & ~0xFF != PAGE]
    asm = {in_rom(n): 0xF000 | offset for n, offset in page.items()}
    for name, address in asm.items():
        if name in sym and sym[name] != address:
            problems.append(f"{name}: the ROM's ${sym[name]:04X}, the board's "
                            f"${address:04X}")
        elif name not in sym and (name.startswith("MARK_FRAME_")
                                  or name == "HANDOVER_GO"):
            problems.append(f"the ROM has no {name}")
    # REGION_END, which txttool.py wants, is where the code before it ends.
    problems += [f"{n} at ${at:04X}: not in markpage.h" for n, at in sym.items()
                 if at & ~0xFF == 0xF000 | PAGE and n not in asm
                 and (n, at) != ("REGION_END", 0xF000 | PAGE)]
    return problems


def image(page: dict, rom: bytes) -> list[str]:
    used = [a for a in range(PAGE, PAGE + 0x100)
            if a not in page.values() and rom[a] not in EMPTY]
    return [f"code or data on the page at ${0xF000 | used[0]:04X}"] if used else []


def reads(page: dict, rom: str, tv: str, frames: int) -> list[str]:
    # The trace compares A0-A12, so it has the page's mirrors too, and no
    # address of the RIOT's or the TIA's.
    result = emu_check.run(rom, tv, frames, trace_at="1E00-1EFF")
    problems = []
    lines = result.report["lines"][-1]
    if lines != emu_check.LINES[tv]:
        problems.append(f"frame: {lines} lines, not {emu_check.LINES[tv]} ({tv})")
    for what, kinds in (("a write to", ("write",)), ("code run from", ("op", "arg"))):
        found = [a.addr & 0xFFF for a in result.trace if a.kind in kinds]
        if found:
            problems.append(f"{what} the mark page: ${0xF000 | found[0]:04X}")
    read = [a.addr & 0xFFF for a in result.trace if a.kind == "read"]
    stray = sorted(set(read) - set(page.values()))
    if stray:
        problems.append("a read not in markpage.h: " + ", ".join(
            f"${0xF000 | a:04X}" for a in stray[:8]))
    if set(read) & {page[f"FAIL_{i}"] for i in (1, 2, 3)}:
        problems.append("the ROM reads the fail mark: a check of its own failed")
    frame = [page[f"FRAME_{i}"] for i in (1, 2, 3)]
    marks = [a for a in read if a in frame]
    count = len(marks) // 3  # the run may stop inside a mark
    if marks[:count * 3] != frame * count:
        problems.append("the frame mark is not read in its order")
    if abs(count - frames) > 1:
        problems.append(f"{count} frame marks in {frames} frames")
    if any(a == b == page["GO"] for a, b in zip(read, read[1:])):
        problems.append("the go word read twice in a frame")
    return problems or emu_check.dummy_reads(
        result.trace, 0xF000 | PAGE, 0xF000 | PAGE | 0xFF, frames)


def place(page: dict, rom: str, tv: str) -> list[str]:
    """Where the beam is at each read of the mark: after the store that ends
    VSYNC, on its scanline. The first frames are the emulator's own
    settling."""
    mark = 0x1000 | page["FRAME_1"]
    trace = emu_check.run(rom, tv, PLACE_FRAMES,
                          trace_at=f"{VSYNC:X},{mark:X}").trace
    # A read of VSYNC's address is a collision register's.
    stops = [a for a in trace if a.kind == ("read" if a.addr & 0x1000 else "write")]
    marks = []
    for before, a in zip(stops, stops[1:]):
        if a.kind == "read":
            ends_vsync = before.kind == "write" and before.value & 2 == 0
            same_line = (a.cycle - before.cycle < LINE_CYCLES
                         and a.clock > before.clock)
            marks.append((ends_vsync and same_line, a.clock))
    marks = marks[2:]
    if len(marks) < PLACE_FRAMES // 2:
        return [f"the mark's place: seen in {len(marks)} frames only"]
    if not all(right for right, _ in marks):
        return ["the frame mark is not on the scanline where VSYNC ends"]
    if len({clock for _, clock in marks}) != 1:
        return ["the frame mark is not at the same cycle every frame"]
    return []


def selftest(page: dict, rom: bytes, sym: str, tv: str) -> list[str]:
    first = bytes((0x2C, page["FRAME_1"] & 0xFF, 0xFE))  # bit MARK_FRAME_1
    call = bytes((0x20, FREE & 0xFF, 0xF0 | FREE >> 8))  # jsr FREE
    if rom.count(first) != 1 or set(rom[FREE:FREE + 16]) - set(EMPTY):
        return ["selftest: this ROM cannot take the faults"]

    def with_code(code: bytes) -> bytes:
        """`bit MARK_FRAME_1` replaced by a call to `code`."""
        changed = bytearray(rom.replace(first, call))
        changed[FREE:FREE + len(code) + 1] = code + b"\x60"
        return bytes(changed)

    data = bytearray(rom)
    data[PAGE + 0x80] = 0x60
    ok_sym = symbols(sym)
    faults = (  # what, what check must say, how it is found
        ("a mark at another address", "MARK_FRAME_1: the ROM's $FE11",
         lambda _: names(page, {**ok_sym, "MARK_FRAME_1": 0xFE11})),
        ("a name the board does not have", "MARK_NEW at $FE70",
         lambda _: names(page, {**ok_sym, "MARK_NEW": 0xFE70})),
        ("a byte of code", "code or data on the page at $FE80",
         lambda _: image(page, bytes(data))),
        ("a read of $FE21", "a read not in markpage.h: $FE21",
         lambda run: reads(page, run(with_code(first + b"\x2c\x21\xfe")), tv,
                           SELFTEST_FRAMES)),
        ("a read of $FE21 by its mirror $DE21", "a read not in markpage.h: $FE21",
         lambda run: reads(page, run(with_code(first + b"\x2c\x21\xde")), tv,
                           SELFTEST_FRAMES)),
        # ldx #$20 / lda $FEF0,x: reads $FE10, then $FF10.
        ("an index across the page", "dummy reads of $FE10",
         lambda run: reads(page, run(with_code(first + b"\xa2\x20\xbd\xf0\xfe")),
                           tv, SELFTEST_FRAMES)),
        # sta WSYNC, then the mark.
        ("a mark a line late", "not on the scanline where VSYNC ends",
         lambda run: place(page, run(with_code(b"\x85\x02" + first)), tv)),
        # lda FRAMES / lsr / bcc +0: a cycle more in every other frame.
        ("a mark that wanders", "not at the same cycle every frame",
         lambda run: place(page, run(with_code(b"\xa5\x82\x4a\x90\x00" + first)), tv)),
    )
    problems = []
    with tempfile.TemporaryDirectory() as folder:
        def run(changed: bytes) -> str:
            path = Path(folder) / "fault.bin"
            path.write_bytes(changed)
            return str(path)
        for what, said, find in faults:
            found = find(run)
            if not found or any(said not in problem for problem in found):
                problems.append(f"{what}: check says {found or 'nothing'}")
    if not problems:
        print(f"markpage: {len(faults)} faults, each caught for its own reason ({tv})")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("mode", choices=("check", "selftest"))
    ap.add_argument("rom", type=Path)
    ap.add_argument("--tv", choices=("PAL", "NTSC"), default="PAL")
    args = ap.parse_args()
    path = args.rom.resolve()
    page, rom, sym = header(), path.read_bytes(), path.with_suffix(".sym").read_text()
    try:
        if args.mode == "selftest":
            problems = selftest(page, rom, sym, args.tv)
        else:
            problems = names(page, symbols(sym)) + image(page, rom)
            problems += (reads(page, str(path), args.tv, FRAMES)
                         + place(page, str(path), args.tv))
            if not problems:
                print(f"markpage: the frame mark once a frame where VSYNC ends, "
                      f"nothing else on the page but its names ({args.tv})")
    except emu_check.EmulatorError as e:
        print(f"markpage_check: {e}", file=sys.stderr)
        return 1
    for problem in problems:
        print(f"FAIL {problem}")
    return 3 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
