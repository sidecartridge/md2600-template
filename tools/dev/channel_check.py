#!/usr/bin/env python3
"""channel_check: a 2600 program sends the board its commands and nothing else.

    channel_check.py [--tv PAL|NTSC] check ROM.bin      ROM.sym beside it
    channel_check.py [--tv PAL|NTSC] selftest ROM.bin   faults it must catch

A read of the command page ($FD00-$FDFF) is a byte sent. check runs the ROM on
emuMD2600's Stella for FRAMES frames, with no board: no command is answered,
so the code that runs only after an answer is not seen here.
tests/emu/app_test.py counts the bytes of a run with the board's side. It needs
all of:

- the image, a 4 KB ROM or an F4 one of 32 KB: no code and no data on the
  command page, the reply page and the input windows, which the board captures
  with them, in any bank;
- no write to either and no fetch of code, and no dummy read of the command
  page, which an index that crosses a page makes: the board would take it as a
  byte;
- the standard's lines in the last frame;
- the bytes sent, in order: whole commands ($AB $CD, token, command, size,
  payload, checksum) with nothing between them, each checksum right, each
  token the seed the reply page holds;
- the silence after a command that wants an answer and gets none: over 50 ms
  before the next one. It is counted in frame marks, less one, as neither end
  is on a mark: 4 frames from one to the next do, for both standards.

selftest puts one fault at a time into a copy of the ROM and needs check to
say it. The faults are for a ROM written as capturerom.asm: it sends with
`cmp $FD00,x` and waits HOLD_FRAMES frames in HOLD.

Exit 0 when all of it holds, 3 when not, 1 when the emulator cannot be run.
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

import emu_check

INCLUDE = Path(__file__).resolve().parents[2] / "rp/src/include"
FRAMES = 40
FRAME_MS = {"PAL": 312 * 76 / 1182.298, "NTSC": 262 * 76 / 1193.182}
SILENCE_MS = 50          # chancore.h's CHANCORE_GAP_US
ONE_WAY = 0x80           # chancore.h's: commands from here on get no answer
MARK = emu_check.FRAME_MARK[0]  # A0-A11
CARTRIDGE = 0x1000       # A12
BANK = 0x1000
EMPTY = (0x00, 0xFF)
SEND = b"\xdd\x00\xfd"   # cmp $FD00,x
FREE = 0x700             # selftest's code goes here: $F700, free in the ROM


def pages() -> tuple[int, int]:
    """The command page and the reply page, A0-A11 of their first byte."""
    text = (INCLUDE / "channel.h").read_text()
    return tuple(int(re.search(rf"define VCSROM_CHANNEL_{name}_PAGE 0x(\w+)U",
                               text).group(1), 16) for name in ("COMMAND", "REPLY"))


def windows() -> list[int]:
    """The input windows, A0-A11 of their first byte."""
    return [int(page, 16) << 8 for page in re.findall(
        r"define WINDOW_\w+_PAGE 0x(\w)U", (INCLUDE / "windows.h").read_text())]


def commands(sent: list[int], when: list[int], seed: int, tv: str) -> list[str]:
    """What is wrong with the bytes sent, each in the frame `when` says, if
    anything: the first fault."""
    at = count = 0
    asked = False  # the last command wanted an answer
    while at < len(sent):
        rest = sent[at:]
        # The run may stop inside a command.
        if rest[:2] != [0xAB, 0xCD][:len(rest)]:
            return [f"after {count} commands, ${rest[0]:02X} in place of a header"]
        if len(rest) < 5 or len(rest) < 6 + rest[4]:
            break
        size = rest[4]
        if rest[2] != seed:
            return [f"command {count}: token ${rest[2]:02X}, the seed is ${seed:02X}"]
        if sum(rest[2:5 + size]) & 0xFF != rest[5 + size]:
            return [f"command {count}: a wrong checksum"]
        if asked and (when[at] - when[at - 1] - 1) * FRAME_MS[tv] <= SILENCE_MS:
            return [f"command {count}: {when[at] - when[at - 1]} frames after one "
                    f"with no answer: it may be {SILENCE_MS} ms or less"]
        asked = rest[3] < ONE_WAY
        at += 6 + size
        count += 1
    return [] if count else ["no command sent"]


def check(rom: bytes, tv: str) -> list[str]:
    command, reply = pages()
    problems = [f"code or data at ${0xF000 | a % BANK:04X}, on the pages the board captures"
                for bank in range(0, len(rom), BANK)
                for page in (command, reply, *windows())
                for a in range(bank + page, bank + page + 0x100)
                if rom[a] not in EMPTY][:1]
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "rom.bin"
        path.write_bytes(rom)
        result = emu_check.run(str(path), tv, FRAMES,
                               cart="F4" if len(rom) > BANK else "4K", trace_at=",".join(
            [f"{CARTRIDGE | page:X}-{CARTRIDGE | page | 0xFF:X}"
             for page in (command, reply)] + [f"{CARTRIDGE | MARK:X}"]))
    lines = result.report["lines"][-1]
    if lines != emu_check.LINES[tv]:
        problems.append(f"frame: {lines} lines, not {emu_check.LINES[tv]} ({tv})")
    for what, kinds in (("a store to", ("write",)), ("code run from", ("op", "arg"))):
        found = [a.addr & 0xFFF for a in result.trace if a.kind in kinds]
        if found:
            problems.append(f"{what} ${0xF000 | found[0]:04X}")
    sent, when, frame = [], [], 0
    for a in result.trace:
        if a.kind == "read" and a.addr & 0xFFF == MARK:
            frame += 1
        elif a.kind == "read" and a.addr & 0xF00 == command:
            sent.append(a.addr & 0xFF)
            when.append(frame)
    if not problems:
        problems = emu_check.dummy_reads(
            [a for a in result.trace if a.addr & 0xF00 == command],
            0xF000 | command, 0xF000 | command | 0xFF, FRAMES)
    problems = problems or commands(sent, when, rom[reply], tv)
    if not problems:
        print(f"channel: {len(sent)} bytes in {FRAMES} frames with no answer: whole "
              f"commands, none stray")
    return problems


def selftest(rom: bytes, sym: str, tv: str) -> list[str]:
    hold = {name: int(value, 16) for name, value in
            re.findall(r"^(HOLD\w*)\s+([0-9a-f]{4})", sym, re.M)}
    # lda #HOLD_FRAMES / sta HOLD
    wait = bytes((0xA9, hold.get("HOLD_FRAMES", 0), 0x85, hold.get("HOLD", 0)))
    if SEND not in rom or rom.count(wait) != 1 or set(rom[FREE:FREE + 16]) - set(EMPTY):
        return ["selftest: this ROM cannot take the faults"]

    def last_send(code: bytes) -> bytes:
        """The checksum's send replaced by `code`, as long."""
        at = rom.rindex(SEND)
        return rom[:at] + code + rom[at + len(SEND):]

    def and_then(code: bytes) -> bytes:
        """After the checksum's send, `code`."""
        changed = bytearray(last_send(bytes((0x20, FREE & 0xFF, 0xF0 | FREE >> 8))))
        code = SEND + code + b"\x60"
        changed[FREE:FREE + len(code)] = code
        return bytes(changed)

    def with_code(page: int) -> bytes:
        data = bytearray(rom)
        data[page + 0x80] = 0x60
        return bytes(data)

    problems = []
    # A log command ($80) every frame wants no answer, so no silence.
    log = [0xAB, 0xCD, 0x5A, ONE_WAY, 1, 0x41, (0x5A + ONE_WAY + 1 + 0x41) & 0xFF]
    refused = commands(log * 3, [i // len(log) for i in range(3 * len(log))], 0x5A, tv)
    if refused:
        problems.append(f"one-way commands, a frame apart: {refused}")
    for what, said, changed in (
            # ldy #$F5 / lda $FDFF,y: reads $FDF4, then $FEF4.
            ("an index that crosses a page", "dummy reads of $FDF4",
             and_then(b"\xa0\xf5\xb9\xff\xfd")),
            ("a send by a store", "a store to $FD", last_send(b"\x9d\x00\xfd")),
            ("a byte not sent", "a wrong checksum", last_send(b"\xea\xea\xea")),
            ("a byte too many", "$20 in place of a header",
             and_then(b"\xa2\x20" + SEND)),
            ("a command too soon after one with no answer", "50 ms or less",
             rom.replace(wait, b"\xa9\x01" + wait[2:])),
            ("code on the command page", f"at ${0xF080 | pages()[0]:04X}, on the pages",
             with_code(pages()[0])),
            ("code on an input window", f"at ${0xF080 | windows()[0]:04X}, on the pages",
             with_code(windows()[0]))):
        found = check(changed, tv)
        if not found or any(said not in problem for problem in found):
            problems.append(f"{what}: check says {found or 'nothing'}")
    if not problems:
        print(f"channel: 7 faults, each caught for its own reason ({tv})")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("mode", choices=("check", "selftest"))
    ap.add_argument("rom", type=Path)
    ap.add_argument("--tv", choices=("PAL", "NTSC"), default="PAL")
    args = ap.parse_args()
    rom = args.rom.read_bytes()
    try:
        if args.mode == "check":
            problems = check(rom, args.tv)
        else:
            problems = selftest(rom, args.rom.with_suffix(".sym").read_text(), args.tv)
    except emu_check.EmulatorError as e:
        print(f"channel_check: {e}", file=sys.stderr)
        return 1
    for problem in problems:
        print(f"FAIL {problem}")
    return 3 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
