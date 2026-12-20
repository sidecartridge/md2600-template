#!/usr/bin/env python3
"""boottrace — where the time before serving goes, and how the crystal starts.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/boottrace.py at commit 154da13, unchanged.

    boottrace.py ELF [--samples]

A firmware built with VCSROM_BOOT_TRACE=1 or 2 (tools/dev/flash.sh with the
variable in the environment; its build ID says +boottrace or +boottrace2)
stamps TIMER0 at each step of the SDK's clock setup and samples the crystal
with the frequency counter while it starts (rp/src/boottrace.c, its modes in
rp/src/include/boottrace.h). This reads the record over SWD (no halt) and
prints:

- whether the boot was a power-on (WATCHDOG REASON 0) or a watchdog-style
  reset, and the clocks as the setup found them;
- each step's time from the SDK's early resets, then main() and serving, in
  microseconds: TIMER0 counts clk_ref / 12, the ring oscillator through
  clk_ref's divider until clk_ref moves to the crystal (converted with the
  trace's calibration, the crystal against it), then the crystal; a step not
  reached (a boot stuck in its clock setup) shows as such;
- the crystal's samples, condensed (--samples: every one): the first that
  sees it oscillate, and from when it stays within 1 % of 12 MHz; the wait
  beyond the counted cycles; in mode 2, for each startup count (the board's
  multiplier, 1 to 6) when it would have expired and the crystal then,
  predicted by summing the edges the samples saw;
- the system PLL's lock now (LOCK_N: it lost its lock since the boot).
"""

import argparse
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRATCH_NAME = "boottrace.bin"

MAGIC = 0xB0071ACE
STEPS = ["early resets", "clock setup", "crystal enabled", "crystal stable",
         "(the trace's samples)", "system PLL locked", "USB PLL locked",
         "clk_ref on the crystal", "clk_sys on the PLL", "clocks done"]
STEP_ENABLED = 2
STEP_STABLE = 3
STEP_CLK_REF = 7
SAMPLES = 640
SAMPLE_ARRAYS = 3
HEAD_WORDS = 10
TAIL_WORDS = 9
LATE_WORDS = 10  # what the bootrom left, the copy's stamp, the entry's
WIDTHS = ["single", "dual", "quad", "?"]
TICK_CYCLES = 12
XOSC_KHZ = 12000
SETTLED_KHZ = 120  # within 1 % of 12 MHz
PLL_SYS_CS = 0x40050000
PLL_LOCK = 1 << 31
PLL_LOCK_N = 1 << 30

FC_BITS = [(28, "DIED"), (24, "FAST"), (20, "SLOW"), (16, "FAIL"),
           (12, "WAITING"), (8, "RUNNING"), (4, "DONE"), (0, "PASS")]
FC_DONE = 1 << 4
FC_DIED = 1 << 28
XOSC_STABLE = 1 << 31
XOSC_ENABLED = 1 << 12
CLK_REF_SOURCES = ["ROSC", "aux", "XOSC", "LPOSC"]
CLK_SYS_SOURCES = ["clk_ref", "aux"]


def symbol(elf: str, name: str) -> int:
    out = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True,
                         text=True, check=True).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == name:
            return int(parts[0], 16)
    sys.exit(f"{elf}: no {name} (built without VCSROM_BOOT_TRACE?)")


def read_words(address: int, count: int) -> list[int]:
    out = REPO / "tools" / "dev" / "logs"  # gitignored
    out.mkdir(parents=True, exist_ok=True)
    path = out / SCRATCH_NAME
    subprocess.run([sys.executable, str(REPO / "tools" / "dev" / "swd.py"),
                    "read", hex(address), str(4 * count), str(path)],
                   capture_output=True, check=True)
    data = path.read_bytes()
    return list(struct.unpack(f"<{count}I", data[:4 * count]))


def bits(value: int, names: list[tuple[int, str]]) -> str:
    found = [name for bit, name in names if value & (1 << bit)]
    return " ".join(found) if found else "-"


def selected(value: int, names: list[str]) -> str:
    found = [name for i, name in enumerate(names) if value & (1 << i)]
    return "+".join(found) if found else f"0x{value:x}"


def fc_khz(result: int) -> float:
    return (result >> 5) + (result & 0x1F) / 32


def qmi(timing: int, rfmt: int, rcmd: int) -> str:
    """QMI window 0's read: the command, the widths, the dummy cycles, the
    clock divider (clk_sys / CLKDIV)."""
    clkdiv = timing & 0xFF or 256
    prefix = WIDTHS[rfmt & 3]
    addr = WIDTHS[(rfmt >> 2) & 3]
    data = WIDTHS[(rfmt >> 8) & 3]
    dummy = ((rfmt >> 16) & 7) * 4
    suffix = f", suffix 0x{(rcmd >> 8) & 0xFF:02x}" if (rfmt >> 14) & 3 else ""
    return (f"command 0x{rcmd & 0xFF:02x} ({prefix}), address {addr}, data "
            f"{data}, {dummy} dummy bits{suffix}, CLKDIV {clkdiv}"
            f"{' DTR' if rfmt & (1 << 28) else ''} (TIMING 0x{timing:08x})")


def in_band(khz: float) -> bool:
    return abs(khz - XOSC_KHZ) <= SETTLED_KHZ


def show_samples(samples: list[tuple[float, float, int]], interval: int,
                 ref_khz: int, every: bool) -> None:
    """The samples, condensed unless `every`; then when the crystal was
    first seen, and from when it stays within 1 % of 12 MHz."""
    print(f"crystal samples: {len(samples)} (FC0 interval {interval}, against "
          f"clk_ref taken as {ref_khz} kHz, corrected)")
    previous = None
    for i, (t, khz, status) in enumerate(samples):
        # A new line when the status changes, or the frequency moves in or
        # out of the band, or by 1 MHz outside it (FC0's own step flips the
        # last digits every few samples).
        key = (bits(status, FC_BITS), in_band(khz),
               None if in_band(khz) else round(khz / 1000))
        if every or key != previous:
            print(f"  {i:3d} {t:8.1f} us  {khz:9.1f} kHz"
                  f"  FC0 {bits(status & ~XOSC_STABLE, FC_BITS)}"
                  f"{'  STABLE' if status & XOSC_STABLE else ''}")
        previous = key
    seen = [i for i, (_, khz, status) in enumerate(samples)
            if khz > 0 and status & FC_DONE and not status & FC_DIED]
    if not seen:
        print("the crystal never seen in the samples")
        return
    first = seen[0]
    out = [i for i in seen if not in_band(samples[i][1])]
    settled = out[-1] + 1 if out else first
    print(f"first seen: {samples[first][0]:.1f} us after enabling, "
          f"{samples[first][1]:.1f} kHz")
    if settled < len(samples):
        rest = [khz for _, khz, _ in samples[settled:]]
        print(f"within 1 % of 12 MHz for good from {samples[settled][0]:.1f} "
              f"us ({len(rest)} samples, {min(rest):.1f} to {max(rest):.1f} "
              f"kHz; FC0's step here ~62 kHz)")
    else:
        print("never within 1 % of 12 MHz for good, in the samples")


def predict_counts(samples: list[tuple[float, float, int]], stable_at: float,
                   delay: int) -> None:
    """Mode 2: when each startup count (the board's multiplier, 47 x 256
    edges a unit) would have expired, summing the edges the samples saw
    from STABLE (where `delay` x 256 had been counted), and the crystal
    then. A prediction: each sample's frequency is taken for the whole time
    since the last."""
    edges = delay * 256.0
    last = stable_at
    curve = []
    for t, khz, _ in samples:
        if t <= stable_at:
            continue
        edges += khz / 1000 * (t - last)
        curve.append((t, edges, khz))
        last = t
    out = [t for t, _, khz in curve if not in_band(khz)]
    settled = out[-1] if out else stable_at
    print()
    print("each startup count, predicted from the edges seen (the multiplier: "
          "x 47 x 256 edges):")
    for multiplier in range(1, 7):
        target = multiplier * 47 * 256
        hit = next(((t, khz) for t, e, khz in curve if e >= target), None)
        if hit is None:
            print(f"  {multiplier}: beyond the samples")
            continue
        t, khz = hit
        margin = t - settled
        print(f"  {multiplier}: STABLE at {t:8.1f} us, the crystal "
              f"{khz:8.1f} kHz, {margin:+8.1f} us after it was right for good"
              f"{'' if margin > 0 else '  <- BEFORE'}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("elf")
    parser.add_argument("--samples", action="store_true",
                        help="print every crystal sample")
    args = parser.parse_args()

    words = read_words(symbol(args.elf, "vcsromBootTrace"),
                       HEAD_WORDS + len(STEPS) + 1 + SAMPLE_ARRAYS * SAMPLES
                       + TAIL_WORDS + LATE_WORDS)
    (magic, mode, _chip_reset, reason, xosc_ctrl, xosc_status, clk_ref,
     clk_sys, clk_ref_div, xosc_startup) = words[:HEAD_WORDS]
    at = HEAD_WORDS
    stamps = words[at:at + len(STEPS)]
    at += len(STEPS)
    count = min(words[at], SAMPLES)
    at += 1
    times, results, statuses = (words[at + k * SAMPLES:at + (k + 1) * SAMPLES]
                                for k in range(SAMPLE_ARRAYS))
    at += SAMPLE_ARRAYS * SAMPLES
    (calibration, ref_khz, interval, pll_cs_after, rosc_khz, xosc_khz,
     main_us, ready_us, done) = words[at:at + TAIL_WORDS]
    at += TAIL_WORDS
    (timer_first, ticks_first, timing_first, rfmt_first, rcmd_first,
     timing_main, rfmt_main, rcmd_main, copied_us,
     timer_entry) = words[at:at + LATE_WORDS]
    pll_cs = read_words(PLL_SYS_CS, 1)[0]

    if mode not in (1, 2):
        print("no trace this boot (the early stamp never ran)")
        return 1
    if magic != MAGIC:
        print("PARTIAL: the clock setup never finished this boot")

    # Early ticks: clk_ref is the ring oscillator through its divider. The
    # calibration (the crystal against clk_ref) gives its rate at the time;
    # without it, the ring oscillator measured after serving; without
    # either, a tick is taken as a microsecond.
    divider = (clk_ref_div >> 16) & 0xFF or 256
    cal_khz = fc_khz(calibration)
    if cal_khz:
        ref_early_khz = XOSC_KHZ * ref_khz / cal_khz
        basis = "the calibration"
    elif rosc_khz:
        ref_early_khz = rosc_khz / divider
        basis = "the ring oscillator after serving (6% off at boot)"
    else:
        ref_early_khz = XOSC_KHZ
        basis = "nothing: a tick taken as 1 us"
    tick_us = TICK_CYCLES * 1000 / ref_early_khz
    switch = stamps[STEP_CLK_REF] or 0xFFFFFFFF

    def us(ticks: int) -> float:
        if ticks <= switch:
            return ticks * tick_us
        return switch * tick_us + (ticks - switch)

    print(f"mode {mode}; "
          f"{'power-on' if reason == 0 else f'watchdog-style reset (reason {reason})'}")
    print(f"at the clock setup: XOSC CTRL 0x{xosc_ctrl:08x} STATUS "
          f"0x{xosc_status:08x}, clk_ref "
          f"{selected(clk_ref, CLK_REF_SOURCES)} / {divider}, clk_sys "
          f"{selected(clk_sys, CLK_SYS_SOURCES)}")
    print(f"early clk_ref {ref_early_khz:.1f} kHz by {basis}: a tick "
          f"{tick_us:.4f} us; startup counter {xosc_startup} x 256 cycles "
          f"= {xosc_startup * 256 * 1000 / XOSC_KHZ:.1f} us of the crystal")
    if done:
        print(f"after serving: ring oscillator {rosc_khz} kHz, crystal "
              f"{xosc_khz} kHz")
    print(f"the bootrom left: TIMER0 {timer_first} ticks at the SDK's first "
          f"init step (tick generator {'running' if ticks_first & 2 else 'stopped'},"
          f" CTRL 0x{ticks_first:x}); the flash read {qmi(timing_first, rfmt_first, rcmd_first)}")
    if xosc_status & XOSC_ENABLED:
        print("the crystal was already enabled at the clock setup (the boot "
              "stage 2 started it): 'crystal enabled' below is the SDK's "
              "write, not the start; STABLE counts from the stage 2")
    if timer_entry:
        print(f"the image's entry (the boot stage 2): TIMER0 {timer_entry} "
              f"ticks, so crt0 took {timer_first - timer_entry} ticks "
              f"(~{(timer_first - timer_entry) * tick_us:.0f} us) to the SDK's "
              f"first init step")
    else:
        print("the image's entry: not stamped (TIMER0 in reset there, or no "
              "boot stage 2)")
    if done:
        print(f"in main(): the flash read {qmi(timing_main, rfmt_main, rcmd_main)}")
    print()
    print("from the SDK's early resets:")
    last = 0.0
    for name, ticks in zip(STEPS, stamps):
        if not ticks:
            print(f"  {'':>9}     {name:26s} NOT REACHED")
            continue
        t = us(ticks)
        print(f"  {t:9.1f} us  {name:26s} (+{t - last:.1f})")
        last = t
    if done:
        for name, value in (("main()", main_us), ("the 4 KB copied", copied_us),
                            ("serving", ready_us)):
            t = us(value)
            print(f"  {t:9.1f} us  {name:26s} (+{t - last:.1f})")
            last = t
    else:
        print("  (main() has not finished the record yet)")

    enabled = us(stamps[STEP_ENABLED])
    samples = [(us(times[i]) - enabled,
                fc_khz(results[i]) * ref_early_khz / ref_khz, statuses[i])
               for i in range(count)]
    stable_at = us(stamps[STEP_STABLE]) - enabled if stamps[STEP_STABLE] else None
    print()
    show_samples(samples, interval, ref_khz, args.samples)
    if stable_at is not None:
        counted = xosc_startup * 256 * 1000 / XOSC_KHZ
        print(f"STABLE {stable_at:.1f} us after enabling; the counter counts "
              f"{counted:.1f} us of the crystal's cycles: "
              f"{stable_at - counted:.1f} us beyond them")
        if mode == 2:
            predict_counts(samples, stable_at, xosc_startup)
    print()
    print(f"system PLL now: {'locked' if pll_cs & PLL_LOCK else 'NOT LOCKED'}, "
          f"{'LOST ITS LOCK since the boot' if pll_cs & PLL_LOCK_N else 'never lost its lock since the boot'}"
          f" (CS 0x{pll_cs:08x}; after serving 0x{pll_cs_after:08x})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
