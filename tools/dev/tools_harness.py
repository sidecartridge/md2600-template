#!/usr/bin/env python3
"""Exercise every tools/dev command against the running firmware and say,
check by check, whether it behaves.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/tools_harness.py at commit e8574f6. Changed: this firmware's app
name (rp) and boot banner.

Needs the Debug Probe and, for a debug build, `tools/dev/console.py watch`
running: it reads the console log, never the UART. The console need not be
on. The RP is reset on the way. From sidecartos's tools_harness.py.

    python3 tools/dev/tools_harness.py                 # against what runs
    python3 tools/dev/tools_harness.py --flash debug   # flash a build first

Exits 0 when every check passes; writes tools/dev/logs/tools-harness-<time>.json.
"""

import argparse
import re
import sys
import time

from harnesslib import (LogCursor, check, flash, read_symbols, report,
                        running_build, skip, swd, swdpy)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--flash", choices=("release", "debug"),
                    help="flash this build type first")
    ap.add_argument("--no-console", action="store_true",
                    help="skip the console checks (the probe's UART is not "
                    "wired)")
    args = ap.parse_args()
    if args.flash and not flash(args.flash):
        return report("tools-harness")

    app, kind, build_id = running_build()
    if not check("board: the firmware runs and is identified",
                 app == "rp", f"{app} {kind}, build {build_id}"):
        return report("tools-harness")
    elf = swd.running_elf(None)
    rc, out = swdpy("build-id")
    check("build-id: matches the cached ELF", rc == 0,
          " / ".join(out.strip().splitlines()))
    rc, out = swdpy("verify", elf)
    check("verify: the flash matches the ELF", rc == 0)

    cursor = LogCursor()
    rc, _ = swdpy("reset")
    check("reset", rc == 0)
    rc, out = swdpy("running", elf)
    check("running: the ELF after the reset", rc == 0, out.strip())
    if kind != "debug":
        skip("the console shows the boot banner", "release builds are silent")
    elif args.no_console:
        skip("the console shows the boot banner", "--no-console")
    else:
        banner = cursor.wait(r"Multi-device 2600 template\. .*Build " + re.escape(build_id),
                             10)
        check("the console shows the boot banner with the build ID",
              banner is not None, "" if banner else "is console.py watch running?")

    first = read_symbols(elf, "vcsromHeartbeat").get("vcsromHeartbeat")
    time.sleep(0.5)
    rc, out = swdpy("word", "vcsromHeartbeat")
    m = re.search(r"\((\d+)\)", out)
    second = int(m.group(1)) if m else None
    check("word: the heartbeat moves", rc == 0 and first is not None
          and second is not None and second != first, f"{first} -> {second}")

    for name, args_, expect in (
            ("clock", ("clock",), r"clk_sys: \d"),
            ("heap", ("heap",), r"heap |does not link malloc"),
            ("crash", ("crash",), r"last reset: the watchdog, forced"),
            # Lists the running state machines; none yet in this firmware.
            ("pio", ("pio",), r"")):
        rc, out = swdpy(*args_)
        check(name, rc == 0 and re.search(expect, out) is not None,
              out.strip().splitlines()[0] if out.strip() else "")

    rc, out = swdpy("postmortem", timeout=120)
    check("postmortem: backtraces, then both cores released",
          rc == 0 and "=== backtraces" in out and "both cores released" in out)
    rc, out = swdpy("board")
    check("both cores run after the postmortem",
          rc == 0 and "rp2350.cm0 running, rp2350.cm1 running" in out)
    return report("tools-harness", {"build": build_id})


if __name__ == "__main__":
    sys.exit(main())
