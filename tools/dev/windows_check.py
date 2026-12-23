#!/usr/bin/env python3
"""windows_check: the RP's and the 6507's definitions of the cartridge
window's signalling pages agree.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/windows_check.py at commit 3ad0d6d. Changed: the program whose
channel pages are compared is this repository's, capturerom.asm.

    windows_check.py

The input windows (rp/src/include/windows.h against
target/atari2600/src/windows.inc) and the command channel's pages
(rp/src/include/channel.h against target/atari2600/src/capturerom.asm): the
same page for every name, no two names on one page, none on the mark page
($FE00). Exit status 0 when they agree.
"""

import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
MARK_PAGE = 0xE


def c_defines(path: Path, pattern: str) -> dict[str, int]:
    text = path.read_text()
    return {m.group(1): int(m.group(2), 16)
            for m in re.finditer(pattern, text, re.M)}


def asm_equates(path: Path, pattern: str) -> dict[str, int]:
    text = path.read_text()
    return {m.group(1): int(m.group(2), 16)
            for m in re.finditer(pattern, text, re.M)}


def main() -> int:
    problems = []
    # Input windows: WINDOW_X_PAGE 0xpU against WINDOW_X = $Fp00.
    rp = c_defines(REPO / "rp/src/include/windows.h",
                   r"^#define WINDOW_(\w+)_PAGE 0x([0-9A-Fa-f]+)U")
    asm = {name: (value >> 8) & 0xF for name, value in asm_equates(
        REPO / "target/atari2600/src/windows.inc",
        r"^WINDOW_(\w+)\s*=\s*\$([0-9A-Fa-f]{4})").items()}
    if not rp or set(rp) != set(asm):
        problems.append(f"input windows: the RP's {sorted(rp)}, the 6507's "
                        f"{sorted(asm)}")
    for name in sorted(set(rp) & set(asm)):
        if rp[name] != asm[name]:
            problems.append(f"WINDOW_{name}: the RP's page ${rp[name]:X}, "
                            f"the 6507's ${asm[name]:X}")
    # The channel: VCSROM_CHANNEL_X_PAGE 0xp00U against capturerom.asm's.
    ch = c_defines(REPO / "rp/src/include/channel.h",
                   r"^#define VCSROM_CHANNEL_(COMMAND|REPLY)_PAGE "
                   r"0x([0-9A-Fa-f]+)U")
    chan_asm = asm_equates(REPO / "target/atari2600/src/capturerom.asm",
                           r"^(COMMAND_PAGE|REPLY_SEED)\s*=\s*\$([0-9A-Fa-f]{4})")
    pairs = (("COMMAND", "COMMAND_PAGE"), ("REPLY", "REPLY_SEED"))
    for c_name, asm_name in pairs:
        if c_name not in ch or asm_name not in chan_asm:
            problems.append(f"the channel's {c_name} page not found")
            continue
        if ch[c_name] >> 8 != (chan_asm[asm_name] >> 8) & 0xF:
            problems.append(f"the channel's {c_name} page: the RP's "
                            f"${ch[c_name]:03X}, the 6507's "
                            f"${chan_asm[asm_name]:04X}")
    pages = {f"WINDOW_{n}": p for n, p in rp.items()}
    pages.update({f"channel {n}": v >> 8 for n, v in ch.items()})
    seen = {}
    for name, page in pages.items():
        if page == MARK_PAGE:
            problems.append(f"{name} on the mark page")
        if page in seen:
            problems.append(f"{name} and {seen[page]} on page ${page:X}")
        seen[page] = name
    if problems:
        for problem in problems:
            print(f"FAIL {problem}")
        return 1
    print("windows: " + ", ".join(f"{n} $F{p:X}00" for n, p in
                                  sorted(pages.items(), key=lambda i: i[1])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
