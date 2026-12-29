#!/usr/bin/env python3
"""bmpcode — the bitmap drawn by generated code, on the host (standard
library): rp/src/bmpcode.c's generator in Python.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
target/atari2600/bmpcode.py at commit da539e3, unchanged. Its txtstream.asm is
textpagerom.asm here, with STREAMED=1 too.

    bmpcode.py region a|b PARITY ROWS OUT.inc [REGION_B SEGMENT_ROWS]
                                    a region's initial code in the bitmap
                                    streaming ROM (src/txtstream.asm with
                                    BITMAP=1): segment 0 in A, segment 1 in
                                    B finishing the picture (an emulator
                                    cannot stream), of the test image;
                                    REGION_B and SEGMENT_ROWS for smaller
                                    regions (BMPGAME=1: 0xF400 16)
    bmpcode.py layout SYM OUT.h     the RP's layout header, from the ROM's
                                    symbols

A 128-pixel-wide bitmap with no bus stuffing: each row is one scanline of
the 32-column text kernel A or B (txttool.py, PlusCart's), its pixels in the
kernel's immediates, stored as they land (not shifted, unlike text). A and
B each draw 64 of the columns (8 blocks of 8, measured on Gopher2600):
A from columns 0, 16, 32, 48, 64, 89, 105, 121, B from 8, 24, 40, 56, 72,
80, 96, 112. They alternate down the rows, A-B-A-B on even frames and
B-A-B-A on odd ones, so every row shows whole every two frames. Columns 88,
104 and 120 are drawn by neither (the late copies land on 3-pixel steps);
96 and 112 by both. Column 0 is the screen's pixel 16.

Each row has two colours, set in the horizontal blank before it (in the
kernels' NOP time): COLUP1 for the columns player 1 draws, 32-79 in both
kernels, COLUP0 for the rest. No time is left for a background colour.

A frame's code is about 59 bytes a row, more than the 4 KB window holds: it
is cut into segments of SEGMENT_ROWS rows run from the two regions in turn,
each ending with a jump to the other region's start, the last back to
TextDone, and the RP streams them ahead of the 6507 (as the streaming text
ROM's). Every segment after the first starts on a kernel A row, and the
jump takes the 3 cycles before that row's colours, so the timing does not
move; on odd frames the segments start one row later for it. The first
segment starts with a WSYNC; the last clears the players on one more
scanline: ROWS + 2 scanlines in all.
"""

import sys

import txttool

WIDTH = 128
ROW_BYTES = WIDTH // 8
X = 16                    # the bitmap's first pixel on the screen
SEGMENT_ROWS = 24
COLOUR = 0x0E
ROWS = {"PAL": 192, "NTSC": 190}
SLEEP_A_FIRST, SLEEP_A, SLEEP_A_JUMPED = 14, 13, 10
COLOUR_CYCLES = 10        # lda #c0, sta COLUP0, lda #c1, sta COLUP1
HUE_ROWS = 8              # the test colours' hue steps every 8 rows
# Player 1 draws columns P1_FIRST to P1_LAST in both kernels (measured on
# Gopher2600), player 0 the rest: a row's two colours, COLUP1 the middle
# band, COLUP0 the outer ones.
P1_FIRST, P1_LAST = 32, 79


def column32(use_b: bool, index: int) -> int:
    _offset, first, shift = (txttool.PATCH_B if use_b
                             else txttool.PATCH_A)[index]
    return 4 * first + shift


def pixels_at(row: bytes, column: int) -> int:
    byte = column // 8
    word = row[byte] << 8 | (row[byte + 1] if byte + 1 < ROW_BYTES else 0)
    return (word << (column % 8)) >> 8 & 0xFF


def immediates(row: bytes, use_b: bool) -> list[int]:
    return [pixels_at(row, column32(use_b, i)) for i in range(8)]


def line32(use_b: bool, sleep_a: int, colours: tuple[int, int],
           imm: list[int]) -> list[int]:
    """One row: the prefix sets COLUP0 and COLUP1 in the horizontal blank
    (in A after sleep_a - 10 cycles of NOPs, in B in place of its NOPs,
    after HMOVE and RESP0), then the kernel with its immediates."""
    template, patches = ((txttool.KERNEL_B, txttool.PATCH_B) if use_b
                         else (txttool.KERNEL_A, txttool.PATCH_A))
    code = list(template)
    for (offset, _first, _shift), value in zip(patches, imm):
        code[offset] = value
    colour = [0xA9, colours[0], 0x85, 0x06, 0xA9, colours[1], 0x85, 0x07]
    if use_b:
        prefix = txttool.PREFIX_B[:4]                 # sta HMOVE, sta RESP0
    else:
        prefix = (txttool.sleep(sleep_a - COLOUR_CYCLES)
                  if sleep_a > COLOUR_CYCLES else [])
    return prefix + colour + code


def segments(rows: int, parity: int, seg_rows: int = SEGMENT_ROWS) -> int:
    return 1 + (rows - 1 - parity) // seg_rows


def segment_start(rows: int, parity: int, k: int,
                  seg_rows: int = SEGMENT_ROWS) -> int:
    return 0 if k <= 0 else min(rows, k * seg_rows + parity)


def segment(pixels: list[bytes], parity: int, k: int, next_addr: int,
            finish: bool = False, colours: list[tuple[int, int]] | None = None,
            seg_rows: int = SEGMENT_ROWS, pad_loop: bool = False) -> list[int]:
    """Segment k; `colours`: each row's (COLUP0, COLUP1), all COLOUR when
    not given. `pad_loop`: a finishing segment's empty scanlines as a loop
    (ldx #n, sta WSYNC, dex, bne: 7 bytes, the same scanlines) instead of a
    WSYNC each, for a region too small for them."""
    rows = len(pixels)
    colours = colours or [(COLOUR, COLOUR)] * rows
    code = list(txttool.STA_WSYNC) if k == 0 else []
    start = segment_start(rows, parity, k, seg_rows)
    end = segment_start(rows, parity, k + 1, seg_rows)
    for r in range(start, end):
        use_b = bool((parity + r) & 1)
        sleep_a = (SLEEP_A_FIRST if r == 0 else
                   SLEEP_A_JUMPED if r == start else SLEEP_A)
        code += line32(use_b, sleep_a, colours[r],
                       immediates(pixels[r], use_b))
    if finish or k == segments(rows, parity, seg_rows) - 1:
        code += txttool.ZERO_SPRITES + txttool.STA_WSYNC
        empty = rows - end
        if pad_loop and empty > 0:
            code += [0xA2, empty] + txttool.STA_WSYNC + [0xCA, 0xD0, 0xFB]
        else:
            code += txttool.STA_WSYNC * empty
    return code + [0x4C, next_addr & 0xFF, next_addr >> 8]


def test_image(rows: int) -> list[bytes]:
    """A border, both diagonals, a circle, a ruler of 1- to 4-pixel
    stripes, and a checkerboard: shapes that show a pixel out of place."""
    px = [[0] * WIDTH for _ in range(rows)]
    for x in range(WIDTH):
        px[0][x] = px[rows - 1][x] = 1
    for y in range(rows):
        px[y][0] = px[y][WIDTH - 1] = 1
        x = y * (WIDTH - 1) // (rows - 1)
        px[y][x] = px[y][WIDTH - 1 - x] = 1
    cx, cy, r = WIDTH // 2, rows // 2, 40
    for y in range(rows):
        for x in range(WIDTH):
            d = (x - cx) ** 2 + (y - cy) ** 2
            if r * r - r <= d <= r * r + r:
                px[y][x] = 1
    x = 4
    for w in (1, 2, 3, 4):
        for _ in range(4):
            for y in range(8, 24):
                for i in range(w):
                    px[y][x + i] = 1
            x += 2 * w
    for y in range(rows - 28, rows - 8):
        for x in range(8, 40):
            px[y][x] = (x // 4 + y // 4) & 1
    return [bytes(sum(row[8 * b + i] << (7 - i) for i in range(8))
                  for b in range(ROW_BYTES)) for row in px]


def test_colours(rows: int) -> list[tuple[int, int]]:
    """Each row's (COLUP0, COLUP1) for the test image: the hue steps every
    HUE_ROWS rows and the luminance every row (so a colour one row off
    shows), the middle band (player 1) half the hues round from the outer
    ones. Hues 2-13 only: on PAL 0, 1, 14 and 15 are greys. Luminance 6-C:
    at E Gopher2600's NTSC palette draws some neighbouring hues alike."""
    out = []
    for r in range(rows):
        hue = 2 + (r // HUE_ROWS) % 12
        luma = 2 * (r % 4)
        out.append((hue << 4 | (0x6 + luma),
                    (2 + (hue - 2 + 6) % 12) << 4 | (0xC - luma)))
    return out


def cmd_region(region: str, parity: int, rows: int, out: str,
               region_b: int = txttool.REGION_B,
               seg_rows: int = SEGMENT_ROWS) -> None:
    """Regions of the default size pad with WSYNCs (the bitmap streaming
    ROM's bytes); smaller ones with a loop."""
    k = {"a": 0, "b": 1}[region]
    pixels = test_image(rows)
    nxt = region_b if k == 0 else txttool.TEXT_DONE
    region_size = region_b - txttool.REGION_A
    code = segment(pixels, parity, k, nxt, finish=(k == 1),
                   colours=test_colours(rows), seg_rows=seg_rows,
                   pad_loop=region_size < txttool.REGION_SIZE)
    size = len(code)
    if size > region_size:
        sys.exit(f"bmpcode: region {region} needs {size} bytes, "
                 f"{region_size} fit")
    code += [0xFF] * (region_size - size)
    lines = [f"; Generated by target/atari2600/bmpcode.py: the bitmap "
             f"streaming ROM's region {region.upper()} (the test image, "
             f"{rows} rows, parity {parity}, segment {k}, {size} bytes of "
             f"code)."]
    for i in range(0, len(code), 16):
        lines.append("        .byte " + ", ".join(f"${b:02X}"
                                                 for b in code[i:i + 16]))
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")


def cmd_layout(sym: str, out: str) -> None:
    found = txttool.read_symbols(sym)
    names = ("REGION_A", "REGION_B", "TEXT_SETUP", "BITMAP_ROWS",
             "BITMAP_SEGMENT_ROWS", "TextDone")
    missing = [n for n in names if n not in found]
    if missing:
        sys.exit(f"{sym}: missing {', '.join(missing)}")
    if ((found["REGION_A"], found["TextDone"])
            != (txttool.REGION_A, txttool.TEXT_DONE)):
        sys.exit(f"{sym}: the streaming ROM's shape differs from txttool.py's")
    # The games' sound effect (BMPGAME=1): AUDC0, AUDF0, AUDV0.
    sound = ([f"#define BMPSTREAM_SOUND_OFFSET "
              f"0x{found['GAME_SOUND'] - 0xF000:03X}"]
             if "GAME_SOUND" in found else [])
    text = "\n".join([
        "// Generated by target/atari2600/bmpcode.py from the bitmap "
        "streaming ROM's symbols.",
        "// Do not edit: rebuild with `make -C target/atari2600`.",
        "#pragma once", "",
        "// Offsets in the 4 KB image ($F000 is 0); addresses as the 6507 "
        "sees them.",
        f"#define BMPSTREAM_REGION_A_OFFSET 0x{found['REGION_A'] - 0xF000:03X}",
        f"#define BMPSTREAM_REGION_B_OFFSET 0x{found['REGION_B'] - 0xF000:03X}",
        "#define BMPSTREAM_REGION_SIZE "
        f"0x{found['REGION_B'] - found['REGION_A']:03X}",
        f"#define BMPSTREAM_REGION_A_ADDR 0x{found['REGION_A']:04X}",
        f"#define BMPSTREAM_REGION_B_ADDR 0x{found['REGION_B']:04X}",
        "#define BMPSTREAM_SETUP_OFFSET "
        f"0x{found['TEXT_SETUP'] - 0xF000:03X}",
        f"#define BMPSTREAM_DONE_ADDR 0x{found['TextDone']:04X}",
        f"#define BMPSTREAM_ROWS {found['BITMAP_ROWS']}",
        f"#define BMPSTREAM_SEGMENT_ROWS {found['BITMAP_SEGMENT_ROWS']}",
        *sound, ""])
    txttool.write_if_changed(out, text)


def main() -> int:
    a = sys.argv[1:]
    if a[:1] == ["region"] and len(a) == 5:
        cmd_region(a[1], int(a[2]), int(a[3]), a[4])
    elif a[:1] == ["region"] and len(a) == 7:
        cmd_region(a[1], int(a[2]), int(a[3]), a[4], int(a[5], 0), int(a[6]))
    elif a[:1] == ["layout"] and len(a) == 3:
        cmd_layout(a[1], a[2])
    else:
        sys.exit(__doc__)
    return 0


if __name__ == "__main__":
    sys.exit(main())
