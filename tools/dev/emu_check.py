#!/usr/bin/env python3
"""emu_check — run the test ROM on Stella, unattended, and say PASS or FAIL
with the reasons.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/emu_check.py at commit 3ad0d6d, unchanged.

    python3 tools/dev/emu_check.py ROM [--tv PAL|NTSC] [--frames N]
                                       [--audit] [--screenshot PNG] [--verbose]

Runs the ROM for N frames in emuMD2600's Stella with no window (`mdfw run
--headless`, see run() below) and reads its report: the test ROM's RAM
(STATUS $80, STICKY $81, FRAMES $82-$83, PASSES $84, FAILBITS $85; see
target/atari2600/src/testrom.asm), the cartridge type and every frame's line
count. It saves a screenshot for people to look at. PASS needs all of:

- the cartridge is a plain 4K one by Stella's own detection, or the type
  given with --cart, which Stella is told and must play;
- the last frame has the standard's lines (312 PAL, 262 NTSC), and no frame
  before it ran longer. Stella is told the standard, it does not detect it:
  a ROM built for the other one fails by its lines;
- the ROM's frame counter is the emulator's frame number (a hang freezes
  it);
- at least two checksum passes completed (or --passes N; with 0 the pass may
  still be pending), the last one passed ($A5), and no check ever failed
  (STICKY 0).

With --audit, a second run traces every access to the mark page
($FE00-$FEFF) for AUDIT_FRAMES frames, and PASS also needs what the board's
capture will rely on: the frame mark ($FE10, $FE20, $FE30) in that order once
a frame; the fail mark ($FE40, $FE50, $FE60) only on a ROM that failed; the
stored checksum ($FEF0-$FEF3) read once a pass; and no other access to the
page: no write, no dummy read (the trace marks the reads the 6507 makes and
does not use) and no fetch of code.

emuMD2600 is the submodule emu/emumd2600, pinned to a release; its Stella is
built once with `make -C emu/emumd2600 stella`. Exits 0 on PASS, 3 on FAIL, 1
when the emulator cannot be run. Standard library only.
"""

from __future__ import annotations

import argparse
import collections
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LOGS = os.path.join(HERE, "logs")
EMUMD2600 = os.path.join(REPO, "emu", "emumd2600")
MDFW = os.path.join(EMUMD2600, "tools", "mdfw")
LINES = {"PAL": 312, "NTSC": 262}
STATUS_PASS = 0xA5
STATUS_FAIL = 0x5A
FAIL_BITS = ((0x01, "checksum"), (0x02, "address pairs"), (0x04, "page cross"),
             (0x08, "vectors"), (0x10, "RIOT RAM read-back"),
             (0x20, "VBLANK overran its timer"),
             (0x40, "overscan overran its timer"))
# The bank-switching test ROM's (src/bankrom.asm), used with --cart F4 (or F6,
# F8: the same program with fewer banks; EF, DF, BF: with more; JANE: four
# banks, the hotspots in two groups apart; and its other schemes).
BANKROM_CARTS = ("F4", "F6", "F8", "EF", "DF", "BF", "JANE", "F0", "UA",
                 "0840", "F8SC", "F6SC", "F4SC", "EFSC", "DFSC", "FA", "CV")
FAIL_BITS_F4 = ((0x01, "a bank's checksum"),
                (0x02, "a bank's ID after a switch"),
                (0x04, "the back-to-back switch chain"),
                (0x08, "the Superchip's RAM read back"),
                (0x20, "VBLANK overran its timer"),
                (0x40, "overscan overran its timer"))
# The E0 test ROM's (src/e0rom.asm), used with --cart E0; the 3F one's
# (src/tigerrom.asm, --cart 3F) the same.
FAIL_BITS_E0 = ((0x01, "a slice's checksum"),
                (0x02, "a slice's ID after a switch"),
                (0x04, "a slice's routine run from its quarter"),
                (0x20, "VBLANK overran its timer"),
                (0x40, "overscan overran its timer"))
# The DPC+ data fetcher test ROM's (src/dpcrom.asm), with --cart DPCP.
FAIL_BITS_DPC = ((0x01, "a data fetcher's byte"),
                 (0x02, "a bank's ID after a switch"),
                 (0x04, "a byte written by DF7WRITE, read back"),
                 (0x20, "VBLANK overran its timer"),
                 (0x40, "overscan overran its timer"))
# The command channel test ROM's (src/chanrom.asm), with --chan.
FAIL_BITS_CHAN = ((0x01, "no answer within VBLANK"),
                  (0x02, "the seed not one on from the token"),
                  (0x04, "the answer's size or a byte of it"),
                  (0x08, "a bank's ID after a switch (the F4 build)"),
                  (0x20, "VBLANK overran its timer"),
                  (0x40, "overscan overran its timer"))
# The sound test ROM's (src/soundrom.asm), with --sound.
FAIL_BITS_SOUND = ((0x01, "a buffer played twice (no RP fills them)"),
                   (0x02, "a frame's samples not its buffer's sum"))
RAM = (0x80, 0x81, 0x82, 0x83, 0x84, 0x85)
FRAME_MARK = (0xE10, 0xE20, 0xE30)  # A0-A11 of $FE10, $FE20, $FE30
FAIL_MARK = (0xE40, 0xE50, 0xE60)
STORED_SUM = (0xEF0, 0xEF1, 0xEF2, 0xEF3)
AUDIT_FRAMES = 130                  # over two checksum passes (60 frames each)
# Stella's name of a cartridge type, where it is not the one used here.
STELLA_TYPES = {"DPCP": "DPC+"}
TIMEOUT = 300                       # seconds a run may take: Stella is stopped

# An access of the 6507 to its bus, a line of the trace (emuMD2600's guide,
# "What the 6507 did"): `kind` is op (an instruction's first byte), arg (its
# other bytes), read, dummy (a read the 6507 makes and does not use) or
# write; `addr` has the program's 16 bits; `value` is None for a read that
# ended the run, `pc` (the instruction's address) for the reset's two reads.
Access = collections.namedtuple(
    "Access", "cycle frame line clock kind addr value pc")
Run = collections.namedtuple("Run", "report trace said")


class EmulatorError(Exception):
    """The emulator could not be run, or did not run every frame."""


def fail_names(bits: int, table=FAIL_BITS) -> str:
    return ", ".join(n for b, n in table if bits & b) or "none"


def read_trace(path: str, keep=None) -> list[Access]:
    accesses = []
    ended = False
    with open(path) as f:
        for line in f:
            if line.startswith("#"):  # `# end N` closes a whole trace
                ended = ended or line.startswith("# end ")
                continue
            cycle, frame, scanline, clock, kind, addr, value, pc, _ = \
                line.split()
            access = Access(
                int(cycle), int(frame), int(scanline), int(clock), kind,
                int(addr, 16), None if value == "--" else int(value, 16),
                None if pc == "-" else int(pc, 16))
            if keep is None or keep(access):
                accesses.append(access)
    if not ended:
        raise EmulatorError("the trace was cut: it has no `# end` line")
    return accesses


def run(rom: str, tv: str, frames: int, cart: str = "4K", held=(),
        trace_at: str | None = None, keep=None,
        screenshot: str | None = None, timeout: int = TIMEOUT) -> Run:
    """ROM run for `frames` whole frames on Stella, with no window: its
    report, and with `trace_at` (addresses and ranges compared on A0-A12, as
    in "1E00-1EFF,19") the accesses to them in order.

    Stella's first frame is the short one that ends with the ROM's first
    VSYNC, so one more of its frames is run: the ROM has then counted
    `frames`, and done that frame's work. `cart` other than 4K is given to
    Stella as the type (a 4K ROM is left for it to detect); `held` is what is
    held from power-on, each a line of a script without its frame ("p0 up
    fire", "console select", "tv bw", "difficulty0 a"); `keep`, called with
    each access in order, says which the result holds (a trace of every
    cartridge address is some 15,000 lines a frame). Raises EmulatorError
    when Stella cannot be run or does not run every frame."""
    if not os.path.exists(MDFW):
        raise EmulatorError(
            "no emu/emumd2600: git submodule update --init emu/emumd2600, "
            "then make -C emu/emumd2600 stella")
    with tempfile.TemporaryDirectory() as tmp:
        report = os.path.join(tmp, "report.json")
        trace = os.path.join(tmp, "trace")
        command = [sys.executable, MDFW, "run", "--headless", "--tv",
                   tv.lower(), "--frames", str(frames + 1), "--report",
                   report, "--timeout", str(timeout)]
        if held:
            script = os.path.join(tmp, "script")
            with open(script, "w") as f:
                f.writelines(f"0 {line}\n" for line in held)
            command += ["--script", script]
        if trace_at:
            command += ["--trace", trace, "--trace-at", trace_at]
        if screenshot:
            command += ["--screenshot", os.path.abspath(screenshot)]
        command.append(os.path.abspath(rom))
        if cart != "4K":
            command += ["--", "-bs", STELLA_TYPES.get(cart, cart)]
        # In a folder of its own: mdfw reads an mdfw.ini where it runs.
        proc = subprocess.run(command, capture_output=True, text=True, cwd=tmp)
        said = proc.stdout + proc.stderr
        if proc.returncode:
            raise EmulatorError(f"mdfw run ended with {proc.returncode}:\n"
                                + said.strip()[-600:])
        with open(report) as f:
            result = json.load(f)
        return Run(result, read_trace(trace, keep) if trace_at else [], said)


def picture(rom: str, tv: str, frames: int, shot: str,
            cart: str = "4K") -> tuple[list[str], int, int | None]:
    """The run every picture checker starts with, its last frame saved as
    `shot`: 320 pixels a line, two for each of the TIA's 160, and one row a
    scanline (274 on PAL, 228 on NTSC; emuMD2600's guide says which). Returns
    what is wrong, as main() below checks it (the cartridge's type, no frame
    past the standard's lines and the last one right, the ROM's frame counter
    at $82-$83), the frame counter and the last frame's lines."""
    result = run(rom, tv, frames, cart=cart, screenshot=shot)
    reasons = []
    counts = result.report["lines"][1:]  # the first frame is the short one
    if any(count > LINES[tv] for count in counts):
        reasons.append(f"frame: one ran past line {LINES[tv]}")
    if result.report["cartridge"]["type"] != STELLA_TYPES.get(cart, cart):
        reasons.append(f"cartridge: not {cart}")
    lines = counts[-1] if counts else None
    if lines != LINES[tv]:
        reasons.append(f"frame: {lines} lines, not {LINES[tv]}")
    ram = result.report["ram"]
    counter = ram[RAM[2] - 0x80] | ram[RAM[3] - 0x80] << 8
    if abs(counter - frames) > 2:
        reasons.append(f"frame counter: {counter} at frame {frames}")
    if not os.path.exists(shot):
        reasons.append("no screenshot")
    return reasons, counter, lines


def dummy_reads(trace: list[Access], first: int, last: int,
                frames: int) -> list[str]:
    """What is wrong, if anything: the 6507's dummy reads among `trace`, the
    accesses to the cartridge addresses `first` to `last` over `frames`
    frames. An index that crosses a page reads the uncorrected address first,
    and a store through an index reads before it writes: bus cycles like any
    other to the board."""
    dummy = collections.Counter((a.addr & 0xFFF, a.pc) for a in trace
                                if a.kind == "dummy" and a.addr & 0x1000)
    problems = [f"{count} dummy reads of ${0xF000 | addr:04X}, by the "
                f"instruction at ${pc:04X}"
                for (addr, pc), count in sorted(dummy.items())]
    if not problems:
        reads = sum(1 for a in trace if a.kind == "read" and a.addr & 0x1000)
        print(f"dummy reads: none in {reads} reads of ${first:04X}-"
              f"${last:04X} over {frames} frames")
    return problems


def audit(rom: str, tv: str, failed: bool) -> list[str]:
    """Every access to the mark page over AUDIT_FRAMES frames, checked."""
    result = run(rom, tv, AUDIT_FRAMES, trace_at="1E00-1EFF")
    passes = result.report["ram"][RAM[4] - 0x80]
    reasons = []
    writes = [a.addr & 0xFFF for a in result.trace if a.kind == "write"]
    if writes:
        reasons.append(f"audit: {len(writes)} writes to the mark page "
                       f"(first ${0xF000 | writes[0]:04X})")
    fetched = [a.addr & 0xFFF for a in result.trace if a.kind in ("op", "arg")]
    if fetched:
        reasons.append(f"audit: {len(fetched)} bytes of code fetched from the "
                       f"mark page (first ${0xF000 | fetched[0]:04X})")
    reads = [a.addr & 0xFFF for a in result.trace if a.kind == "read"]
    known = set(FRAME_MARK) | set(FAIL_MARK) | set(STORED_SUM)
    stray = sorted({a for a in reads if a not in known})
    if stray:
        reasons.append("audit: stray reads of " +
                       ", ".join(f"${0xF000 | a:04X}" for a in stray[:8]))
    marks = [a for a in reads if a in FRAME_MARK or a in FAIL_MARK]
    frames = fails = 0
    i = 0
    while i < len(marks):
        seq = tuple(marks[i:i + 3])
        if seq == FRAME_MARK:
            frames += 1
        elif seq == FAIL_MARK:
            fails += 1
        else:
            reasons.append(f"audit: a mark out of order at read {i} "
                           f"({', '.join(f'${0xF000 | a:04X}' for a in seq)})")
            break
        i += 3
    if abs(frames - AUDIT_FRAMES) > 1:
        reasons.append(f"audit: {frames} frame marks in {AUDIT_FRAMES} frames")
    if not failed and fails:
        reasons.append(f"audit: {fails} fail marks from a ROM that passed")
    if failed and not fails:
        reasons.append("audit: no fail mark from a ROM that failed")
    sums = [reads.count(a) for a in STORED_SUM]
    if not failed and sums != [passes] * 4:
        reasons.append(f"audit: the stored checksum read {sums} times in "
                       f"{passes} passes")
    print(f"audit: {len(reads)} reads, {len(writes)} writes of the mark page in "
          f"{AUDIT_FRAMES} frames: {frames} frame marks, {fails} fail marks, "
          f"stored checksum read {sums} in {passes} passes")
    reasons += ["audit: " + problem for problem in dummy_reads(
        result.trace, 0xFE00, 0xFEFF, AUDIT_FRAMES)]
    return reasons


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("rom")
    ap.add_argument("--tv", choices=sorted(LINES), default="PAL")
    ap.add_argument("--frames", type=int, default=300)
    ap.add_argument("--screenshot", help="PNG to save (default: next to the "
                    "logs, named after the ROM)")
    ap.add_argument("--audit", action="store_true",
                    help="also trace every access to the mark page")
    ap.add_argument("--verbose", action="store_true",
                    help="print the emulator's output")
    ap.add_argument("--cart", default="4K",
                    help="the cartridge type the emulator must play (4K; "
                    "F4 for the bank-switching test ROM)")
    ap.add_argument("--chan", action="store_true",
                    help="the command channel test ROM (its fail bits)")
    ap.add_argument("--sound", action="store_true",
                    help="the sound test ROM (its fail bits)")
    ap.add_argument("--passes", type=int, default=2,
                    help="checksum passes needed (0: none, the pass in "
                    "progress may be pending, never failed; for ROMs whose "
                    "pass takes thousands of frames)")
    args = ap.parse_args()
    rom = os.path.abspath(args.rom)
    os.makedirs(LOGS, exist_ok=True)
    shot = os.path.abspath(args.screenshot or os.path.join(
        LOGS, os.path.splitext(os.path.basename(rom))[0] + ".png"))
    try:
        result = run(rom, args.tv, args.frames, cart=args.cart,
                     screenshot=shot)
    except EmulatorError as e:
        print(f"emu_check: {e}", file=sys.stderr)
        return 1
    if args.verbose:
        print(result.said.rstrip())

    ram = result.report["ram"]
    status, sticky, passes, failbits = (ram[a - 0x80] for a in (
        RAM[0], RAM[1], RAM[4], RAM[5]))
    frames = ram[RAM[2] - 0x80] | ram[RAM[3] - 0x80] << 8
    played = result.report["cartridge"]["type"]
    counts = result.report["lines"][1:]  # the first frame is the short one

    reasons = []
    if played != STELLA_TYPES.get(args.cart, args.cart):
        reasons.append(f"cartridge: {played}, not {args.cart}")
    over = [n for n, count in enumerate(counts, 1) if count > LINES[args.tv]]
    if over:
        reasons.append("frame: one ran past line " + str(LINES[args.tv])
                       + f" (frame {over[0]})")
    lines = counts[-1] if counts else None
    if lines != LINES[args.tv]:
        reasons.append(f"frame: {lines} lines, not {LINES[args.tv]} ({args.tv})")
    if abs(frames - args.frames) > 2:
        reasons.append(f"frame counter: {frames} at frame {args.frames} "
                       "(hung?)")
    if passes < args.passes:
        reasons.append(f"checksum passes: {passes}, fewer than {args.passes}")
    if args.passes == 0 and status == 0:
        pass  # pending: no pass expected yet
    elif status != STATUS_PASS:
        what = {STATUS_FAIL: "failed", 0: "pending"}.get(status, "unknown")
        reasons.append(f"status: ${status:02X} ({what})")
    if sticky:
        table = (FAIL_BITS_CHAN if args.chan
                 else FAIL_BITS_SOUND if args.sound
                 else FAIL_BITS_DPC if args.cart == "DPCP"
                 else FAIL_BITS_E0 if args.cart in ("E0", "3F", "FE")
                 else FAIL_BITS_F4
                 if args.cart in BANKROM_CARTS else FAIL_BITS)
        reasons.append("failed checks since power-on: "
                       f"{fail_names(sticky, table)}")

    print(f"{os.path.basename(rom)}: frame {args.frames}, counter {frames}, "
          f"passes {passes}, status ${status:02X}, sticky ${sticky:02X}, "
          f"pass in progress ${failbits:02X}, {lines} lines; screenshot "
          f"{os.path.relpath(shot)}")
    if args.audit:
        try:
            reasons += audit(rom, args.tv, failed=bool(sticky))
        except EmulatorError as e:
            print(f"emu_check: {e}", file=sys.stderr)
            return 1
    if reasons:
        print("FAIL: " + "; ".join(reasons))
        return 3
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
