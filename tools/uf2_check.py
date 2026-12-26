#!/usr/bin/env python3
"""uf2_check — whether Booster will install a UF2 in the app slot.

    tools/uf2_check.py APP.uf2

Booster's copy into the slot (rp2350-booster-bootloader's
booster/src/uf2copy.c, as its session described it on 2026-12-20) takes the
blocks with the UF2 magic and a payload of 1 to 476 bytes; it skips those
flagged not-main-flash or with a family other than RP2350 Arm-S (0xE48BFF59),
and takes those with no family flag. Of the blocks it takes, the first must
target 0x10000000 and each next one must start where the previous one ended:
ascending, no gap, no overlap. The payload may be 8 MB at most. This checks
the same, and prints the image's span. Exit status 0 when Booster would take
it, 1 when not, 2 on a usage error. Standard library only.
"""

import struct
import sys

BLOCK = 512
MAGIC_START0 = 0x0A324655
MAGIC_START1 = 0x9E5D5157
MAGIC_END = 0x0AB16F30
FLAG_NOT_MAIN_FLASH = 0x00000001
FLAG_FAMILY_ID = 0x00002000
FAMILY_RP2350_ARM_S = 0xE48BFF59
MAX_PAYLOAD = 476
SLOT_START = 0x10000000
SLOT_BYTES = 8 * 1024 * 1024


def check(data: bytes) -> list[str]:
    """The reasons Booster would refuse the file; empty when it would take
    it. Prints the span taken."""
    if len(data) % BLOCK:
        return [f"{len(data)} bytes: not a whole number of 512-byte blocks"]
    taken = []
    for n in range(len(data) // BLOCK):
        block = data[n * BLOCK:(n + 1) * BLOCK]
        start0, start1, flags, addr, size = struct.unpack_from("<5I", block)
        family = struct.unpack_from("<I", block, 28)[0]
        end = struct.unpack_from("<I", block, BLOCK - 4)[0]
        if (start0, start1, end) != (MAGIC_START0, MAGIC_START1, MAGIC_END):
            return [f"block {n}: no UF2 magic"]
        if not 1 <= size <= MAX_PAYLOAD:
            return [f"block {n}: a payload of {size} bytes"]
        if flags & FLAG_NOT_MAIN_FLASH:
            continue
        if flags & FLAG_FAMILY_ID and family != FAMILY_RP2350_ARM_S:
            continue
        taken.append((n, addr, size))
    if not taken:
        return ["no RP2350 Arm-S block for the main flash"]
    problems = []
    if taken[0][1] != SLOT_START:
        problems.append(f"the first block targets 0x{taken[0][1]:08x}, not "
                        f"0x{SLOT_START:08x}")
    for (n, addr, size), (_, prev, prev_size) in zip(taken[1:], taken):
        if addr != prev + prev_size:
            problems.append(f"block {n} targets 0x{addr:08x}, not "
                            f"0x{prev + prev_size:08x}: a gap or an overlap")
            break
    payload = sum(size for _, _, size in taken)
    if payload > SLOT_BYTES:
        problems.append(f"{payload} bytes: more than the slot's {SLOT_BYTES}")
    last = taken[-1]
    print(f"{len(taken)} blocks, 0x{taken[0][1]:08x}-0x{last[1] + last[2]:08x}, "
          f"{payload} bytes")
    return problems


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.strip().split("\n\n")[1], file=sys.stderr)
        return 2
    with open(sys.argv[1], "rb") as f:
        problems = check(f.read())
    for p in problems:
        print(f"uf2_check: {p}", file=sys.stderr)
    if problems:
        return 1
    print(f"uf2_check: {sys.argv[1]}: Booster takes it into the app slot")
    return 0


if __name__ == "__main__":
    sys.exit(main())
