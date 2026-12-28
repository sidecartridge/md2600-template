#!/usr/bin/env python3
"""sample_check: the framebuffer with samples plays one on every line, traced on
emuMD2600's Stella.

    sample_check.py [--tv PAL|NTSC] [--frames N] ROM      ROM.sym beside it

Every write to AUDV0 (the trace of $19: the ones through its mirrors are
CLEAN_START's) must come 76 cycles after the one before, the length of a line, and
have the image's sample for its line, in sampletool.py's order, frame after
frame. There is no board here, so MARK_SAMPLES stays 0 and every frame is the same.

Exit 0 when they do, 3 when not, 1 when the emulator cannot be run. After
vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/sound_check.py at commit 40a5401, which checks the samples and not the
cycles between them.
"""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "target", "atari2600"))
import emu_check  # noqa: E402
import sampletool  # noqa: E402

AUDV0 = 0x19
LINE_CYCLES = 76


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("rom")
    ap.add_argument("--tv", default="PAL", choices=sorted(emu_check.LINES))
    ap.add_argument("--frames", type=int, default=270,
                    help="past 256, where the frame counter carries")
    args = ap.parse_args()
    at = sampletool.symbols(os.path.splitext(args.rom)[0] + ".sym")
    with open(args.rom, "rb") as f:
        image = f.read()
    lines = emu_check.LINES[args.tv]
    frame = [image[offset] for offset in sampletool.order(at)]
    problems = []
    if len(frame) != lines:
        problems.append(f"samples: {len(frame)} a frame, not {lines}")
    try:
        trace = emu_check.run(args.rom, args.tv, args.frames, trace_at=f"{AUDV0:X}").trace
    except emu_check.EmulatorError as e:
        print(f"sample_check: {e}", file=sys.stderr)
        return 1
    stores = [a for a in trace if a.kind == "write" and a.addr == AUDV0]
    # The program starts with overscan: the end of a frame of samples.
    first = lines - at["SAMPLES_IN_BLANK"]
    for before, store in zip(stores, stores[1:]):
        gap = store.cycle - before.cycle
        if gap != LINE_CYCLES:
            problems.append(f"cycles: {gap} between two samples, at line {store.line} of "
                            f"frame {store.frame}, not {LINE_CYCLES}")
            break
    if not problems and len(stores) < (args.frames - 1) * lines:
        problems.append(f"stores: {len(stores)} in {args.frames} frames")
    for i, store in enumerate(stores, first):
        if store.value != frame[i % len(frame)]:
            problems.append(f"values: ${store.value:02X} at line {store.line} of frame "
                            f"{store.frame}, not ${frame[i % len(frame)]:02X}")
            break
    print(f"{os.path.basename(args.rom)} ({args.tv}): {len(stores)} samples, {lines} a frame, "
          f"at clock {stores[-1].clock if stores else '-'} of the line; "
          f"{len(set(frame))} values")
    if problems:
        print("FAIL: " + "; ".join(problems))
        return 3
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
