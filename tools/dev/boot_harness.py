#!/usr/bin/env python3
"""Boot the firmware N times in a row and check every boot: it runs the
build that was flashed, its heartbeat moves, and, once the firmware records
it (`vcsromReadyUs`), how long after reset the ROM reached the bus.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/boot_harness.py at commit e8574f6. Changed: this firmware's app
name (rp) and boot banner.

Watchdog-style resets: the crystal startup that only a cold start goes
through is not part of the figures, and a board kept powered by USB or the
probe hides the race with the console's first fetch. Release and debug
builds both work; with a debug build and `console.py watch` running, every
boot's banner is checked too. From sidecartos's boot_harness.py.

    python3 tools/dev/boot_harness.py --boots 20
    python3 tools/dev/boot_harness.py --boots 20 --flash release

Exits 0 when every boot passes; writes tools/dev/logs/boot-harness-<time>.json.
"""

import argparse
import re
import statistics
import sys
import time

from harnesslib import (LogCursor, check, flash, read_symbols, report,
                        running_build, swd, swdpy)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--boots", type=int, default=10)
    ap.add_argument("--flash", choices=("release", "debug"),
                    help="flash this build type first")
    ap.add_argument("--no-console", action="store_true",
                    help="do not check the banner (the probe's UART is not "
                    "wired)")
    args = ap.parse_args()
    if args.flash and not flash(args.flash):
        return report("boot-harness")

    app, kind, build_id = running_build()
    if not check("the firmware runs", app == "rp",
                 f"{app} {kind}, build {build_id}"):
        return report("boot-harness")
    elf = swd.running_elf(None)
    banner = kind == "debug" and not args.no_console
    ready = []
    for boot in range(1, args.boots + 1):
        cursor = LogCursor()
        rc, _ = swdpy("reset")
        rc, _ = swdpy("running", elf)
        ok = rc == 0
        if banner:
            ok &= cursor.wait(r"Multi-device 2600 template\. .*Build " + re.escape(build_id),
                              10) is not None
        # The main loop starts once the firmware has looked for the
        # console's first addresses: up to 2 s when there is no console.
        before = read_symbols(elf, "vcsromHeartbeat", "vcsromReadyUs")
        deadline = time.monotonic() + 3.0
        moving = False
        while not moving and time.monotonic() < deadline:
            time.sleep(0.2)
            after = read_symbols(elf, "vcsromHeartbeat")
            moving = (after.get("vcsromHeartbeat")
                      != before.get("vcsromHeartbeat"))
        ok &= moving
        detail = ""
        if "vcsromReadyUs" in before:
            ready.append(before["vcsromReadyUs"])
            detail = f"ready {before['vcsromReadyUs']} us"
        check(f"boot {boot}: running, heartbeat moving"
              + (", banner" if banner else ""), ok, detail)
    extra = {"build": build_id, "ready_us": ready}
    if ready:
        print(f"\nROM on the bus after reset: min {min(ready)} us, median "
              f"{statistics.median(ready)} us, max {max(ready)} us over "
              f"{len(ready)} boots")
    return report("boot-harness", extra)


if __name__ == "__main__":
    sys.exit(main())
