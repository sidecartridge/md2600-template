#!/usr/bin/env python3
"""fb_check — run the framebuffer ROM on Stella, unattended, and check that
it draws its framebuffer exactly.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/fb_check.py at commit fb74bc6, unchanged.

    python3 tools/dev/fb_check.py ROM [--tv PAL|NTSC] [--frames N]
                                      [--expect-shift DX]

Runs the ROM for N frames and checks, as emu_check.py does for the test ROM
(its picture()): a plain 4K cartridge, the standard's line count on the last
frame and no frame longer, and the ROM's frame counter ($82-$83) equal to
the emulator's frame. Then it decodes the screenshot (one row a scanline)
back into the framebuffer, 40 pixels by the rows in the ROM's .sym file, and
compares it, pixel for pixel, with the initial frame
target/atari2600/fbtool.py generated for that ROM; and each row's colour is
the same on its pixels across the row. The first row's scanline is found by
trying every one the picture has room for: only the best is reported.

--expect-shift DX compares against the frame shifted DX pixels to the right
instead: the check must then fail, which proves it can see a one-pixel
error.

Exits 0 on PASS, 3 on FAIL, 1 when the emulator cannot be run. Standard
library only.
"""

from __future__ import annotations

import argparse
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
LOGS = os.path.join(HERE, "logs")
sys.path.insert(0, os.path.join(HERE, "..", "..", "target", "atari2600"))
import fbtool  # noqa: E402
import emu_check  # noqa: E402

LINES = {"PAL": 312, "NTSC": 262}
WIDTH = fbtool.WIDTH
DARK = 40  # a pixel whose channels are all below this is background (black)


def read_png(path: str) -> tuple[int, int, list[bytes]]:
    """8-bit RGB, non-interlaced PNG -> width, height, rows of RGB bytes."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, ihdr = 8, b"", None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    width, height, depth, ctype, _, _, interlace = ihdr
    if depth != 8 or ctype not in (2, 6) or interlace:
        raise ValueError(f"{path}: not 8-bit RGB(A), non-interlaced")
    bpp = 3 if ctype == 2 else 4
    raw = zlib.decompress(idat)
    stride = width * bpp
    rows, prev = [], bytearray(stride)
    for y in range(height):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 0xFF
            elif f == 2:
                line[i] = (line[i] + b) & 0xFF
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 0xFF
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pred) & 0xFF
        rows.append(bytes(line) if bpp == 3 else bytes(
            line[j] for j in range(stride) if j % 4 != 3))
        prev = line
    return width, height, rows


def sym_value(sym: str, name: str) -> int:
    with open(sym) as f:
        for line in f:
            parts = line.split()
            if parts and parts[0] == name:
                return int(parts[1], 16)
    raise ValueError(f"{sym}: no {name}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("rom")
    ap.add_argument("--tv", choices=sorted(LINES), default="PAL")
    ap.add_argument("--frames", type=int, default=100)
    ap.add_argument("--expect-shift", type=int, default=0, metavar="DX")
    ap.add_argument("--frame", help="compare with this frame (fbtool.py's "
                    "text format) instead of the initial test frame")
    args = ap.parse_args()
    rom = os.path.abspath(args.rom)
    sym = os.path.splitext(rom)[0] + ".sym"
    rows = sym_value(sym, "FB_ROWS")
    per_row = sym_value(sym, "FB_LINES_PER_ROW")
    os.makedirs(LOGS, exist_ok=True)
    shot = os.path.join(LOGS, os.path.splitext(os.path.basename(rom))[0]
                        + f"-{args.tv.lower()}.png")
    try:
        reasons, frames, lines = emu_check.picture(rom, args.tv, args.frames,
                                                   shot)
    except emu_check.EmulatorError as e:
        print(f"fb_check: {e}", file=sys.stderr)
        return 1
    if not os.path.exists(shot):
        print("FAIL: " + "; ".join(reasons))
        return 3

    width, height, png = read_png(shot)
    px_per_col = width / WIDTH
    if args.frame:
        want_pixels, _ = fbtool.read_frame(args.frame)
        if len(want_pixels) != rows:
            sys.exit(f"{args.frame}: {len(want_pixels)} rows, the ROM has "
                     f"{rows}")
    else:
        want_pixels, _ = fbtool.initial_frame(rows)
    if args.expect_shift:
        dx = args.expect_shift
        want_pixels = [[r[(x - dx) % WIDTH] for x in range(WIDTH)]
                       for r in want_pixels]

    def sample(y: int, col: int) -> tuple[int, int, int]:
        y = min(height - 1, max(0, y))
        x = min(width - 1, int((col + 0.5) * px_per_col))
        rgb = png[y][3 * x:3 * x + 3]
        return rgb[0], rgb[1], rgb[2]

    def row_ys(first: int, r: int) -> list[int]:
        # The row's scanlines: the picture has one row of pixels a scanline.
        return [first + per_row * r + k for k in range(per_row)]

    def decode(first: int) -> list[list[int]]:
        # Every scanline of the row must agree.
        return [[int(all(max(sample(y, x)) >= DARK for y in row_ys(first, r)))
                 for x in range(WIDTH)] for r in range(rows)]

    # Where the first row starts is found, not derived: every scanline that
    # leaves the framebuffer room in the picture is tried.
    best = None
    for first in range(max(1, height - rows * per_row + 1)):
        got = decode(first)
        wrong = sum(g != w for gr, wr in zip(got, want_pixels)
                    for g, w in zip(gr, wr))
        if best is None or wrong < best[0]:
            best = (wrong, first, got)
        if wrong == 0:
            break
    wrong, first, got = best
    # Each row's lit pixels share one colour.
    mixed = 0
    for r in range(rows):
        y = row_ys(first, r)[0]
        colours = {sample(y, x) for x in range(WIDTH) if got[r][x]}
        mixed += len(colours) > 1
    print(f"{os.path.basename(rom)} ({args.tv}): frame {args.frames}, counter "
          f"{frames}, {lines} lines; framebuffer {WIDTH} x {rows} (the first "
          f"row at line {first} of the picture's {height}): {wrong} of "
          f"{WIDTH * rows} pixels wrong, {mixed} rows with mixed colours; "
          f"screenshot {os.path.relpath(shot)}")
    if wrong:
        bad = [(r, x) for r in range(rows) for x in range(WIDTH)
               if got[r][x] != want_pixels[r][x]][:6]
        reasons.append(f"pixels: {wrong} wrong (first at row,column "
                       f"{', '.join(f'{r},{x}' for r, x in bad)})")
    if mixed:
        reasons.append(f"colour: {mixed} rows not one colour")
    if reasons:
        print("FAIL: " + "; ".join(reasons))
        return 3
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
