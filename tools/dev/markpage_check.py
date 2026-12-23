#!/usr/bin/env python3
"""markpage_check: a 2600 program uses the mark page as the board expects.

    markpage_check.py [--tv PAL|NTSC] check ROM.bin      ROM.sym beside it
    markpage_check.py [--tv PAL|NTSC] selftest ROM.bin   faults it must catch

rp/src/include/markpage.h names every byte of $FE00-$FEFF in use. check needs
all of:

- the names: the frame mark's and the go word's in the ROM's symbols, at the
  header's addresses; any other name the ROM has on the page, in the header
  too (MARKPAGE_X is the ROM's MARK_X, MARKPAGE_GO its HANDOVER_GO);
- the image: the page's bytes with no name empty ($00, or the assembler's
  $FF), so no code and no data;
- the reads, over FRAMES frames on Gopher2600: the frame mark in its order,
  once a frame; the go word at most once a frame; no fail mark; no write; no
  other read, by any of the page's addresses with A12 high ($1Exx to $FExx),
  nor a dummy one of $FExx, which an index that crosses a page makes;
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
EMPTY = (0x00, 0xFF)
SELFTEST_FRAMES = 20
FREE = 0x700       # selftest's code goes here: $F700, free in the ROM


def header() -> dict[str, int]:
    text = "".join((REPO / "rp/src/include" / name).read_text()
                   for name in ("handover.h", "markpage.h"))
    values = dict(re.findall(r"^\s*#\s*define\s+(\w+)\s+(\w+)", text, re.M))
    return {name[len("MARKPAGE_"):]: int(values.get(value, value).rstrip("Uu"), 0)
            for name, value in values.items() if name.startswith("MARKPAGE_")}


def symbols(text: str) -> dict[str, int]:
    return {n: int(v, 16) for n, v in
            re.findall(r"^(\w+)\s+([0-9a-f]{4})\b", text, re.M)}


def names(page: dict, sym: dict) -> list[str]:
    problems = []
    # The board's marks and the ones Gopher2600's checks look for.
    for mark, known in (("FRAME", emu_check.FRAME_MARK), ("FAIL", emu_check.FAIL_MARK)):
        if tuple(page.get(f"{mark}_{i}") for i in (1, 2, 3)) != known:
            problems.append(f"markpage.h's {mark} mark is not emu_check.py's")
    if len(set(page.values())) != len(page):
        problems.append("two names of markpage.h on one byte")
    problems += [f"MARKPAGE_{n} is not on the mark page"
                 for n, offset in page.items() if offset & ~0xFF != PAGE]
    asm = {"HANDOVER_GO" if n == "GO" else "MARK_" + n: 0xF000 | offset
           for n, offset in page.items()}
    for name, address in asm.items():
        if name in sym and sym[name] != address:
            problems.append(f"{name}: the ROM's ${sym[name]:04X}, the board's "
                            f"${address:04X}")
        elif name not in sym and (name.startswith("MARK_FRAME_")
                                  or name == "HANDOVER_GO"):
            problems.append(f"the ROM has no {name}")
    problems += [f"{n} at ${at:04X}: not in markpage.h" for n, at in sym.items()
                 if at & ~0xFF == 0xF000 | PAGE and n not in asm]
    return problems


def image(page: dict, rom: bytes) -> list[str]:
    used = [a for a in range(PAGE, PAGE + 0x100)
            if a not in page.values() and rom[a] not in EMPTY]
    return [f"code or data on the page at ${0xF000 | used[0]:04X}"] if used else []


def reads(page: dict, rom: str, tv: str, frames: int) -> list[str]:
    out = emu_check.run(rom, [f"TRACE ${page_hi:X}E{lo:02X}"
                              for page_hi in range(1, 16, 2) for lo in range(256)]
                        + [f"BREAK FRAME {frames}", "RUN", "TV SPEC"])
    problems = []
    spec = re.search(r"current=(\w+)", out)
    if not spec or spec.group(1) != tv:
        problems.append(f"TV standard: {spec.group(1) if spec else '?'}")
    # The trace also matches the RIOT's and the TIA's addresses with the same
    # low bits: only A12 high is the cartridge.
    found = [(kind, int(addr, 16) & 0xFFF) for kind, addr in re.findall(
        r"^(read|write) 0x[0-9a-f]{2} (?:to|from) 0x([0-9a-f]{4})", out, re.M)
        if int(addr, 16) & 0x1000]
    writes = [a for kind, a in found if kind == "write"]
    if writes:
        problems.append(f"a write to the mark page: ${0xF000 | writes[0]:04X}")
    read = [a for kind, a in found if kind == "read"]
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
    if not problems:
        problems = emu_check.dummy_reads(
            rom, [], [0xF000 | PAGE | lo for lo in range(256)], frames, read)
    return problems


def place(page: dict, rom: str) -> list[str]:
    """Each stop: VSYNC written 2, written 0, the mark read; then where the
    beam is. The first frames are the emulator's own settling."""
    mark = 0xF000 | page["FRAME_1"]
    out = emu_check.run(rom, [f"WATCH READ ${mark:04X}", "WATCH WRITE VSYNC"]
                        + ["RUN", "TV"] * (3 * PLACE_FRAMES))
    stops = re.findall(r"^watch at 0x([0-9a-f]{4}) [^\n]*?value 0x([0-9a-f]{2})"
                       r"[^\n]*\nFR=\d+ SL=(\d+) CL=(-?\d+)", out, re.M)
    marks = []
    for (at, value, line, _), (then, _, there, clock) in zip(stops, stops[1:]):
        if int(then, 16) == mark:
            after_vsync = int(at, 16) != mark and int(value, 16) & 2 == 0
            marks.append((after_vsync and line == there, clock))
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
         lambda run: place(page, run(with_code(b"\x85\x02" + first)))),
        # lda FRAMES / lsr / bcc +0: a cycle more in every other frame.
        ("a mark that wanders", "not at the same cycle every frame",
         lambda run: place(page, run(with_code(b"\xa5\x82\x4a\x90\x00" + first)))),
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
    if args.mode == "selftest":
        problems = selftest(page, rom, sym, args.tv)
    else:
        problems = names(page, symbols(sym)) + image(page, rom)
        problems += reads(page, str(path), args.tv, FRAMES) + place(page, str(path))
        if not problems:
            print(f"markpage: the frame mark once a frame where VSYNC ends, "
                  f"nothing else on the page but its names ({args.tv})")
    for problem in problems:
        print(f"FAIL {problem}")
    return 3 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
