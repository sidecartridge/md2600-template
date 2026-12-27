#!/usr/bin/env python3
"""bitmap_check — the bitmap's picture on Stella (target/atari2600/src/
textpagerom.asm with BITMAP=1), every pixel of every line, by the colours that
Stella has for the 2600's.

    python3 tools/dev/bitmap_check.py ROM [--tv PAL|NTSC] [--odd]

ROM's image holds the first two pieces of bmpcode.py's test picture and colours,
as nothing streams there: their rows are compared, and the rest is black. --odd:
the build of the other of the two frames. tests/emu/app_test.py compares the
whole picture that the app streams with the same functions.

The picture is worked out here from the pixels and the colours, by which columns
each kernel draws (bmpcode.py), and not from the code. Exits 0 on PASS, 3 on
FAIL, 1 when Stella cannot be run. Standard library only.
"""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LOGS = os.path.join(HERE, "logs")
sys.path.insert(0, HERE)
import emu_check  # noqa: E402
import picture  # noqa: E402
from fb_check import read_png  # noqa: E402
import bmpcode  # noqa: E402

TIA_WIDTH = 160
BORDER = 12  # the program's black, at each side
# The screenshot's line where the picture's first row is, and the lines of the
# background's colour above it and below its last row.
FIRST_ROW = {"PAL": 31, "NTSC": 15}
AROUND = {"PAL": 18, "NTSC": 1}
NEAR = 2  # of 255: Stella's rounding, far less than any two colours differ


def on_stella(tv):
    """The palette as Stella puts it on the screen, for a PC's gamma
    (PaletteHandler::adjustedPalette, its settings untouched)."""
    return [tuple(int((v / 255) ** 1.1333 * 256 + 0.5) for v in picture.rgb(c))
            for c in picture.PALETTES[tv]]


def lines_of(pixels, colours, tv, half, two_frames):
    """What each line of the picture shows in one frame: for each of its 128
    columns the colour, or None for the background. `half` is which of the two
    frames, when the picture takes two."""
    out = []
    for line in range(bmpcode.ROWS[tv]):
        row, kernel = (line, (half + line) % 2) if two_frames else (line // 2, line % 2)
        shown = [None] * bmpcode.WIDTH
        for c, groups in enumerate(picture.OWNERS):
            for g in groups:
                if g // 2 == kernel and pixels[row][c // 8] >> (7 - c % 8) & 1:
                    shown[c] = colours[row][g]
        out.append(shown)
    return out


def wrong(shot, tv, lines, background):
    """The pixels of the screenshot `shot` that are not the picture `lines`, on
    `background`, with its black borders."""
    width, _, png = read_png(shot)
    wide = width // TIA_WIDTH
    palette = on_stella(tv)
    ground, margin = palette[background // 2], [None] * (bmpcode.X - BORDER)
    whole = [[None] * bmpcode.WIDTH] * AROUND[tv]
    bad = 0
    for y, line in enumerate(whole + lines + whole, FIRST_ROW[tv] - AROUND[tv]):
        want = ([palette[0]] * BORDER
                + [ground if c is None else palette[c // 2] for c in margin + line + margin]
                + [palette[0]] * BORDER)
        for x, colour in enumerate(want):
            at = 3 * wide * x
            got = tuple(png[y][at:at + 3])
            bad += any(abs(a - b) > NEAR for a, b in zip(got, colour))
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("rom")
    ap.add_argument("--tv", choices=("PAL", "NTSC"), default="PAL")
    ap.add_argument("--odd", action="store_true")
    args = ap.parse_args()
    os.makedirs(LOGS, exist_ok=True)
    name = os.path.splitext(os.path.basename(args.rom))[0]
    shot = os.path.join(LOGS, f"{name}-{args.tv.lower()}.png")
    try:
        reasons, _, _ = emu_check.picture(os.path.abspath(args.rom), args.tv, 60, shot)
    except emu_check.EmulatorError as e:
        print(f"bitmap_check: {e}", file=sys.stderr)
        return 1
    rows, half = bmpcode.ROWS[args.tv], int(args.odd)
    pixels = bmpcode.test_image(rows)
    pairs = bmpcode.test_colours(rows)
    lines = lines_of(pixels, [(a, b, a, b) for a, b in pairs], args.tv, half, True)
    drawn = bmpcode.segment_start(rows, half, 2)
    lines[drawn:] = [[None] * bmpcode.WIDTH] * (rows - drawn)
    bad = wrong(shot, args.tv, lines, 0)
    if bad:
        reasons.append(f"picture: {bad} pixels wrong")
    print(f"{name} ({args.tv}): rows 0-{drawn - 1} drawn, {bad} pixels wrong; "
          + ("FAIL: " + "; ".join(reasons) if reasons else "PASS"))
    return 3 if reasons else 0


if __name__ == "__main__":
    sys.exit(main())
