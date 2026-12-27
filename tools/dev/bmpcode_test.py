#!/usr/bin/env python3
"""bmpcode_test — the RP's bitmap code generator (rp/src/bmpcode.c, with
txtgen.c's kernels), compiled for the host, against
target/atari2600/bmpcode.py's: the same image must give the same segments,
byte for byte, in both frame variants, finished or not, in segments of 24
rows (the bitmap streaming ROM's) and of 16 (the game ROM's).

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/bmpcode_test.py at commit 40a5401, unchanged.

    python3 tools/dev/bmpcode_test.py [--images N]

Needs a host C compiler (`cc`). Exits 0 when every segment agrees. Standard
library only.
"""

import argparse
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
RP = os.path.join(REPO, "rp", "src")
sys.path.insert(0, os.path.join(REPO, "target", "atari2600"))
import bmpcode  # noqa: E402

# Reads: rows parity, then the image in hex (one row a line), then each
# row's two colours in hex; prints each segment in hex, then segment 1
# finished.
DRIVER = r"""
#include <stdio.h>
#include <stdlib.h>
#include "bmpcode.h"
static uint8_t pixels[256 * BMPCODE_ROW_BYTES];
static uint8_t colours[256 * TXTGEN_LINE_COLOURS];
static uint8_t out[4096];
static void show(size_t n) {
  for (size_t i = 0; i < n; i++) printf("%02X", out[i]);
  printf("\n");
}
static int readHex(uint8_t* to, int count) {
  for (int i = 0; i < count; i++) {
    unsigned v;
    if (scanf("%2x", &v) != 1) return 0;
    to[i] = (uint8_t)v;
  }
  return 1;
}
int main(void) {
  int rows, parity, segRows;
  if (scanf("%d %d %d", &rows, &parity, &segRows) != 3) return 2;
  if (!readHex(pixels, rows * BMPCODE_ROW_BYTES)) return 2;
  if (!readHex(colours, rows * TXTGEN_LINE_COLOURS)) return 2;
  const BmpcodeFrame frame = {pixels, rows, (unsigned)parity, colours,
                              segRows};
  const int n = bmpcode_segments(&frame);
  for (int k = 0; k < n; k++) {
    show(bmpcode_segment(out, sizeof(out), &frame, k,
                         (uint16_t)(k % 2 ? 0xF000 : 0xF700), false));
  }
  show(bmpcode_segment(out, sizeof(out), &frame, 1, 0xFF00, true));
  return 0;
}
"""


def python_side(pixels, parity, colours, seg_rows):
    n = bmpcode.segments(len(pixels), parity, seg_rows)
    out = [bmpcode.segment(pixels, parity, k, 0xF000 if k % 2 else 0xF700,
                           colours=colours, seg_rows=seg_rows)
           for k in range(n)]
    out.append(bmpcode.segment(pixels, parity, 1, 0xFF00, finish=True,
                               colours=colours, seg_rows=seg_rows))
    return ["".join(f"{b:02X}" for b in code) for code in out]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--images", type=int, default=20)
    args = ap.parse_args()
    cc = shutil.which("cc")
    if not cc:
        sys.exit("bmpcode_test: no host C compiler (cc)")
    rng = random.Random(2600)
    cases = [(bmpcode.test_image(rows), rows) for rows in (192, 190)]
    for _ in range(args.images):
        rows = rng.choice((192, 190, 50, 26))
        cases.append(([bytes(rng.randrange(256)
                             for _ in range(bmpcode.ROW_BYTES))
                       for _ in range(rows)], rows))
    # One lit pixel in every column: a bit out of place shows at once.
    cases.append(([bytes(0x80 >> (c % 8) if c // 8 == b else 0
                         for b in range(bmpcode.ROW_BYTES))
                   for c in range(bmpcode.WIDTH)] * 2, 2 * bmpcode.WIDTH - 64))
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "bmpcode")
        src = os.path.join(tmp, "driver.c")
        with open(src, "w") as f:
            f.write(DRIVER)
        # gnu11, the board's build's: txtgen.c calls strnlen(), which is POSIX
        # and glibc does not declare with c11.
        subprocess.run([cc, "-std=gnu11", "-O1", "-Wall", "-Werror",
                        "-I" + os.path.join(RP, "include"), src,
                        os.path.join(RP, "bmpcode.c"),
                        os.path.join(RP, "txtgen.c"),
                        os.path.join(RP, "fbconv.c"), "-o", exe], check=True)
        failed = segments = 0
        # The bitmap streaming ROM's segments and the game ROM's.
        for pixels, rows in cases:
            pixels = pixels[:rows]
            for parity, seg_rows in ((0, 24), (1, 24), (0, 16), (1, 16)):
                colours = [(rng.randrange(256), rng.randrange(256))
                           for _ in range(rows)]
                text = "\n".join([f"{rows} {parity} {seg_rows}"]
                                 + [p.hex() for p in pixels]
                                 + [bytes(c).hex() for c in colours]) + "\n"
                got = subprocess.run([exe], input=text, capture_output=True,
                                     text=True, check=True).stdout.split()
                want = python_side(pixels, parity, colours, seg_rows)
                segments += len(want)
                if got != want:
                    failed += 1
                    bad = next(i for i, (g, w) in enumerate(zip(got, want))
                               if g != w) if len(got) == len(want) else -1
                    print(f"FAIL: {rows} rows, parity {parity}, segments of "
                          f"{seg_rows} rows: segment {bad} differs "
                          f"({len(got)} against {len(want)})")
    print(f"{len(cases) * 4} images, {segments} segments: "
          + ("the C and the Python agree" if not failed
             else f"{failed} differ"))
    return int(bool(failed))


if __name__ == "__main__":
    sys.exit(main())
