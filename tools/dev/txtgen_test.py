#!/usr/bin/env python3
"""txtgen_test — the RP's text page generator (rp/src/txtgen.c), compiled
for the host, against target/atari2600/txttool.py's: for each kernel (32 and
12 columns) and frame variant, the same page and the same setup block. Also:
a page too big for its area gives 0, and so does an unknown kernel.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/txtgen_test.py at commit 40a5401, unchanged.

    python3 tools/dev/txtgen_test.py

Needs a host C compiler (`cc`). Exits 0 when they agree. Standard library
only.
"""

import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "target", "atari2600"))
import txttool  # noqa: E402

# Lines of 32 columns that do not fit a bank's area in the banked text ROM:
# one more than its fullest bank holds.
OVER_LINES = max(txttool.BANK_LINES) + 1

# argv: COLUMNS PARITY [small | BANK | over]. Prints the page and the setup
# block as hex, one a line, or 0 for either that failed.
DRIVER = r"""
#include <stdio.h>
#include <stdlib.h>
#include "txtgen.h"
#include "txt_layout.h"
static void hex(const uint8_t* b, size_t n) {
  if (n == 0) { printf("0\n"); return; }
  for (size_t i = 0; i < n; i++) printf("%%02X", b[i]);
  printf("\n");
}
int main(int argc, char** argv) {
  static uint8_t page[TXT_CODE_END_OFFSET - TXT_CODE_OFFSET];
  uint8_t setup[TXTGEN_SETUP_BYTES];
  int columns = atoi(argv[1]);
  unsigned parity = (unsigned)atoi(argv[2]);
  /* a 4th arg: "small" (a page too big for its area), a bank of the banked
     text ROM (1 on), or "over" (a bank's area asked for a line too many) */
  int over = argc > 3 && argv[3][0] == 'o';
  int bank = argc > 3 && argv[3][0] != 's' && !over ? atoi(argv[3]) : 0;
  size_t cap = argc > 3 && argv[3][0] == 's' ? 100 : sizeof(page);
  const char* lines32[%(n32)d] = { %(lines32)s };
  const char* lines12[%(n12)d] = { %(lines12)s };
  const char* banked32[%(nb)d] = { %(banked32)s };
  const char* banked12[%(nb)d] = { %(banked12)s };
  if (bank || over) {
    /* a page of the banked text ROM: its area ends lower than the others' */
    const int bankLines[%(nbanks)d] = { %(banklines)s };
    int first = 0;
    for (int b = 1; b < bank; b++) first += bankLines[b - 1];
    int count = over ? %(overlines)d : bankLines[bank - 1];
    int next = bank < %(nbanks)d ? bank + 1 : 0;
    TxtgenShape shape = {columns, parity, 0x%(colour)02X, TXT_GAP_LINES,
                         count * %(linescan)d,
                         (uint16_t)(0x%(tramp)04X + %(trampsize)d * next)};
    hex(page, txtgen_page(page, %(bankcap)d,
                          (columns == 12 ? banked12 : banked32) + first,
                          count, &shape));
    hex(setup, txtgen_setup(setup, columns, parity));
    return 0;
  }
  TxtgenShape shape = {columns, parity, 0x%(colour)02X, TXT_GAP_LINES,
                       TXT_SCANLINES, TXT_DONE_ADDR};
  hex(page, txtgen_page(page, cap, columns == 12 ? lines12 : lines32,
                        columns == 12 ? %(n12)d : %(n32)d, &shape));
  hex(setup, txtgen_setup(setup, columns, parity));
  return 0;
}
"""


def c_strings(lines: list[str]) -> str:
    return ", ".join('"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
                     for s in lines)


def main() -> int:
    cc = shutil.which("cc")
    if not cc:
        sys.exit("txtgen_test: no host C compiler (cc)")
    with tempfile.TemporaryDirectory() as tmp:
        driver = os.path.join(tmp, "driver.c")
        exe = os.path.join(tmp, "txtgen")
        with open(driver, "w") as f:
            f.write(DRIVER % {"n32": len(txttool.SAMPLE[32]),
                              "lines32": c_strings(txttool.SAMPLE[32]),
                              "n12": len(txttool.SAMPLE[12]),
                              "lines12": c_strings(txttool.SAMPLE[12]),
                              "nb": len(txttool.SAMPLE_BANKED[32]),
                              "banked32": c_strings(txttool.SAMPLE_BANKED[32]),
                              "banked12": c_strings(txttool.SAMPLE_BANKED[12]),
                              "banklines": ", ".join(map(str,
                                                         txttool.BANK_LINES)),
                              "nbanks": len(txttool.BANK_LINES),
                              "bankcap": txttool.BANK_PAGE_END
                              - txttool.TEXT_CODE,
                              "overlines": OVER_LINES,
                              "linescan": txttool.LINE_SCANLINES,
                              "tramp": txttool.TRAMP_BASE,
                              "trampsize": txttool.TRAMP_SIZE,
                              "colour": txttool.TEXT_COLOUR})
        # gnu11, the board's build's: txtgen.c calls strnlen(), which is POSIX
        # and glibc does not declare with c11.
        subprocess.run([cc, "-std=gnu11", "-Wall", "-Werror", "-O2",
                        "-I", os.path.join(REPO, "rp", "src", "include"),
                        driver, os.path.join(REPO, "rp", "src", "txtgen.c"),
                        os.path.join(REPO, "rp", "src", "fbconv.c"),
                        "-o", exe], check=True)

        def run(*argv: str) -> list[str]:
            return subprocess.run([exe, *argv], capture_output=True, text=True,
                                  check=True).stdout.split()

        bad = 0
        for cols in txttool.KERNELS:
            for parity in (0, 1):
                page, setup = run(str(cols), str(parity))
                want_page = "".join(f"{b:02X}" for b in txttool.generate(
                    txttool.SAMPLE[cols], parity, cols))
                want_setup = "".join(f"{b:02X}"
                                     for b in txttool.setup(cols, parity))
                same = page == want_page and setup == want_setup
                print(f"{cols} columns, parity {parity}: C {len(page) // 2} "
                      f"bytes, Python {len(want_page) // 2}; setup {setup}: "
                      f"{'same' if same else 'DIFFER'}")
                if page != want_page:
                    first = next((i for i in range(min(len(page),
                                                       len(want_page)))
                                  if page[i] != want_page[i]),
                                 min(len(page), len(want_page))) // 2
                    print(f"  the page: first difference at byte {first}")
                bad += not same
        for cols in txttool.KERNELS:
            for parity in (0, 1):
                for bank in range(1, len(txttool.BANK_LINES) + 1):
                    page, _ = run(str(cols), str(parity), str(bank))
                    want = "".join(f"{b:02X}" for b in txttool.bank_page(
                        txttool.SAMPLE_BANKED[cols], parity, cols, bank))
                    same = page == want
                    print(f"banked, {cols} columns, parity {parity}, bank "
                          f"{bank}: C {len(page) // 2} bytes, Python "
                          f"{len(want) // 2}: {'same' if same else 'DIFFER'}")
                    bad += not same
        small = run("32", "0", "small")[0]
        unknown = run("36", "0")
        print(f"a page too big for its area: {small}; an unknown kernel: "
              f"{' '.join(unknown)}")
        bad += small != "0" or unknown != ["0", "0"]
        # A bank's area holds its lines and not OVER_LINES of 32 columns:
        # both generators refuse them.
        over = run("32", "0", "over")[0]
        try:
            txttool.generate(txttool.SAMPLE_BANKED[32][:OVER_LINES], 0, 32,
                             OVER_LINES, txttool.tramp(0),
                             txttool.BANK_PAGE_END)
            refused = False
        except SystemExit:
            refused = True
        print(f"{OVER_LINES} lines of 32 columns in a bank's area: C {over}, "
              f"Python {'refuses' if refused else 'TAKES THEM'}")
        bad += over != "0" or not refused
    if bad:
        print("FAIL")
        return 3
    print("PASS: the C and Python generators agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
