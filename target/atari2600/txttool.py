#!/usr/bin/env python3
"""txttool — the text ROM's page generator, on the host (standard library).

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
target/atari2600/txttool.py at commit fb74bc6, unchanged.

    txttool.py page COLS PARITY OUT.inc   the initial page as DASM source
                                          (the ROM's generated-code area)
    txttool.py setup COLS PARITY OUT.inc  the initial setup block (the
                                          players' positions and modes)
    txttool.py bytes COLS PARITY          the page and the setup block as
                                          hex, for the host test against the
                                          RP's generator
    txttool.py bankshape OUT.inc          the banked text ROM's shape
                                          (src/txtbank.asm): its page banks,
                                          its lines, where a page ends
    txttool.py bankpages COLS PARITY OUT.inc
                                          every page bank's initial page in
                                          the banked text ROM
    txttool.py layout SYM OUT.h           the RP's layout header, from the
                                          ROM's symbols
    txttool.py banklayout SYM OUT.h       the same for the banked text ROM
    txttool.py streampage COLS PARITY a|b OUT.inc
                                          a region's initial code in the
                                          streaming text ROM
    txttool.py streamlayout SYM OUT.h     the streaming text ROM's layout
    txttool.py font OUT.h                 the RP's font header, from
                                          txtfont.py
    txttool.py blankpage SCANLINES OUT.inc
                                          an empty page of SCANLINES (the QR
                                          screen ROM's initial page: the RP
                                          writes the screen)
    txttool.py qrlayout SYM OUT.h         the QR screen ROM's layout

COLS is the kernel: 32 or 12 columns. PARITY is the frame variant (0 even, 1
odd), which only the 32-column kernel uses.

The text ROM (src/txtrom.asm) runs a page of 6507 code that the RP generates
and sets the two players up from a setup block the RP writes with it, so one
ROM serves every kernel. rp/src/txtgen.c is the same generator on the RP;
tools/dev/txtgen_test.py checks they agree.

32 columns, the way the PlusCart menu draws text
(https://github.com/Al-Nafuur/United-Carts-of-Atari, GPL-3 like this
repository): each scanline of text is unrolled 6507 code, two kernels (A and
B) that each draw half the characters with immediate loads and mid-line
RESP0 hits, and whose immediate operands carry the font: two 4-pixel
characters a byte (the left one in the high nibble). The kernels alternate
down the scanlines, A-B-A-B on even frames and B-A-B-A on odd ones, so every
character shows on every other frame. The byte templates and their patch
offsets below are PlusCart's (cartridge_firmware.c: kernel_a, kernel_b,
mac_kernel_a, mac_kernel_a_both, mac_kernel_b_both), unchanged.

12 columns, no flicker: the 48-pixel trick (three close copies of each
player, player 1 eight pixels right of player 0, both vertically delayed),
each sprite byte two 4-pixel characters. Each scanline loads the first three
bytes before the picture starts and the last three into A, X and Y, then
writes them four times three cycles apart as the beam crosses the copies.

The page: TEXT_LINES lines. Each line is one scanline that sets the colour,
12 kernel scanlines, one that clears the players, and GAP_LINES empty ones;
empty scanlines then up to TEXT_SCANLINES, the same for every kernel; then a
jump back to the ROM (TEXT_DONE).
"""

import sys

import txtfont

TEXT_CODE = 0xF000        # the generated-code area (src/txtrom.asm)
TEXT_CODE_END = 0xFE00
TEXT_DONE = 0xFF00        # where the page jumps back to (src/txtrom.asm)
TEXT_LINES = 5
GAP_LINES = 2
LINE_SCANLINES = 1 + txtfont.CHAR_HEIGHT + 1 + GAP_LINES
TEXT_SCANLINES = TEXT_LINES * LINE_SCANLINES
TEXT_COLOUR = 0x0E
KERNELS = (32, 12)

# PlusCart's templates (cartridge_firmware.c). 0x00 where a patch goes.
KERNEL_A = [0xA2, 0x00, 0xA9, 0x00, 0x85, 0x1C, 0xA9, 0x00, 0x85, 0x1B,
            0xA0, 0x00, 0x8E, 0x1B, 0x00, 0xEA, 0xA2, 0x00, 0xA9, 0x00,
            0x85, 0x1C, 0xA9, 0x00, 0x8D, 0x1C, 0x00, 0x85, 0x10, 0x84,
            0x1B, 0x85, 0x10, 0x8E, 0x1B, 0x00, 0xA9, 0x00, 0x8D, 0x1B,
            0x00, 0xA2, 0x80, 0x86, 0x21, 0xEA, 0x85, 0x10]
KERNEL_B = [0xA0, 0x00, 0xA9, 0x00, 0x85, 0x1C, 0xA2, 0x00, 0xA9, 0x00,
            0x85, 0x1B, 0xA9, 0x00, 0x85, 0x1B, 0xA9, 0x00, 0x8D, 0x1B,
            0x00, 0x86, 0x1C, 0x85, 0x10, 0x84, 0x1C, 0x85, 0x10, 0xA9,
            0x00, 0x8D, 0x1B, 0x00, 0xA9, 0x00, 0x85, 0x1B, 0xA2, 0x00,
            0x86, 0x21, 0x8D, 0x2A, 0x00, 0x8D, 0x10, 0x00]
PREFIX_A = [0x04, 0x00, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA]        # SLEEP 13
PREFIX_A_FIRST = [0xEA] * 7                                   # SLEEP 14
PREFIX_B = [0x85, 0x2A, 0x85, 0x10, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA]
# (patch offset, first character, shift) for each immediate.
PATCH_A = [(1, 4, 0), (3, 8, 0), (7, 0, 0), (11, 22, 1), (17, 26, 1),
           (19, 12, 0), (23, 16, 0), (37, 30, 1)]
PATCH_B = [(1, 18, 0), (3, 10, 0), (7, 14, 0), (9, 2, 0), (13, 6, 0),
           (17, 20, 0), (30, 24, 0), (35, 28, 0)]

# The 12-column kernel. Player 0 at X12, player 1 at X12 + 8; the four late
# writes start SLEEP12 cycles after the loads (cycle 21 of the scanline).
X12 = 56
SLEEP12 = 21

# This ROM's page pieces.
STA_WSYNC = [0x85, 0x02]
ZERO_SPRITES = [0xA2, 0x00, 0x86, 0x1B, 0x86, 0x1C]          # ldx #0, stx GRP0/1
ZERO_SPRITES_VDEL = ZERO_SPRITES + [0x86, 0x1B]               # and GRP0 again

# The setup block: P0 x, P1 x, NUSIZ0, NUSIZ1, VDELP0, VDELP1, HMP0, HMP1.
SETUP_BYTES = 8


def setup(cols: int, parity: int) -> list[int]:
    if cols == 32:
        return [3 if parity & 1 else 0, 48, 0x03, 0x03, 0, 0, 0xC0, 0x80]
    return [X12, X12 + 8, 0x03, 0x03, 1, 1, 0x00, 0x00]


def sleep(cycles: int) -> list[int]:
    """cycles (2 or more) of NOPs: `nop` 2 cycles, `nop $00` 3."""
    assert cycles >= 2
    return ([0x04, 0x00] if cycles & 1 else []) + [0xEA] * (
        (cycles - (3 if cycles & 1 else 0)) // 2)


def set_colour(colour: int) -> list[int]:
    return [0xA9, colour, 0x85, 0x06, 0x85, 0x07]             # COLUP0, COLUP1


def glyph_row(ch: str, row: int) -> int:
    return txtfont.GLYPHS.get(ord(ch), txtfont.GLYPHS[32])[row] & 0xF


def two_chars(text: str, first: int, row: int) -> int:
    return (glyph_row(text[first], row) << 4) | glyph_row(text[first + 1], row)


def kernel(template: list[int], patches, text: str, row: int) -> list[int]:
    code = list(template)
    for offset, first, shift in patches:
        code[offset] = (two_chars(text, first, row) << shift) & 0xFF
    return code


def kernel12(text: str, row: int) -> list[int]:
    d = [two_chars(text, 2 * i, row) for i in range(6)]
    return ([0xA9, d[0], 0x85, 0x1B,          # lda #d0, sta GRP0
             0xA9, d[1], 0x85, 0x1C,          # lda #d1, sta GRP1
             0xA9, d[2], 0x85, 0x1B,          # lda #d2, sta GRP0
             0xA0, d[5], 0xA2, d[4], 0xA9, d[3]]   # ldy #d5, ldx #d4, lda #d3
            + sleep(SLEEP12)
            + [0x85, 0x1C, 0x86, 0x1B,        # sta GRP1, stx GRP0
               0x84, 0x1C, 0x85, 0x1B]        # sty GRP1, sta GRP0
            + STA_WSYNC)


def generate(lines: list[str], parity: int, cols: int = 32,
             max_lines: int = TEXT_LINES, done: int = TEXT_DONE,
             end: int = TEXT_CODE_END) -> list[int]:
    """The page for up to max_lines lines, padded to max_lines' scanlines,
    ending with a jump to `done` (the ROM's TextDone; in the banked text ROM
    a trampoline to the next bank). It must end before `end` (the banked
    text ROM's pages end lower than the others')."""
    if cols not in KERNELS:
        sys.exit(f"txttool: no {cols}-column kernel")
    code = []
    for line in lines[:max_lines]:
        text = (line + " " * cols)[:cols]
        code += set_colour(TEXT_COLOUR) + STA_WSYNC
        for row in range(txtfont.CHAR_HEIGHT):
            if cols == 12:
                code += kernel12(text, row)
            elif (parity + row) & 1:
                code += PREFIX_B + kernel(KERNEL_B, PATCH_B, text, row)
            else:
                code += ((PREFIX_A_FIRST if row == 0 else PREFIX_A)
                         + kernel(KERNEL_A, PATCH_A, text, row))
        code += (ZERO_SPRITES_VDEL if cols == 12 else ZERO_SPRITES) + STA_WSYNC
        code += STA_WSYNC * GAP_LINES
    used = min(len(lines), max_lines) * LINE_SCANLINES
    code += STA_WSYNC * (max_lines * LINE_SCANLINES - used)
    code += [0x4C, done & 0xFF, done >> 8]                    # jmp done
    if len(code) > end - TEXT_CODE:
        sys.exit(f"txttool: the page is {len(code)} bytes, the area "
                 f"{end - TEXT_CODE}")
    return code


SAMPLE = {
    32: ["SidecarTridge VCS ROM emulator",
         "32 columns of text, the PlusCart",
         "way: http://sidecart.local",
         "THE QUICK BROWN FOX JUMPS OVER",
         "0123456789 !\"#$%&'()*+,-./:;<=>?"],
    12: ["VCS SIDECART",
         "12 columns, ",
         "no flicker. ",
         "Fox jumps 42",
         "0123456789!?"],
}


# The banked text ROM (src/txtbank.asm, F4): bank 0 holds the program, and
# bank i + 1 a page of BANK_LINES[i] lines, for as many banks as BANK_LINES
# has entries (seven at most); the banks after them are unused. Every page
# ends before BANK_PAGE_END, which leaves $F800-$FDFF of every bank to the
# input windows and the command channel. Each page ends with a jump to the
# trampoline of the next bank, the last to bank 0's (back to TextDone).
# Trampoline k, at TRAMP_BASE + TRAMP_SIZE * k in every bank: `bit $FFF4+k`,
# `jmp $F000` (k 0: `jmp TextDone`).
#
# This is the ROM's shape, and the one place it is written: txtbank.asm
# takes it from the include `bankshape` writes, the RP from the layout header
# `banklayout` writes, and the host test from here.
BANK_LINES = (2, 2, 2, 2, 2, 2)
BANK_PAGE_END = 0xF800
F4_BANKS = 8
TRAMP_BASE = 0xFF80
TRAMP_SIZE = 6

# The 12 lines of the banked and streaming text ROMs' initial pages. They
# still say "3 banks", the banked ROM's shape until v0.1.2: the 32-column
# pictures of these words are references seen on the console
# (tools/dev/txt_check.py), and are rewritten only after a new picture has
# been seen right there.
SAMPLE_BANKED = {
    32: ["SidecarTridge VCS ROM emulator",
         "32 columns in 3 banks of 4 KB:",
         "12 lines of generated code, the",
         "PlusCart way, F4 bank switching",
         "--------------------------------",
         "THE QUICK BROWN FOX JUMPS OVER",
         "the lazy dog 0123456789",
         "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}",
         "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
         "abcdefghijklmnopqrstuvwxyz",
         "http://sidecart.local",
         "line 12 of 12"],
    12: ["VCS SIDECART", "12 columns,", "3 banks of", "4 KB, F4",
         "------------", "THE QUICK", "BROWN FOX", "jumps over",
         "the lazy dog", "0123456789", "!?#$%&*+-/:=", "line 12"],
}


def tramp(bank: int) -> int:
    return TRAMP_BASE + TRAMP_SIZE * bank


def bank_page(lines: list[str], parity: int, cols: int, bank: int) -> list[int]:
    """The page of bank `bank` (1 to len(BANK_LINES)) of the banked text
    ROM."""
    first = sum(BANK_LINES[:bank - 1])
    count = BANK_LINES[bank - 1]
    done = tramp(bank + 1 if bank < len(BANK_LINES) else 0)
    return generate(lines[first:first + count], parity, cols, count, done,
                    BANK_PAGE_END)


def bank_shape() -> str:
    """The banked text ROM's shape as DASM source: what txtbank.asm needs
    before its pages."""
    if not 1 <= len(BANK_LINES) < F4_BANKS:
        sys.exit(f"txttool: {len(BANK_LINES)} page banks, 1 to "
                 f"{F4_BANKS - 1} fit an F4 cartridge beside the program")
    return "\n".join([
        "; Generated by target/atari2600/txttool.py: the banked text ROM's "
        "shape",
        "; (its BANK_LINES and BANK_PAGE_END).",
        f"PAGE_BANKS      = {len(BANK_LINES)}",
        f"TEXT_LINES      = {sum(BANK_LINES)}",
        f"TEXT_PAGE_END   = ${BANK_PAGE_END:04X}", ""])


def bank_pages(lines: list[str], parity: int, cols: int) -> str:
    """Every page bank of the banked text ROM as DASM source, each between
    txtbank.asm's PAGE_START and PAGE_END, padded to BANK_PAGE_END."""
    out = []
    for bank in range(1, len(BANK_LINES) + 1):
        code = bank_page(lines, parity, cols, bank)
        size = len(code)
        code += [0xFF] * (BANK_PAGE_END - TEXT_CODE - size)
        out += [f"        PAGE_START {bank}",
                inc(code, f"bank {bank}'s initial page ({cols} columns, "
                          f"parity {parity}, {BANK_LINES[bank - 1]} lines, "
                          f"{size} bytes of code)").rstrip("\n"),
                f"        PAGE_END {bank}"]
    return "\n".join(out) + "\n"


# The streaming text ROM (src/txtstream.asm, 4 KB): the 12 lines of
# SAMPLE_BANKED as SEGMENTS segments of SEGMENT_LINES lines, run from two
# regions in turn; segment k is in region A when k is even. Each ends with a
# jump to the other region, the last to TextDone. The initial image holds
# segments 0 and 1, the second padded to the rest of the text's scanlines.
SEGMENT_LINES = 2
SEGMENTS = 6
REGION_A = 0xF000
REGION_B = 0xF700
REGION_SIZE = REGION_B - REGION_A


def stream_segment(lines: list[str], parity: int, cols: int, k: int,
                   static: bool = False) -> list[int]:
    """Segment k of the streaming ROM; `static` pads it to the end of the
    text and returns to TextDone (the emulator's image)."""
    seg = lines[k * SEGMENT_LINES:(k + 1) * SEGMENT_LINES]
    if static:
        return generate(seg, parity, cols,
                        SEGMENT_LINES * (SEGMENTS - k), TEXT_DONE)
    if k == SEGMENTS - 1:
        done = TEXT_DONE
    else:
        done = REGION_B if k % 2 == 0 else REGION_A
    return generate(seg, parity, cols, SEGMENT_LINES, done)


def inc(code: list[int], title: str) -> str:
    out = [f"; Generated by target/atari2600/txttool.py: {title}."]
    for i in range(0, len(code), 16):
        out.append("        .byte " + ", ".join(f"${b:02X}"
                                               for b in code[i:i + 16]))
    return "\n".join(out) + "\n"


def write_if_changed(path: str, text: str) -> None:
    try:
        with open(path) as f:
            if f.read() == text:
                print(f"{path} unchanged")
                return
    except FileNotFoundError:
        pass
    with open(path, "w") as f:
        f.write(text)
    print(f"wrote {path}")


def read_symbols(sym: str) -> dict[str, int]:
    found = {}
    with open(sym) as f:
        for line in f:
            p = line.split()
            if len(p) >= 2:
                try:
                    found[p[0]] = int(p[1], 16)
                except ValueError:
                    pass
    return found


def cmd_layout(sym: str, out: str) -> None:
    found = read_symbols(sym)
    names = ("TEXT_CODE", "TEXT_SETUP", "TEXT_LINES", "GAP_LINES",
             "TEXT_SCANLINES", "TextDone")
    missing = [n for n in names if n not in found]
    if missing:
        sys.exit(f"{sym}: missing {', '.join(missing)}")
    if (found["TEXT_LINES"], found["GAP_LINES"], found["TEXT_SCANLINES"],
            found["TextDone"]) != (TEXT_LINES, GAP_LINES, TEXT_SCANLINES,
                                   TEXT_DONE):
        sys.exit(f"{sym}: the ROM's page shape differs from txttool.py's")
    text = "\n".join([
        "// Generated by target/atari2600/txttool.py from the text ROM's "
        "symbols.",
        "// Do not edit: rebuild with `make -C target/atari2600`.",
        "#pragma once", "",
        "// Offsets in the 4 KB image ($F000 is 0) and the page's shape.",
        f"#define TXT_CODE_OFFSET 0x{found['TEXT_CODE'] - 0xF000:03X}",
        f"#define TXT_CODE_END_OFFSET 0x{TEXT_CODE_END - 0xF000:03X}",
        f"#define TXT_SETUP_OFFSET 0x{found['TEXT_SETUP'] - 0xF000:03X}",
        f"#define TXT_SETUP_BYTES {SETUP_BYTES}",
        f"#define TXT_DONE_ADDR 0x{found['TextDone']:04X}",
        f"#define TXT_LINES {found['TEXT_LINES']}",
        f"#define TXT_GAP_LINES {found['GAP_LINES']}",
        f"#define TXT_SCANLINES {found['TEXT_SCANLINES']}", ""])
    write_if_changed(out, text)


def cmd_qrlayout(sym: str, out: str) -> None:
    """The QR screen ROM (src/txtrom.asm with QR_SCREEN=1): its page covers
    TEXT_SCANLINES, generated by txtgen_qrPage."""
    found = read_symbols(sym)
    names = ("TEXT_CODE", "TEXT_SETUP", "TEXT_SCANLINES", "TextDone",
             "QR_SCREEN")
    missing = [n for n in names if n not in found]
    if missing or not found["QR_SCREEN"]:
        sys.exit(f"{sym}: not the QR screen ROM ({', '.join(missing)})")
    text = "\n".join([
        "// Generated by target/atari2600/txttool.py from the QR screen ROM's "
        "symbols.",
        "// Do not edit: rebuild with `make -C target/atari2600`.",
        "#pragma once", "",
        "// Offsets in the 4 KB image ($F000 is 0) and the page's scanlines.",
        f"#define TXTQR_CODE_OFFSET 0x{found['TEXT_CODE'] - 0xF000:03X}",
        f"#define TXTQR_CODE_END_OFFSET 0x{TEXT_CODE_END - 0xF000:03X}",
        f"#define TXTQR_SETUP_OFFSET 0x{found['TEXT_SETUP'] - 0xF000:03X}",
        f"#define TXTQR_DONE_ADDR 0x{found['TextDone']:04X}",
        f"#define TXTQR_SCANLINES {found['TEXT_SCANLINES']}", ""])
    write_if_changed(out, text)


def cmd_banklayout(sym: str, out: str) -> None:
    found = read_symbols(sym)
    names = ("TEXT_CODE", "TEXT_PAGE_END", "TEXT_SETUP", "PAGE_BANKS",
             "TEXT_LINES", "GAP_LINES", "TRAMP_BASE", "TRAMP_SIZE")
    missing = [n for n in names if n not in found]
    if missing:
        sys.exit(f"{sym}: missing {', '.join(missing)}")
    if ((found["PAGE_BANKS"], found["TEXT_LINES"], found["TEXT_PAGE_END"])
            != (len(BANK_LINES), sum(BANK_LINES), BANK_PAGE_END)
            or found["GAP_LINES"] != GAP_LINES
            or (found["TRAMP_BASE"], found["TRAMP_SIZE"])
            != (TRAMP_BASE, TRAMP_SIZE)):
        sys.exit(f"{sym}: the banked ROM's shape differs from txttool.py's")
    text = "\n".join([
        "// Generated by target/atari2600/txttool.py from the banked text "
        "ROM's symbols.",
        "// Do not edit: rebuild with `make -C target/atari2600`.",
        "#pragma once", "",
        "// Offsets in each 4 KB bank ($F000 is 0): a page in each of banks 1 "
        "to",
        "// TXT_PAGE_BANKS, of TXT_BANK_LINES' lines, ending before",
        "// TXT_CODE_END_OFFSET; the setup block in bank 0. Trampoline k: "
        "`bit $FFF4+k`,",
        "// `jmp` to bank k's page.",
        f"#define TXT_CODE_OFFSET 0x{found['TEXT_CODE'] - 0xF000:03X}",
        f"#define TXT_CODE_END_OFFSET 0x{found['TEXT_PAGE_END'] - 0xF000:03X}",
        f"#define TXT_SETUP_OFFSET 0x{found['TEXT_SETUP'] - 0xF000:03X}",
        f"#define TXT_SETUP_BYTES {SETUP_BYTES}",
        f"#define TXT_PAGE_BANKS {found['PAGE_BANKS']}",
        "#define TXT_BANK_LINES {" + ", ".join(map(str, BANK_LINES)) + "}",
        f"#define TXT_LINES {found['TEXT_LINES']}",
        f"#define TXT_GAP_LINES {found['GAP_LINES']}",
        f"#define TXT_LINE_SCANLINES {LINE_SCANLINES}",
        f"#define TXT_TRAMP_BASE 0x{found['TRAMP_BASE']:04X}",
        f"#define TXT_TRAMP_SIZE {found['TRAMP_SIZE']}", ""])
    write_if_changed(out, text)


def cmd_streamlayout(sym: str, out: str) -> None:
    found = read_symbols(sym)
    names = ("REGION_A", "REGION_B", "REGION_END", "TEXT_SETUP",
             "SEGMENT_LINES", "SEGMENTS", "GAP_LINES", "TextDone")
    missing = [n for n in names if n not in found]
    if missing:
        sys.exit(f"{sym}: missing {', '.join(missing)}")
    if ((found["REGION_A"], found["REGION_B"], found["SEGMENT_LINES"],
         found["SEGMENTS"], found["GAP_LINES"], found["TextDone"])
            != (REGION_A, REGION_B, SEGMENT_LINES, SEGMENTS, GAP_LINES,
                TEXT_DONE)):
        sys.exit(f"{sym}: the streaming ROM's shape differs from txttool.py's")
    text = "\n".join([
        "// Generated by target/atari2600/txttool.py from the streaming text "
        "ROM's symbols.",
        "// Do not edit: rebuild with `make -C target/atari2600`.",
        "#pragma once", "",
        "// Offsets in the 4 KB image ($F000 is 0); addresses as the 6507 "
        "sees them.",
        f"#define TXT_REGION_A_OFFSET 0x{found['REGION_A'] - 0xF000:03X}",
        f"#define TXT_REGION_B_OFFSET 0x{found['REGION_B'] - 0xF000:03X}",
        f"#define TXT_REGION_SIZE 0x{found['REGION_B'] - found['REGION_A']:03X}",
        f"#define TXT_REGION_A_ADDR 0x{found['REGION_A']:04X}",
        f"#define TXT_REGION_B_ADDR 0x{found['REGION_B']:04X}",
        f"#define TXT_SETUP_OFFSET 0x{found['TEXT_SETUP'] - 0xF000:03X}",
        f"#define TXT_SETUP_BYTES {SETUP_BYTES}",
        f"#define TXT_DONE_ADDR 0x{found['TextDone']:04X}",
        f"#define TXT_SEGMENT_LINES {found['SEGMENT_LINES']}",
        f"#define TXT_SEGMENTS {found['SEGMENTS']}",
        f"#define TXT_LINES {found['SEGMENT_LINES'] * found['SEGMENTS']}",
        f"#define TXT_GAP_LINES {found['GAP_LINES']}",
        f"#define TXT_LINE_SCANLINES {LINE_SCANLINES}", ""])
    write_if_changed(out, text)


def cmd_font(out: str) -> None:
    lines = ["// Generated by target/atari2600/txttool.py from txtfont.py: the "
             "\"Glacier Belle\"",
             "// font of the PlusCart/UnoCart menu "
             "(github.com/Al-Nafuur/United-Carts-of-Atari,",
             "// GPL-3). Do not edit: rebuild with `make -C target/atari2600`.",
             "#pragma once", "", "#include <stdint.h>", "",
             "#define TXT_FONT_FIRST 32", "#define TXT_FONT_LAST 126",
             f"#define TXT_CHAR_HEIGHT {txtfont.CHAR_HEIGHT}", "",
             "// Each character's 12 rows, top first; 4-bit, the leftmost "
             "pixel in bit 3.",
             "static const uint8_t txtFont[TXT_FONT_LAST - TXT_FONT_FIRST + 1]"
             "[TXT_CHAR_HEIGHT] = {"]
    for c in range(32, 127):
        rows = ", ".join(f"0x{v:X}" for v in txtfont.GLYPHS[c])
        lines.append(f"    {{{rows}}},  // {c}")
    lines += ["};", ""]
    write_if_changed(out, "\n".join(lines))


def main() -> int:
    a = sys.argv[1:]
    if a[:1] == ["layout"] and len(a) == 3:
        cmd_layout(a[1], a[2])
    elif a[:1] == ["banklayout"] and len(a) == 3:
        cmd_banklayout(a[1], a[2])
    elif a[:1] == ["qrlayout"] and len(a) == 3:
        cmd_qrlayout(a[1], a[2])
    elif a[:1] == ["blankpage"] and len(a) == 3:
        scanlines = int(a[1])
        code = STA_WSYNC * scanlines + [0x4C, TEXT_DONE & 0xFF, TEXT_DONE >> 8]
        size = len(code)
        code += [0xFF] * (TEXT_CODE_END - TEXT_CODE - len(code))
        with open(a[2], "w") as f:
            f.write(inc(code, f"an empty page of {scanlines} scanlines "
                              f"({size} bytes of code)"))
    elif a[:1] == ["font"] and len(a) == 2:
        cmd_font(a[1])
    elif a[:1] in (["page"], ["setup"]) and len(a) == 4:
        cols, parity = int(a[1]), int(a[2])
        if a[0] == "page":
            code = generate(SAMPLE[cols], parity, cols)
            size = len(code)
            code += [0xFF] * (TEXT_CODE_END - TEXT_CODE - len(code))
            title = (f"the text ROM's initial page ({cols} columns, parity "
                     f"{parity}, {size} bytes of code)")
        else:
            code = setup(cols, parity)
            title = f"the text ROM's initial setup ({cols} columns, parity {parity})"
        with open(a[3], "w") as f:
            f.write(inc(code, title))
    elif a[:1] == ["bankshape"] and len(a) == 2:
        with open(a[1], "w") as f:
            f.write(bank_shape())
    elif a[:1] == ["bankpages"] and len(a) == 4:
        cols, parity = int(a[1]), int(a[2])
        with open(a[3], "w") as f:
            f.write(bank_pages(SAMPLE_BANKED[cols], parity, cols))
    elif a[:1] == ["streampage"] and len(a) == 5:
        cols, parity, region = int(a[1]), int(a[2]), a[3]
        k = {"a": 0, "b": 1}[region]
        code = stream_segment(SAMPLE_BANKED[cols], parity, cols, k,
                              static=(k == 1))
        size = len(code)
        if size > REGION_SIZE:
            sys.exit(f"txttool: region {region} needs {size} bytes, "
                     f"{REGION_SIZE} fit")
        code += [0xFF] * (REGION_SIZE - size)
        with open(a[4], "w") as f:
            f.write(inc(code, f"the streaming ROM's region {region.upper()}"
                              f" ({cols} columns, parity {parity}, segment "
                              f"{k}, {size} bytes of code)"))
    elif a[:1] == ["streamlayout"] and len(a) == 3:
        cmd_streamlayout(a[1], a[2])
    elif a[:1] == ["bytes"] and len(a) == 3:
        cols, parity = int(a[1]), int(a[2])
        print("".join(f"{b:02X}" for b in generate(SAMPLE[cols], parity, cols)))
        print("".join(f"{b:02X}" for b in setup(cols, parity)))
    else:
        sys.exit(__doc__)
    return 0


if __name__ == "__main__":
    sys.exit(main())
