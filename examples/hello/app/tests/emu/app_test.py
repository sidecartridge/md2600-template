#!/usr/bin/env python3
"""The app on emuMD2600, with no board: its game played with a script in place of
the joystick, for PAL and NTSC, and the picture compared with one made without the
app. Builds with one fault each must fail.

    make emu-check

What it runs them with is common.py, which also has the checks of the parts every
app keeps (docs/verification.md).
"""

import os
import sys

import common
from common import (APP, FB_ROWS, FLAG, JUMPED_TO_BOOSTER, NTSC, OUT, PAL, build, check_all,
                    fb_drawn, frames, must_fail, png, run, serving, settings_flash)

SWAPPED = os.path.join(OUT, "swapped-stick.mdfw")
FAULTY = os.path.join(OUT, "always-pal.mdfw")
BLOCKING = os.path.join(OUT, "blocking-loop.mdfw")
BARE = os.path.join(OUT, "bare-reboot.mdfw")

# game.c's colours: the lines', and the square's with fire held.
LINE, FIRE = 0x06, {"pal": 0x66, "ntsc": 0x46}
# Down to the bottom, then right for 40 frames, and fire held to the end; and the
# column that takes the square to.
PLAY = "60 p0 down\n150 p0 right\n190 p0 fire\n"
COLUMN = {"pal": 28, "ntsc": 26}


def picture(tmp, name, standard, column, row, colour):
    """The game's picture with its square there, made without the app."""
    rows = FB_ROWS[standard[0]]
    cells = [[0] * 40 for _ in range(rows)]
    colours = [0] * rows
    for line in (0, rows - 1):
        cells[line], colours[line] = [1] * 40, LINE
    for line in range(row, row + 11):
        cells[line][column:column + 3], colours[line] = [1] * 3, colour
    return fb_drawn(tmp, name, standard, cells, colours)


def played(tmp, name, what, standard):
    """The game, played: a picture every frame, and the square where it must be."""
    _, image = settings_flash(tmp, name, standard)
    j, shot, _ = run(tmp, name, what, standard[0], image, script=PLAY)
    v = j["variables"]
    serving(j, standard)
    frames(j, standard)
    sent = v["vcsromFrameMarks"]
    assert (v["vcsromFb.copied"], v["vcsromInput.sets"], v["vcsromInput.partial"]) \
        == (sent, sent, 0), (v, sent)
    assert set(j["lines"][2:]) == {standard[2]}, "lines a frame: %s" % sorted(set(j["lines"][2:]))
    bottom = FB_ROWS[standard[0]] - 1 - 11
    assert png(shot) == picture(tmp, name + "-rom", standard, COLUMN[standard[0]], bottom,
                                FIRE[standard[0]]), "not the picture"


def left(tmp, name, what, standard, press):
    """SELECT, the board's or the console's: Booster, through the hand-over."""
    _, image = settings_flash(tmp, name, standard)
    j, _, _ = run(tmp, name, what, standard[0], image, status=JUMPED_TO_BOOSTER,
                  script="100 %s select\n110 %s\n" % (press, press))
    v = j["variables"]
    assert v["mdfw.dark_reads"] == 0, "dark reads: %d" % v["mdfw.dark_reads"]
    assert (v["vcsromPoweronReason"], v["vcsromHandover.triggered"]) == (FLAG, 1), v


def each(what, check):
    """A check for each standard."""
    return [("%s, %s" % (what, standard[0].upper()),
             lambda tmp, standard=standard: check(tmp, standard)) for standard in (PAL, NTSC)]


CHECKS = common.CHECKS \
    + each("the game, played", lambda tmp, s: played(tmp, "game-" + s[0], APP, s)) \
    + each("the board's SELECT: Booster", lambda tmp, s: left(tmp, "up-" + s[0], APP, s, "board")) \
    + each("the console's SELECT: Booster",
           lambda tmp, s: left(tmp, "console-" + s[0], APP, s, "console")) \
    + each("the build with the stick swapped fails", lambda tmp, s: must_fail(
        lambda t: played(t, "swapped-" + s[0], SWAPPED, s), "^not the picture$")(tmp)) \
    + each("the build that blocks its main loop fails", lambda tmp, s: must_fail(
        lambda t: played(t, "blocking-" + s[0], BLOCKING, s), "^vcsromFramesMissed ")(tmp)) \
    + [("the build that always serves PAL fails", must_fail(
        lambda tmp: played(tmp, "always-pal", FAULTY, NTSC), "^vcsromTvStandard 0$")),
       ("the build that reboots with no hand-over fails", must_fail(
           lambda tmp: left(tmp, "bare", BARE, PAL, "board"), r"^dark reads: |^status \d+, not 10"))]

# The source each fault replaces, the one with it, and the build it makes.
FAULTS = [
    ("rp/src/game.c", "emu/swapped_stick.c", SWAPPED),
    ("rp/src/tvsetting.c", "emu/always_pal.c", FAULTY),
    ("rp/src/frame.c", "emu/blocking_loop.c", BLOCKING),
    ("rp/src/main.c", "emu/bare_reboot.c", BARE),
]

if __name__ == "__main__":
    build(FAULTS)
    sys.exit(check_all("app_test", CHECKS))
