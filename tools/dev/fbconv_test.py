#!/usr/bin/env python3
"""fbconv_test — the RP's playfield conversion (rp/src/fbconv.c), compiled
for the host, against target/atari2600/fbtool.py's: the same 40-pixel rows
must give the same six bytes.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/fbconv_test.py at commit 644535f, unchanged.

    python3 tools/dev/fbconv_test.py [--rows N]

Needs a host C compiler (`cc`). Exits 0 when every row agrees. Standard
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
sys.path.insert(0, os.path.join(REPO, "target", "atari2600"))
import fbtool  # noqa: E402

DRIVER = r"""
#include <stdio.h>
#include "fbconv.h"
int main(void) {
  uint8_t px[FBCONV_WIDTH], pf[FBCONV_PF_BYTES];
  int c, i = 0;
  while ((c = getchar()) != EOF) {
    if (c == '\n') {
      if (i != FBCONV_WIDTH) return 2;
      fbconv_rowToPf(px, pf);
      for (int k = 0; k < FBCONV_PF_BYTES; k++) printf("%02X", pf[k]);
      printf("\n");
      i = 0;
    } else if (i < FBCONV_WIDTH) {
      px[i++] = (uint8_t)(c == '1');
    }
  }
  return 0;
}
"""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--rows", type=int, default=5000)
    args = ap.parse_args()
    cc = shutil.which("cc")
    if not cc:
        sys.exit("fbconv_test: no host C compiler (cc)")
    rng = random.Random(2600)
    rows = [[rng.randint(0, 1) for _ in range(fbtool.WIDTH)]
            for _ in range(args.rows)]
    # Every single pixel alone, too: a bit in the wrong place shows at once.
    for x in range(fbtool.WIDTH):
        rows.append([int(i == x) for i in range(fbtool.WIDTH)])
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "fbconv")
        driver = os.path.join(tmp, "driver.c")
        with open(driver, "w") as f:
            f.write(DRIVER)
        subprocess.run([cc, "-std=c11", "-Wall", "-Werror", "-O2",
                        "-I", os.path.join(REPO, "rp", "src", "include"),
                        driver, os.path.join(REPO, "rp", "src", "fbconv.c"),
                        "-o", exe], check=True)
        stdin = "".join("".join(map(str, r)) + "\n" for r in rows)
        out = subprocess.run([exe], input=stdin, capture_output=True,
                             text=True, check=True).stdout.split()
    bad = 0
    for row, got in zip(rows, out):
        want = "".join(f"{b:02X}" for b in fbtool.row_to_pf(row))
        if got != want:
            if bad < 5:
                print(f"row {''.join(map(str, row))}: C {got}, Python {want}")
            bad += 1
    if bad or len(out) != len(rows):
        print(f"FAIL: {bad} of {len(rows)} rows differ")
        return 3
    print(f"PASS: {len(rows)} rows, the C and Python conversions agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
