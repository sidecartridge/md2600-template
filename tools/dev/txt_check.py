#!/usr/bin/env python3
"""txt_check — run a ROM on Stella, unattended, and compare its picture with
a reference screenshot, pixel for pixel: for the text ROM, whose interleaved
glyphs are checked against a picture Diego approved on the TV.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/txt_check.py at commit fb74bc6, unchanged.

    python3 tools/dev/txt_check.py ROM REF.png [--tv PAL|NTSC] [--frames N]
    python3 tools/dev/txt_check.py ROM REF.png --update     (write REF.png)
    python3 tools/dev/txt_check.py ROM --glyphs 12          (decode the text)

As fb_check.py: a plain 4K cartridge, the standard's line count on the last
frame and no longer frame, the ROM's frame counter ($82-$83) equal to the
emulator's frame; then the screenshot against REF.png, every pixel. With
--glyphs 12 instead (the 12-column kernel, which draws every pixel every
frame): the screenshot decoded back into the text area's 160 pixels a
scanline and compared with txttool.py's sample text rendered from the font,
48 pixels wide wherever it starts (reported); no reference picture, so a
kernel cannot be approved by its own screenshot. Exits 0 on PASS, 3 on FAIL,
1 when the emulator cannot be run. Standard library only.
"""

import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LOGS = os.path.join(HERE, "logs")
sys.path.insert(0, HERE)
import emu_check  # noqa: E402
from fb_check import DARK, read_png  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)),
                                "target", "atari2600"))
import txttool  # noqa: E402

LINES = {"PAL": 312, "NTSC": 262}
TIA_WIDTH = 160
BLOCK = 48       # the 12-column kernel's width in pixels


def expected12(banked: bool = False) -> list[list[int]]:
    """txttool.py's 12-column sample, one 48-pixel row a scanline of the
    page (TEXT_SCANLINES of them; the banked ROM's 12 lines with banked)."""
    lines = (txttool.SAMPLE_BANKED[12] if banked else
             txttool.SAMPLE[12][:txttool.TEXT_LINES])
    scanlines = len(lines) * txttool.LINE_SCANLINES
    rows = []
    for line in lines:
        text = (line + " " * 12)[:12]
        rows.append([0] * BLOCK)                              # colour line
        for r in range(txttool.txtfont.CHAR_HEIGHT):
            rows.append([(txttool.glyph_row(ch, r) >> (3 - b)) & 1
                         for ch in text for b in range(4)])
        rows += [[0] * BLOCK for _ in range(1 + txttool.GAP_LINES)]
    rows += [[0] * BLOCK for _ in range(scanlines - len(rows))]
    return rows


def check_glyphs(shot: str, banked: bool = False) -> tuple[str, int]:
    """Decode the screenshot's text area (one row of pixels a scanline) and
    compare it with expected12(). Returns a summary and the number of wrong
    pixels."""
    width, height, png = read_png(shot)
    want = expected12(banked)
    px_per_col = width / TIA_WIDTH

    def lit(x: int, y: int) -> bool:
        return max(png[y][3 * x:3 * x + 3]) >= DARK

    ys = [y for y in range(height) if any(lit(x, y) for x in range(width))]
    xs = [x for x in range(width) if any(lit(x, y) for y in ys)]
    if not ys:
        return "nothing lit on the screen", TIA_WIDTH * len(want)
    first_row = next(s for s, r in enumerate(want) if any(r))
    first_bit = min(r.index(1) for r in want if any(r))
    x0_guess = int(xs[0] / px_per_col) - first_bit
    # The page's first scanline, from the first one lit.
    start = ys[0] - first_row
    got = [[int(lit(min(width - 1, int((x + 0.5) * px_per_col)),
                    min(height - 1, max(0, start + s))))
            for x in range(TIA_WIDTH)] for s in range(len(want))]
    best = None
    for x0 in range(x0_guess - 2, x0_guess + 3):
        wrong = sum(g != (w[x - x0] if 0 <= x - x0 < BLOCK else 0)
                    for gr, w in zip(got, want) for x, g in enumerate(gr))
        if best is None or wrong < best[0]:
            best = (wrong, x0)
    wrong, x0 = best
    return (f"text {len(want)} scanlines x {TIA_WIDTH} pixels, the 48 from "
            f"pixel {x0}, the page from line {start} of the picture: {wrong} "
            f"pixels wrong"), wrong


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("rom")
    ap.add_argument("ref", nargs="?")
    ap.add_argument("--glyphs", type=int, choices=[12],
                    help="decode the text of this kernel instead of comparing "
                    "with a reference picture")
    ap.add_argument("--banked", action="store_true",
                    help="the banked text ROM (src/txtbank.asm): an F4 "
                    "cartridge, 12 lines")
    ap.add_argument("--tv", choices=sorted(LINES), default="PAL")
    ap.add_argument("--frames", type=int, default=60)
    ap.add_argument("--update", action="store_true",
                    help="write the screenshot as the reference")
    args = ap.parse_args()
    if bool(args.ref) == bool(args.glyphs):
        ap.error("give a reference picture or --glyphs, one of them")
    rom = os.path.abspath(args.rom)
    os.makedirs(LOGS, exist_ok=True)
    shot = os.path.join(LOGS, os.path.splitext(os.path.basename(rom))[0]
                        + f"-{args.tv.lower()}.png")
    try:
        reasons, frames, lines = emu_check.picture(
            rom, args.tv, args.frames, shot,
            cart="F4" if args.banked else "4K")
    except emu_check.EmulatorError as e:
        print(f"txt_check: {e}", file=sys.stderr)
        return 1
    if not os.path.exists(shot):
        pass  # picture() said so
    elif args.glyphs:
        summary, wrong = check_glyphs(shot, args.banked)
        print(summary)
        if wrong:
            reasons.append(f"text: {wrong} pixels wrong")
    elif args.update:
        shutil.copyfile(shot, args.ref)
        print(f"wrote the reference {os.path.relpath(args.ref)}")
    else:
        w1, h1, got = read_png(shot)
        w2, h2, want = read_png(args.ref)
        if (w1, h1) != (w2, h2):
            reasons.append(f"picture: {w1}x{h1}, the reference {w2}x{h2}")
        else:
            wrong = sum(a != b for ra, rb in zip(got, want)
                        for a, b in zip(ra[0::3], rb[0::3]))
            wrong += sum(ra[1::3] != rb[1::3] or ra[2::3] != rb[2::3]
                         for ra, rb in zip(got, want))
            if wrong:
                reasons.append(f"picture: differs from the reference "
                               f"({wrong} differences)")
    print(f"{os.path.basename(rom)} ({args.tv}): frame {args.frames}, counter "
          f"{frames}, {lines} lines; screenshot {os.path.relpath(shot)}")
    if reasons:
        print("FAIL: " + "; ".join(reasons))
        return 3
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
