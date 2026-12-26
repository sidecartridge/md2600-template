#!/usr/bin/env python3
"""banks_check: an F4 program switches its banks as the board expects.

    banks_check.py [--tv PAL|NTSC] [--quiet CYCLES] [--sends] check ROM.bin
    banks_check.py [--tv PAL|NTSC] selftest ROM.bin   faults it must catch

check looks first at the image. In every bank:

- some byte below the hotspots differs from every other bank's: the board's
  bench tells the banks apart by one;
- the reset vector, and the code from there to the bank's end, are bank 0's: a
  reset finds them whichever bank is mapped;
- the mark page, $FE00-$FEFF, is empty but in bank 0, where markpage_check.py
  looks: the board sees a read there whichever bank is mapped.

Then it runs the ROM for FRAMES frames on emuMD2600's Stella and looks at every
access to the hotspots, $FFF4-$FFFB. It needs all of:

- reads only: no write, which would fight the ROM on the bus; no code there;
  and no dummy read, which the 6507 makes by itself and which switches too;
- quiet: from every switch to bank 0 to the next hotspot, at least CYCLES of
  the 6507's (QUIET, 1 ms, by default). The board's page work runs there, and
  nothing switches until it ends. It says how long the shortest one is. With
  --sends, for a ROM served with the capture, what it sends ends it too: a
  read of $F800-$FBFF or $FD00-$FDFF.

selftest puts one fault at a time into a copy of the demo's ROM
(target/atari2600/src/banksrom.asm, its .sym beside it), and needs check to
say that and nothing else.

Exit 0 when all of it holds, 3 when not, 1 when the emulator cannot be run.
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

import emu_check

BANK = 0x1000
BANKS = 8
FIRST, LAST = 0x1FF4, 0x1FFB  # the hotspots, A0-A12
SENDS = "1800-1BFF,1D00-1DFF" # the input windows and the command page
FRAMES = 60
QUIET = 1193                  # 1 ms on NTSC, the faster 6507
FREE = 0x700                  # selftest's code goes here in every bank
MARK_PAGE = slice(0xE00, 0xF00)
HOTSPOTS = 0xFF4
RESET = 0xFFC


def image(rom: bytes) -> list[str]:
    problems = []
    banks = [rom[at:at + BANK] for at in range(0, BANKS * BANK, BANK)]
    start = int.from_bytes(banks[0][RESET:RESET + 2], "little") & (BANK - 1)
    for n, bank in enumerate(banks):
        problems += [f"banks {m} and {n} do not differ below the hotspots"
                     for m in range(n) if banks[m][:HOTSPOTS] == bank[:HOTSPOTS]]
        if bank[start:] != banks[0][start:]:
            problems.append(f"bank {n}'s reset is not bank 0's, from "
                            f"${0xF000 | start:04X} on")
        if n and any(byte not in (0x00, 0xFF) for byte in bank[MARK_PAGE]):
            problems.append(f"bank {n} has code or data on the mark page")
    return problems


def check(rom: str, tv: str, quiet: int, frames: int = FRAMES,
          say: bool = True, sends: bool = False) -> list[str]:
    problems = image(Path(rom).read_bytes())
    if problems:
        return problems
    seen = emu_check.run(rom, tv, frames, cart="F4",
                         trace_at=f"{FIRST:X}-{LAST:X}"
                         + ("," + SENDS if sends else "")).trace
    trace = [a for a in seen if a.addr & 0x1FFF >= FIRST]
    if not trace:
        return ["no hotspot is read: the program never switches"]
    for what, kinds in (("a write to", ("write",)),
                        ("code run from", ("op", "arg")),
                        ("a dummy read of", ("dummy",))):
        found = [a for a in trace if a.kind in kinds]
        if found:
            problems.append(f"{what} a hotspot: ${found[0].addr | 0xE000:04X}, "
                            f"by the instruction at ${found[0].pc:04X}")
    if problems:
        return problems
    spans = [after.cycle - a.cycle for a, after in zip(seen, seen[1:])
             if a.addr & 0x1FFF == FIRST]
    if not spans:
        return ["the program never comes back to bank 0"]
    if min(spans) < quiet:
        problems.append(f"quiet for {min(spans)} cycles after a switch to "
                        f"bank 0, not {quiet}")
    elif say:
        print(f"banks: {len(trace)} switches in {frames} frames, {len(spans)} "
              f"of them to bank 0; then quiet for {min(spans)} cycles at least "
              f"({tv})")
    return problems


def selftest(rom: Path, tv: str) -> list[str]:
    data = rom.read_bytes()
    found = re.search(r"^Overscan\s+([0-9a-f]{4})", rom.with_suffix(".sym")
                      .read_text(), re.M)
    # The first `sta TIM64T` from Overscan on becomes a call.
    timer = bytes((0x8D, 0x96, 0x02))
    at = data.find(timer, int(found.group(1), 16) & (BANK - 1), BANK)
    if at < 0:
        return ["selftest: no `sta TIM64T` after Overscan"]
    # (fault, code after the store, the byte at $FFFB in every bank, what check
    # must say)
    faults = (
        ("a hotspot written", "8D F4 FF", None, "a write to a hotspot: $FFF4"),
        ("an index that reaches one", "A2 FF BD F5 FF 2C F4 FF", None,
         "a dummy read of a hotspot: $FFF4"),  # lda $FFF5,x with X $FF
        ("code on one", "20 FB FF 2C F4 FF", 0x60,
         "code run from a hotspot: $FFFB"),
        ("a switch in the page work's time", "2C F5 FF 2C F4 FF", None,
         "quiet for "),
    )
    # (fault, where a byte changes in bank 3, what check must say)
    bytes_changed = (
        ("a bank with another reset", RESET + 1, "bank 3's reset is not"),
        ("data on a bank's mark page", 0xE10, "bank 3 has code or data"),
    )
    problems = []
    copied = bytearray(data)
    copied[3 * BANK:4 * BANK] = data[2 * BANK:3 * BANK]
    images = [("a bank like another", copied, "banks 2 and 3 do not differ")]
    for name, where, said in bytes_changed:
        broken = bytearray(data)
        broken[3 * BANK + where] ^= 0x5A
        images.append((name, broken, said))
    for name, broken, said in images:
        got = image(bytes(broken))
        if len(got) != 1 or not got[0].startswith(said):
            problems.append(f"selftest, {name}: {got or 'passed'}")
    with tempfile.TemporaryDirectory() as tmp:
        for name, code, last, said in faults:
            broken = bytearray(data)
            broken[at:at + 3] = bytes((0x20, FREE & 0xFF, 0xF0 | FREE >> 8))
            body = timer + bytes.fromhex(code) + b"\x60"
            for bank in range(0, BANKS * BANK, BANK):
                broken[bank + FREE:bank + FREE + len(body)] = body
                if last is not None:
                    broken[bank + (LAST & (BANK - 1))] = last
            path = Path(tmp) / "fault.bin"
            path.write_bytes(broken)
            got = check(str(path), tv, QUIET, frames=10, say=False)
            if len(got) != 1 or not got[0].startswith(said):
                problems.append(f"selftest, {name}: {got or 'passed'}")
    if not problems:
        print(f"selftest: {len(faults) + len(images)} faults, each caught for its "
              f"own reason ({tv})")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("mode", choices=("check", "selftest"))
    ap.add_argument("rom", type=Path)
    ap.add_argument("--tv", choices=("PAL", "NTSC"), default="PAL")
    ap.add_argument("--quiet", type=int, default=QUIET)
    ap.add_argument("--sends", action="store_true")
    args = ap.parse_args()
    size = args.rom.stat().st_size
    if size != BANKS * BANK:
        print(f"FAIL: {size} bytes, not F4's 8 banks of 4 KB")
        return 3
    try:
        problems = (check(str(args.rom), args.tv, args.quiet, sends=args.sends)
                    if args.mode == "check" else selftest(args.rom, args.tv))
    except emu_check.EmulatorError as e:
        print(f"banks_check: {e}")
        return 1
    for problem in problems:
        print(f"FAIL: {problem}")
    return 3 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
