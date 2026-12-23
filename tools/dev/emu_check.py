#!/usr/bin/env python3
"""emu_check — run the test ROM on Gopher2600, unattended, and say PASS or
FAIL with the reasons.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/emu_check.py at commit b2e657c, unchanged.

    python3 tools/dev/emu_check.py ROM [--tv PAL|NTSC] [--frames N]
                                       [--audit] [--screenshot PNG] [--verbose]

Runs `gopher2600 headless ROM` with debugger commands on stdin: a break at
frame N, and there it reads the test ROM's RAM (STATUS $80, STICKY $81, FRAMES $82-$83, PASSES $84,
FAILBITS $85; see target/atari2600/src/testrom.asm), then the cartridge type
and the last frame's line count, and saves a screenshot for people to look
at. PASS needs all of:

- the cartridge is a plain 4K one (or the type given with --cart);
- the emulator detected the expected TV standard (it detects it from the
  frame: setting it with TV SPEC before RUN stopped the run, in v0.57.2);
- the last frame has the standard's lines (312 PAL, 262 NTSC), and no frame
  before it ran longer (a break on that scanline never fires);
- the ROM's frame counter is the emulator's frame number (a hang freezes
  it);
- at least two checksum passes completed (or --passes N; with 0 the pass may
  still be pending), the last one passed ($A5), and no check ever failed
  (STICKY 0).

A bank-switched ROM (--cart other than 4K) runs as a copy in
tools/dev/logs/carts/ named with the type as its extension, which Gopher2600
takes as the mapper.

With --audit, a second run traces every access to the mark page
($FE00-$FEFF and its mirrors) for AUDIT_FRAMES frames, and PASS also needs
what the board's capture will rely on: the frame mark ($FE10, $FE20, $FE30)
in that order once a frame; the fail mark ($FE40, $FE50, $FE60) only on a
ROM that failed; the stored checksum ($FEF0-$FEF3) read once a pass; and no
other access to the page, read or write. TRACE does not list the 6507's dummy
reads, so a third run counts every read of the page with watches
(dummy_reads below): no dummy read lands there.

Gopher2600 is $GOPHER2600, `gopher2600` on PATH, or ~/go/bin/gopher2600. It
keeps its preferences in the folder it runs from: tools/dev/logs/ here.
Exits 0 on PASS, 3 on FAIL, 1 when the emulator cannot be run. Standard
library only.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LOGS = os.path.join(HERE, "logs")
LINES = {"PAL": 312, "NTSC": 262}
STATUS_PASS = 0xA5
STATUS_FAIL = 0x5A
FAIL_BITS = ((0x01, "checksum"), (0x02, "address pairs"), (0x04, "page cross"),
             (0x08, "vectors"), (0x10, "RIOT RAM read-back"),
             (0x20, "VBLANK overran its timer"),
             (0x40, "overscan overran its timer"))
# The bank-switching test ROM's (src/bankrom.asm), used with --cart F4 (or F6,
# F8: the same program with fewer banks; EF, DF, BF: with more; JANE: four
# banks, the hotspots in two groups apart).
BANKROM_CARTS = ("F4", "F6", "F8", "EF", "DF", "BF", "JANE", "UA", "F8SC",
                 "F6SC", "F4SC", "EFSC", "FA", "CV")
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


def gopher() -> str:
    for c in (os.environ.get("GOPHER2600"), shutil.which("gopher2600"),
              os.path.expanduser("~/go/bin/gopher2600")):
        if c and os.access(c, os.X_OK):
            return c
    sys.exit("emu_check: no gopher2600: set GOPHER2600 or put it on PATH")


def hinted(rom: str, cart: str) -> str:
    """The ROM to run: for a bank-switched cartridge, a copy whose extension
    names its type (Gopher2600 takes the extension as the mapper, and detects
    EF and some others by no other means), its .sym file beside it."""
    if cart == "4K":
        return rom
    folder = os.path.join(LOGS, "carts")
    os.makedirs(folder, exist_ok=True)
    stem = os.path.splitext(os.path.basename(rom))[0]
    copy = os.path.join(folder, f"{stem}.{cart}")
    shutil.copyfile(rom, copy)
    sym = os.path.splitext(rom)[0] + ".sym"
    if os.path.exists(sym):
        shutil.copyfile(sym, os.path.join(folder, stem + ".sym"))
    return copy


def fail_names(bits: int, table=FAIL_BITS) -> str:
    return ", ".join(n for b, n in table if bits & b) or "none"


# Gopher2600's headless mode reads stdin 255 bytes at a time and takes each
# read's last, cut-off line as a command of its own: 256 TRACE commands of
# 12 bytes lost four of them. Every line padded to 51 bytes (255 = 5 x 51)
# keeps the lines whole (17, 255 = 15 x 17, until commands such as
# "PANEL HOLD SELECT" and "BREAK PC $F1C6 & FR 3" needed more).
SCRIPT_LINE = 51


def run(rom: str, script: list[str], timeout: int = 300) -> str:
    lines = script + ["QUIT"]
    if any(len(line) >= SCRIPT_LINE for line in lines):
        raise ValueError(f"a command over {SCRIPT_LINE - 1} characters")
    # The emulator runs in LOGS, which git ignores: a fresh clone has none,
    # and a checker that calls this never went through main() below.
    os.makedirs(LOGS, exist_ok=True)
    proc = subprocess.run([gopher(), "headless", rom],
                          input="".join(line.ljust(SCRIPT_LINE - 1) + "\n"
                                        for line in lines),
                          capture_output=True, text=True, cwd=LOGS,
                          timeout=timeout)
    return proc.stdout + proc.stderr


# The 6507's dummy reads (an index that crosses a page reads the uncorrected
# address first) are bus cycles like any other to the board, and TRACE does
# not list them. A WATCH with PHANTOM stops on every read of its address,
# dummy ones included, and each RUN after a stop goes on to the next (unlike a
# second BREAK and RUN pair, which did not wait for its break). So the stops
# that the reads TRACE listed do not account for are the dummy reads. They
# are matched by address, not by order: the instruction named with one is
# the real read's when the two share an address. One RUN for each read
# listed, and these more: a ROM with more dummy reads never reaches the
# frame break, which fails it too.
DUMMY_SPARE_RUNS = 64


def dummy_reads(rom: str, script: list[str], addresses, frames: int,
                listed: list[int], timeout: int = 900) -> list[str]:
    """What is wrong, if anything: the reads of `addresses` (cartridge
    addresses, A12 high) over `frames` frames that are not among `listed`,
    the reads TRACE listed in a run of the same script and frames (A0-A11
    each, one entry a read)."""
    runs = len(listed) + DUMMY_SPARE_RUNS
    out = run(rom, script + [f"WATCH READ PHANTOM ${a:04X}" for a in addresses]
              + [f"BREAK FRAME {frames}"] + ["RUN"] * runs, timeout=timeout)
    left = {}
    for addr in listed:
        left[addr] = left.get(addr, 0) + 1
    dummy = {}
    stops = 0
    reached = False
    for line in out.splitlines():
        if line.startswith("break on Frame"):
            reached = True
            break
        m = re.match(r"watch at 0x([0-9a-f]{4}) .*instruction at "
                     r"\$([0-9a-f]{4})", line)
        if not m or not int(m.group(1), 16) & 0x1000:
            continue
        stops += 1
        addr = int(m.group(1), 16) & 0xFFF
        if left.get(addr, 0):
            left[addr] -= 1
        else:
            key = (addr, int(m.group(2), 16))
            dummy[key] = dummy.get(key, 0) + 1
    problems = [f"{count} dummy reads of ${0xF000 | addr:04X}, by the "
                f"instruction at ${pc:04X}"
                for (addr, pc), count in sorted(dummy.items())]
    if not reached:
        problems.append(f"dummy reads: frame {frames} not reached in {runs} "
                        f"reads, {len(listed)} of them listed by TRACE")
    missed = sum(left.values())
    if reached and missed:
        problems.append(f"dummy reads: the watch did not stop on {missed} of "
                        f"the reads TRACE listed")
    if not problems:
        print(f"dummy reads: none in {stops} reads of "
              f"${min(addresses):04X}-${max(addresses):04X} over {frames} "
              f"frames")
    return problems


def audit(rom: str, failed: bool) -> list[str]:
    """Every access to the mark page over AUDIT_FRAMES frames, checked."""
    peek = "PEEK $84"
    out = run(rom, [f"TRACE $FE{lo:02X}" for lo in range(256)]
              + [f"BREAK FRAME {AUDIT_FRAMES}", "RUN", peek])
    m = re.search(r"0x0084 (?:\(\w+\) )?\(RAM\) = 0x([0-9a-f]{2})", out, re.I)
    if not m:
        return ["audit: could not read the passes"]
    passes = int(m.group(1), 16)
    # TRACE also matches RIOT and TIA addresses with the same low bits (the
    # stack at $01FE, for one); only A12 high is the cartridge.
    accesses = [(kind, int(addr, 16) & 0xFFF) for kind, addr in re.findall(
        r"^(read|write) 0x[0-9a-f]{2} (?:to|from) 0x([0-9a-f]{4})", out, re.M)
        if int(addr, 16) & 0x1000]
    reasons = []
    writes = [a for k, a in accesses if k == "write"]
    if writes:
        reasons.append(f"audit: {len(writes)} writes to the mark page "
                       f"(first ${0xF000 | writes[0]:04X})")
    reads = [a for k, a in accesses if k == "read"]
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
    # TRACE listed no dummy read: a third run counts them.
    reasons += ["audit: " + problem for problem in dummy_reads(
        rom, [], [0xFE00 + lo for lo in range(256)], AUDIT_FRAMES, reads)]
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
                    help="the cartridge type the emulator must report (4K; "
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
    # Gopher2600 runs ~17 frames a second headless.
    timeout = max(120, args.frames // 10)
    rom = os.path.abspath(args.rom)
    os.makedirs(LOGS, exist_ok=True)
    shot = os.path.abspath(args.screenshot or os.path.join(
        LOGS, os.path.splitext(os.path.basename(rom))[0] + ".png"))
    peek = "PEEK " + " ".join(f"${a:02X}" for a in RAM)
    # One break: a second BREAK/RUN pair did not wait for its break. The
    # screenshot's path relative to LOGS, where the emulator runs: an
    # absolute one, in a checkout deep in the file system, took the script
    # past the 255 bytes Gopher2600 reads at a time and cut the command.
    script = "\n".join([
        f"BREAK SL {LINES[args.tv]}", f"BREAK FRAME {args.frames}", "RUN",
        "TV", peek, "CARTRIDGE", "TV SPEC",
        "TV FRAME", f"SCREENSHOT {os.path.relpath(shot, LOGS)}", "QUIT", ""])
    try:
        proc = subprocess.run([gopher(), "headless", hinted(rom, args.cart)],
                              input=script,
                              capture_output=True, text=True, cwd=LOGS,
                              timeout=timeout)
    except subprocess.TimeoutExpired:
        print(f"emu_check: the emulator did not finish in {timeout} s",
              file=sys.stderr)
        return 1
    out = proc.stdout + proc.stderr
    if args.verbose:
        print(out.rstrip())

    # With the ROM's .sym file next to it, PEEK names the address too:
    # "0x0080 (STATUS) (RAM) = 0xa5".
    values = [int(v, 16) for v in re.findall(
        r"0x00[89][0-9a-f] (?:\(\w+\) )?\(RAM\) = 0x([0-9a-f]{2})", out, re.I)]
    if len(values) != len(RAM):
        print(f"emu_check: could not read the ROM's RAM:\n{out.strip()[-600:]}",
              file=sys.stderr)
        return 1
    status, sticky, passes, failbits = values[0], values[1], values[4], values[5]
    frames = values[2] | values[3] << 8
    cart = re.search(r"^.*\((\w+)\)\s*$", out, re.M)
    total = re.search(r"total:\s*(\d+)", out)

    reasons = []
    if not cart or cart.group(1) != args.cart:
        reasons.append("cartridge: " + (cart.group(0).strip() if cart else
                                        "type not reported") +
                       f", not {args.cart}")
    spec = re.search(r"current=(\w+)", out)
    if not spec or spec.group(1) != args.tv:
        reasons.append("TV standard: " + (spec.group(1) if spec else
                                          "not reported") + f", not {args.tv}")
    long_frame = re.search(r"break on Scanline->\d+", out)
    if long_frame:
        at = re.search(r"FR=(\d+)", out)
        reasons.append("frame: one ran past line " + str(LINES[args.tv])
                       + (f" (frame {int(at.group(1))})" if at else ""))
    lines = int(total.group(1)) if total else None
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
        reasons += audit(rom, failed=bool(sticky))
    if reasons:
        print("FAIL: " + "; ".join(reasons))
        return 3
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
