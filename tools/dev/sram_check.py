#!/usr/bin/env python3
"""sram_check: the code timed against the bus runs from SRAM, in every ELF.

    sram_check.py --in-sram NAMES --no-flash NAMES --data NAMES
                  --not-cleared NAMES --elf ELF...

- --in-sram: functions that must be in SRAM: a flash fetch can stall them for
  microseconds;
- --no-flash: functions that must be in SRAM and also call and read nothing in
  flash. Core 1's go on while a factory reset erases it;
- --data: the tables those read, which must be in SRAM. A table reached through
  a pointer does not show in the code that reads it, so it is named here;
- --not-cleared: large RAM that must not be in .bss, which is cleared before the
  app serves.

A name that was compiled and is not in the ELF is code this app does not use,
which the linker left out: it is said, and is no problem. One that was not
compiled at all is: renamed, or the compiler put it inside its caller.

Before that it asks itself about names known to be in flash, or to use it, and
must refuse each. `make sram-check` runs it on both builds; the names are the
Makefile's. Exit 0 when all of it holds, 1 when not.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

SRAM = 0x2  # an address's top digit
USES_FLASH = re.compile(r"\.word\s+0x1[0-9a-f]{7}\b|_veneer>")
# In flash or using it, whatever the build: main(), the table of demos, and
# the bench's run(), which is in SRAM and calls into flash. In .bss: a counter.
KNOWN = (("in_sram", "main"), ("no_flash", "run"), ("data", "demos"),
         ("not_cleared", "vcsromFrameMarks"))


def symbols(*files: str) -> dict[str, int]:
    out = subprocess.run(["arm-none-eabi-nm", *files], check=True,
                         stdout=subprocess.PIPE, text=True).stdout
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:  # the compiler may add a suffix: run.isra.0
            found.setdefault(parts[2].split(".")[0], int(parts[0], 16))
    return found


def unused(elf: str, table: dict[str, int], names: list[str]) -> list[str]:
    """Those of `names` in the build's objects and not in its ELF."""
    objects = map(str, (Path(elf).parent / "CMakeFiles/rp.dir").rglob("*.o"))
    compiled = symbols(*objects)
    return [name for name in names if name not in table and name in compiled]


def problems(elf: str, table: dict[str, int], kind: str, name: str) -> list[str]:
    if name not in table:
        return [f"{name} is not in {elf}"]
    if table[name] >> 28 != SRAM:
        return [f"{name} is not in SRAM in {elf} ({table[name]:08x})"]
    if kind == "not_cleared":
        cleared = table["__bss_start__"] <= table[name] < table["__bss_end__"]
        return [f"{name} is in .bss in {elf}"] if cleared else []
    if kind != "no_flash":
        return []
    code = subprocess.run(["arm-none-eabi-objdump", "-d", f"--disassemble={name}",
                           elf], check=True, stdout=subprocess.PIPE, text=True).stdout
    if f"<{name}" not in code:
        return [f"{name}: no code to look at in {elf}"]
    return [f"{name} uses the flash in {elf}: {line.strip()}"
            for line in code.splitlines() if USES_FLASH.search(line)]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    for option in ("--in-sram", "--no-flash", "--data", "--not-cleared"):
        ap.add_argument(option, nargs="+", default=[])
    ap.add_argument("--elf", nargs="+", required=True)
    args = ap.parse_args()
    found = []
    names = args.in_sram + args.no_flash + args.data + args.not_cleared
    left_out = set()
    for elf in args.elf:
        table = symbols(elf)
        dropped = unused(elf, table, names)
        left_out.update(dropped)
        # A name that is not there would be refused for that alone.
        found += [f"self-test: {name} is not in {elf}"
                  for _, name in KNOWN if name not in table]
        found += [f"self-test: {name} was not refused in {elf}"
                  for kind, name in KNOWN if not problems(elf, table, kind, name)]
        for kind in ("in_sram", "no_flash", "data", "not_cleared"):
            for name in getattr(args, kind):
                if name not in dropped:
                    found += problems(elf, table, kind, name)
    for problem in found:
        print(f"sram-check: {problem}")
    if not found:
        print(f"sram-check: in SRAM in {len(args.elf)} builds: "
              f"{' '.join(name for name in names if name not in left_out)}")
        print("sram-check: nothing in flash used by: "
              f"{' '.join(name for name in args.no_flash if name not in left_out)}")
        if left_out:
            print("sram-check: not used by this app, and not in it: "
                  f"{' '.join(sorted(left_out))}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
