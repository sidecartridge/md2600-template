#!/usr/bin/env python3
"""ledger_check: what docs/rp2350.md says that the image holds is what it holds.

    ledger_check.py [--page PAGE] --elf ELF...

The page has a table with a line for each resource, in these words, which are
looked for in it:

- `pioN`: "I of 32 instructions": the programs that the page names in that
  line, with the lengths that pioasm gave them;
- "The heap": "at least N KB free": every ELF's room between the end of its
  static memory and the heap's limit;
- "The stacks": "N bytes for core 0", and for core 1: the two that the linker
  made.

It runs in `make sram-check`, on both builds. Exit 0 when all of it holds.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def row(page: str, name: str) -> str:
    found = [line for line in page.splitlines() if line.startswith(f"| {name} |")]
    if len(found) != 1:
        raise SystemExit(f"ledger_check: {len(found)} lines for {name} in the page")
    return found[0]


def number(pattern: str, line: str) -> int:
    found = re.search(pattern, line)
    if not found:
        raise SystemExit(f"ledger_check: no '{pattern}' in: {line}")
    return int(found.group(1).replace(",", ""))


def symbols(elf: str) -> dict[str, int]:
    out = subprocess.run(["arm-none-eabi-nm", elf], check=True,
                         stdout=subprocess.PIPE, text=True).stdout
    return {p[2]: int(p[0], 16) for p in map(str.split, out.splitlines()) if len(p) == 3}


def problems(page: str, elf: str) -> list[str]:
    found = []
    header = next(Path(elf).parent.rglob("romemul.pio.h")).read_text()
    lengths = {name: int(size) for name, size in re.findall(
        r"struct pio_program (\w+)_program = \{.*?\.length = (\d+)", header, re.S)}
    for block in ("pio0", "pio1", "pio2"):
        line = row(page, block)
        held = sum(lengths[name] for name in re.findall(r"`(romemul_\w+)`", line))
        if held != number(r"(\d+) of 32 instructions", line):
            found.append(f"{block}: the programs have {held} instructions")
    table = symbols(elf)
    room = table["__HeapLimit"] - table["__end__"]
    if room < 1024 * number(r"at least (\d+) KB free", row(page, "The heap")):
        found.append(f"the heap: {room} bytes free")
    for core, name in ((0, "__Stack"), (1, "__StackOne")):
        size = table[name + "Top"] - table[name + "Bottom"]
        if size != number(rf"([\d,]+) bytes for core {core}", row(page, "The stacks")):
            found.append(f"core {core}'s stack: {size} bytes")
    return found


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--page", default=str(REPO / "docs" / "rp2350.md"))
    ap.add_argument("--elf", nargs="+", required=True)
    args = ap.parse_args()
    page = Path(args.page).read_text()
    # The check is shown to look: each figure, changed, must be refused.
    for was, wrong in ((r"\d+ of 32", "1 of 32"), (r"at least \d+ KB", "at least 9999 KB"),
                       (r"[\d,]+ bytes for core 0", "4 bytes for core 0"),
                       (r"[\d,]+ bytes for core 1", "4 bytes for core 1")):
        if not problems(re.sub(was, wrong, page), args.elf[0]):
            print(f"ledger_check: self-test: '{wrong}' was not refused")
            return 1
    bad = [f"{elf}: {problem}" for elf in args.elf for problem in problems(page, elf)]
    for problem in bad:
        print(f"ledger_check: {problem}, and {Path(args.page).name} says otherwise")
    if not bad:
        print(f"ledger_check: {Path(args.page).name} says what {len(args.elf)} builds hold")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
