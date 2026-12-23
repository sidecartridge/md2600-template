#!/usr/bin/env python3
"""input_check: the input test ROM's reads of the signalling windows, traced
on Stella with known input.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/input_check.py at commit 3ad0d6d, unchanged.

    input_check.py [--tv PAL|NTSC] [--frames N] ROM

For each case the joysticks and the front switches are held from power-on
(a script of emuMD2600's), and every access to the four input window pages
(target/atari2600/src/windows.inc: $F800-$FBFF, A12 high) is traced over N
frames. Each frame must read SWCHA, FIRE, SWCHB and FRAME, once each and in
that order, with the values the case sets (SWCHB's unused bits 2, 4 and 5
ignored), FRAME the frame counter's low byte one on from the last; nothing
else may touch the pages: a write, a fetch of code, or a dummy read, which
the trace marks (emu_check.dummy_reads). Exit status 0 when every case
passes.
"""

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_check  # noqa: E402

FRAME, SWCHB, FIRE, SWCHA = 0x8, 0x9, 0xA, 0xB  # the pages (A8-A11)
ORDER = (SWCHA, FIRE, SWCHB, FRAME)
NAMES = {FRAME: "FRAME", SWCHB: "SWCHB", FIRE: "FIRE", SWCHA: "SWCHA"}
SWCHB_BITS = 0xCB  # RESET, SELECT, colour, both difficulties

# (name, what is held: lines of a script, SWCHA, FIRE, SWCHB & SWCHB_BITS)
CASES = (
    ("nothing pressed", [], 0xFF, 0xC0, 0x0B),
    ("P0 up and fire, P1 down, black-and-white, SELECT held",
     ["p0 up fire", "p1 down", "tv bw", "console select"], 0xED, 0x40, 0x01),
    ("P0 right, P1 up, left and fire, both difficulties A, RESET held",
     ["p0 right", "p1 up left fire", "difficulty0 a", "difficulty1 a",
      "console reset"], 0x7A, 0x80, 0xCA),
)
WINDOWS = (0x1000 | min(ORDER) << 8, 0x1000 | max(ORDER) << 8 | 0xFF)


def traced(rom: str, tv: str, held: list[str], frames: int) -> list:
    """Every access to the window pages, in order (the trace's lines)."""
    return emu_check.run(rom, tv, frames, held=held,
                         trace_at=f"{WINDOWS[0]:04X}-{WINDOWS[1]:04X}").trace


def check(found: list, swcha: int, fire: int, swchb: int) -> list[str]:
    """What is wrong with the case's reads, frame by frame."""
    problems = []
    frames = [found[i:i + len(ORDER)] for i in range(0, len(found), len(ORDER))]
    # The run can end inside a frame's sends: a last frame that is the start
    # of the order is dropped.
    if frames and len(frames[-1]) < len(ORDER):
        cut = frames.pop()
        if [(k, p) for k, p, _ in cut] != \
                [("read", p) for p in ORDER[:len(cut)]]:
            problems.append("the reads after the last whole frame: " + ", ".join(
                f"{k} {NAMES.get(p, hex(p))} ${v:02X}" for k, p, v in cut))
    if not frames:
        problems.append("no whole frame")
        return problems
    last = None
    for n, frame in enumerate(frames):
        kinds = [k for k, _, _ in frame]
        pages = tuple(p for _, p, _ in frame)
        if kinds != ["read"] * len(ORDER) or pages != ORDER:
            problems.append(f"frame {n}: " + ", ".join(
                f"{k} {NAMES.get(p, hex(p))} ${v:02X}" for k, p, v in frame))
            continue
        got = {p: v for _, p, v in frame}
        if got[SWCHA] != swcha or got[FIRE] != fire or \
                got[SWCHB] & SWCHB_BITS != swchb:
            problems.append(f"frame {n}: SWCHA ${got[SWCHA]:02X} FIRE "
                            f"${got[FIRE]:02X} SWCHB ${got[SWCHB]:02X}, "
                            f"expected ${swcha:02X} ${fire:02X} "
                            f"${swchb:02X} (bits ${SWCHB_BITS:02X})")
        if last is not None and got[FRAME] != (last + 1) & 0xFF:
            problems.append(f"frame {n}: FRAME ${got[FRAME]:02X} after "
                            f"${last:02X}")
        last = got[FRAME]
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("rom")
    ap.add_argument("--tv", default="PAL", choices=("PAL", "NTSC"))
    ap.add_argument("--frames", type=int, default=20)
    args = ap.parse_args()
    rom = os.path.abspath(args.rom)
    failed = False
    for name, held, swcha, fire, swchb in CASES:
        try:
            trace = traced(rom, args.tv, held, args.frames)
        except emu_check.EmulatorError as e:
            sys.exit(f"input_check: {e}")
        # (kind, page, xx) of all but the dummy reads, which are a value to
        # the board each and are listed apart.
        found = [(a.kind, a.addr >> 8 & 0xF, a.addr & 0xFF) for a in trace
                 if a.kind != "dummy"]
        problems = check(found, swcha, fire, swchb)
        problems += emu_check.dummy_reads(
            trace, 0xE000 | WINDOWS[0], 0xE000 | WINDOWS[1], args.frames)
        frames = len(found) // len(ORDER)
        if problems:
            failed = True
            print(f"FAIL {name}: {len(found)} reads, {frames} frames")
            for problem in problems[:8]:
                print(f"  {problem}")
        else:
            print(f"ok   {name}: {frames} frames, SWCHA ${swcha:02X} FIRE "
                  f"${fire:02X} SWCHB ${swchb:02X}, each window once a frame")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
