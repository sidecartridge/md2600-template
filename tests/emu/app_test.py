#!/usr/bin/env python3
"""The app on emuMD2600, with no board: its own main() starts, serves each TV
standard's ROM, hands the console over and refuses to start as it should.

    make emu-check

builds mdfw.ini's .mdfw and runs it in emuMD2600's Stella with no window, for
PAL and NTSC, then thirty-two builds with one fault each, which must fail:
emu/always_pal.c the NTSC check, emu/blocking_loop.c the frames' one,
emu/stray_byte.c the capture's, emu/crossing_index.c the inputs', emu/held_is_pressed.c the input test's,
emu/bare_reboot.c SELECT's, emu/written_hotspot.c and emu/slow_page_work.c the
banks', emu/stale_setup.c the text's, emu/late_page.c the one-page text's,
emu/late_piece.c and emu/skipped_piece.c the streamed text's,
emu/late_bitmap.c and emu/swapped_groups.c the bitmap's, emu/no_priority.c
and emu/effect_in_frames.c the sound effects', emu/playing_samples.c the
samples', emu/wrong_entry.c the
menu's, emu/late_copy.c the framebuffer's, emu/counts_twice.c the command channel's, emu/mirrored_digits.c the digits', emu/no_go_word.c SELECT's too,
emu/wrong_sector.c and emu/saves_every_change.c the settings', emu/waiting_led.c the LEDs',
emu/unbounded_balls.c the time budget's,
emu/forgotten_card.c the microSD card's, emu/blocking_wifi.c the radio's, emu/blocking_fetch.c the network's, emu/pal_speed.c and
emu/hidden_score.c Snake's. Three more,
emu/slow_start.c, emu/timed_balls.c and emu/local_net.c, must pass. Exit 0 when every check passes. A pass says nothing
about timing, nor about the bus engine, which is emuMD2600's model
(docs/verification.md).

What it runs them with is common.py, which also has the checks of the parts every
app keeps.
"""

import json
import os
import re
import sys

import balls
import common
import digits
import effects
import netserver
import samples
import snake
from common import (APP, FB_ROWS, FLAG, JUMPED_TO_BOOSTER, NO_SETTINGS, NTSC, OUT, PAL, REPO, SECTORS_OFFSET,
                    SETTINGS_OFFSET, UUID, VISIBLE_LINES, build, check_all, check_reset, drawn,
                    drawn_last, fb_drawn, flash, frames, must_fail, page_written, png, rom,
                    run, serving,
                    settings_flash, written)
sys.path.insert(0, os.path.join(REPO, "tools", "dev"))
import bitmap_check  # noqa: E402
import picture  # noqa: E402

FAULTY = os.path.join(OUT, "always-pal.mdfw")
BLOCKING = os.path.join(OUT, "blocking-loop.mdfw")
STRAY = os.path.join(OUT, "stray-byte.mdfw")
CROSSING = os.path.join(OUT, "crossing-index.mdfw")
BARE = os.path.join(OUT, "bare-reboot.mdfw")
WRITTEN = os.path.join(OUT, "written-hotspot.mdfw")
SLOW = os.path.join(OUT, "slow-page-work.mdfw")
STALE = os.path.join(OUT, "stale-setup.mdfw")
WRONG = os.path.join(OUT, "wrong-entry.mdfw")
LATE = os.path.join(OUT, "late-copy.mdfw")
TWICE = os.path.join(OUT, "counts-twice.mdfw")
PAL_SPEED = os.path.join(OUT, "pal-speed.mdfw")
SLOW_START = os.path.join(OUT, "slow-start.mdfw")
HIDDEN = os.path.join(OUT, "hidden-score.mdfw")
NO_PRIORITY = os.path.join(OUT, "no-priority.mdfw")
IN_FRAMES = os.path.join(OUT, "effect-in-frames.mdfw")
PLAYING = os.path.join(OUT, "playing-samples.mdfw")
MIRRORED = os.path.join(OUT, "mirrored-digits.mdfw")
HELD_PRESSED = os.path.join(OUT, "held-is-pressed.mdfw")
NO_GO = os.path.join(OUT, "no-go-word.mdfw")
LATE_PAGE = os.path.join(OUT, "late-page.mdfw")
LATE_PIECE = os.path.join(OUT, "late-piece.mdfw")
SKIPPED_PIECE = os.path.join(OUT, "skipped-piece.mdfw")
LATE_BITMAP = os.path.join(OUT, "late-bitmap.mdfw")
SWAPPED = os.path.join(OUT, "swapped-groups.mdfw")
WRONG_SECTOR = os.path.join(OUT, "wrong-sector.mdfw")
EVERY_CHANGE = os.path.join(OUT, "saves-every-change.mdfw")
WAITING_LED = os.path.join(OUT, "waiting-led.mdfw")
TIMED = os.path.join(OUT, "timed-balls.mdfw")
UNBOUNDED = os.path.join(OUT, "unbounded-balls.mdfw")
FORGOTTEN_CARD = os.path.join(OUT, "forgotten-card.mdfw")
BLOCKING_WIFI = os.path.join(OUT, "blocking-wifi.mdfw")
LOCAL_NET = os.path.join(OUT, "local-net.mdfw")
BLOCKING_FETCH = os.path.join(OUT, "blocking-fetch.mdfw")
ONE_READING = os.path.join(OUT, "one-reading.mdfw")
# The menu's list (demos.c, menu.c), and its colours, as the text's below.
DEMOS = ["The hand-over", "The capture", "The input windows", "Bank switching", "Text",
         "The framebuffer", "The command channel", "Snake", "Text on one page",
         "Streamed text", "The bitmap", "Sound effects", "Samples", "Input test",
         "Digits", "Settings", "The LEDs", "The time budget",
         "The microSD card", "The radio", "A text from the network",
         "A picture from the network", "The expansion pins"]
MENU, HAND, CAPTURE, INPUT, BANKED, TEXT, FRAMEBUFFER, COMMANDS, SNAKE, PAGED, STREAMED, \
    BITMAP, EFFECTS, SAMPLES, INPUT_TEST, DIGITS, SETTINGS, LEDS, BUDGET, CARD, RADIO, \
    NET_TEXT, NET_PICTURE, PINS = range(24)
MENU_ROWS = 8  # of a page
MENU_COLOURS = {"pal": bytes.fromhex("2c0e 0e0e 0e9c d0"),
                "ntsc": bytes.fromhex("1c0e 0e0e 0eac 80")}
# capturerom.asm: its colours, a band each, and the lines they fill.
RAINBOW = {
    "pal": bytes.fromhex("2848 6888 a8c8 d8b8 9878 5838"),
    "ntsc": bytes.fromhex("1828 3848 5868 7888 98a8 b8c8"),
}
BANDS = 12
TO_HAND = "60 set vcsromNextChoice 1\n60 set vcsromHandoverAsk 1\n"
TO_CAPTURE = "60 set vcsromNextChoice 2\n60 set vcsromHandoverAsk 1\n"
TO_INPUT = "60 set vcsromNextChoice 3\n60 set vcsromHandoverAsk 1\n"
# inputrom.asm's picture: the lines above, of a band, and below; and
# inputdemo.c's colours, one a group of five bands.
INPUT_LINES = {"pal": (24, 12, 12), "ntsc": (12, 10, 18)}
INPUT_COLOURS = {"pal": (0x66, 0xD6, 0x56), "ntsc": (0x46, 0x86, 0xC6)}
INPUT_OFF = 0x02
TO_BANKS = "60 set vcsromNextChoice 4\n60 set vcsromHandoverAsk 1\n"
# banksrom.asm's picture: the lines above the bands, and of one; and
# banksdemo.c's colours, which move up a band every 8 frames.
BANKS = 8
BANK_LINES = {"pal": (4, 28), "ntsc": (0, 24)}
HUES = {"pal": bytes.fromhex("2848 6888 c8d8 9858"),
        "ntsc": bytes.fromhex("1828 4858 7888 a8c8")}
TO_TEXT = "60 set vcsromNextChoice 5\n60 set vcsromHandoverAsk 1\n100 p0 up fire\n"
# textdemo.c's screens, after 4 seconds each: a time, the joystick; and its
# colours, one for every two lines, then the background.
TEXTS = {
    32: ["TWELVE LINES OF 32 COLUMNS", "The board writes them as code",
         "Each pair of lines has a colour,", "and the screen a background",
         "Each frame draws half of every", "letter: that is the flicker",
         "Core 1 keeps this on the TV", "while the app does other work",
         "Seconds: %d", "The last screen took 0 us", "Joystick:%s",
         "SELECT: one level up"],
    12: ["12 COLUMNS", "No flicker", "Colours", "by the pair", "Short lines,",
         "but steady", "Core 1 keeps", "it on the TV", "%d s", "0 us", "Joy%s",
         "SELECT: up"],
}
TEXT_COLOURS = {"pal": bytes.fromhex("0e2c 5c9c 6c0e d0"),
                "ntsc": bytes.fromhex("0e1c ccac 3c0e 80")}
TO_FB = "60 set vcsromNextChoice 6\n60 set vcsromHandoverAsk 1\n"
# fbdemo.c's colours are HUES, then the meter's when the copy is late, and its
# scale's.
FB_LATE, FB_SCALE = {"pal": 0x66, "ntsc": 0x46}, 0x06
TO_SNAKE = "60 set vcsromNextChoice 8\n60 set vcsromHandoverAsk 1\n"
TO_COMMANDS = "60 set vcsromNextChoice 7\n60 set vcsromHandoverAsk 1\n"
TO_PAGE = "60 set vcsromNextChoice 9\n60 set vcsromHandoverAsk 1\n"
# textpagedemo.c's two texts, white on the text's background; and how long these
# runs declare that a page's writing takes: all there is on NTSC, the shorter,
# after a mark that waited as long as frame_poll() lets it.
PAGE_TEXTS = {
    32: ["FIVE LINES OF 32 COLUMNS", "on one page of a 4 KB cartridge",
         "Frame %d, second %d", "Written every frame, in %d us",
         "The board's SELECT: one level up"],
    12: ["12 COLUMNS", "Frame %d", "Second %d", "In %d us", "SELECT: up"],
}
PAGE_US = 1500
TO_STREAM = "60 set vcsromNextChoice 10\n60 set vcsromHandoverAsk 1\n"
# textstreamdemo.c's text, which goes up a line twice a second; the colours of
# its two regions, then the background; and how long these runs declare that a
# piece's writing takes: under two lines of text, 2.04 ms, and the time from the
# mark that PAGE_US is.
STORY = ["A PROGRAM LONGER THAN ITS WINDOW", "The 2600 sees 4 KB. These twelve",
         "lines are 8 KB of its code.", "", "So the board cuts them in pieces",
         "of two lines, and has two places", "for them. While the 2600 runs",
         "one piece, the board writes the", "next where the last one was.", "",
         "The colours are the places: one", "for the first, one for the other", "",
         "The rule: never jump back. What", "was there is gone, and there is",
         "new code in its place.", "", "The board's SELECT: one level up", "", ""]
STREAM_COLOURS = {"pal": bytes.fromhex("0e2c 0e2c 0e2c d0"),
                  "ntsc": bytes.fromhex("0e1c 0e1c 0e1c 80")}
PIECES = 6
TO_BITMAP = "60 set vcsromNextChoice 11\n60 set vcsromHandoverAsk 1\n"
TO_EFFECTS = "60 set vcsromNextChoice 12\n60 set vcsromHandoverAsk 1\n"
TO_SETTINGS = "60 set vcsromNextChoice 16\n60 set vcsromHandoverAsk 1\n"
TO_LEDS = "60 set vcsromNextChoice 17\n60 set vcsromHandoverAsk 1\n"
TO_BUDGET = "60 set vcsromNextChoice 18\n60 set vcsromHandoverAsk 1\n"
TO_CARD = "60 set vcsromNextChoice 19\n60 set vcsromHandoverAsk 1\n"
TO_RADIO = "60 set vcsromNextChoice 20\n60 set vcsromHandoverAsk 1\n"
TO_NET_TEXT = "60 set vcsromNextChoice 21\n60 set vcsromHandoverAsk 1\n"
TO_NET_PICTURE = "60 set vcsromNextChoice 22\n60 set vcsromHandoverAsk 1\n"
TO_PINS = "60 set vcsromNextChoice 23\n60 set vcsromHandoverAsk 1\n"
TO_DIGITS = "60 set vcsromNextChoice 15\n60 set vcsromHandoverAsk 1\n"
TO_INPUT_TEST = "60 set vcsromNextChoice 14\n60 set vcsromHandoverAsk 1\n"
TO_SAMPLES = "60 set vcsromNextChoice 13\n60 set vcsromHandoverAsk 1\n"
# bitmapdemo.c's two scenes, of so many seconds; the drawing's colours, one for
# each 12 rows, and its background; and how long these runs declare that a piece's
# writing takes, of the 1.5 ms that 24 lines are.
LANDSCAPE = os.path.join(REPO, "target", "atari2600", "landscape.png")
SCENE = 6
DRAWING = {"pal": bytes.fromhex("0e0e 2c4c 6c8c accc bc9c 7c5c"),
           "ntsc": bytes.fromhex("0e0e 1c2c 3c4c 5c6c 7c8c accc")}
BITMAP_US = 1300
BITMAP_PIECES = 8
# commanddemo.c's text and its colours, the counts' (lines 6 and 7) when they
# agree and when not; what the demo answers to hello (emu/shims/build_id.h).
COMMAND_TEXT = ["THE COMMAND CHANNEL", "The 2600 asks, the board answers",
                "The 2600 read, as its answer:", "emumd2600",
                "Fire: the 2600 tells the board", "of the press with 2 commands",
                "  Add 1:           %3d", "  The count is N:  %3d",
                "Down and fire: it takes the", "answers as late, and asks again",
                "Answers sent: %d", "SELECT: one level up"]
COMMAND_COLOURS = {"pal": (bytes.fromhex("2c5c 0e5c 0e9c d0"), bytes.fromhex("2c5c 0e6a 0e9c d0")),
                   "ntsc": (bytes.fromhex("1ccc 0ecc 0eac 80"), bytes.fromhex("1ccc 0e4a 0eac 80"))}
# Each input alone, for 3 frames, but the console's SELECT, whose release leaves
# the demo: it is held at the end. The switches are left as Stella starts them,
# colour and both difficulties B.
WALK = ["p0 right", "p0 left", "p0 down", "p0 up", "p0 fire", "p0",
        "p1 right", "p1 left", "p1 down", "p1 up", "p1 fire", "p1",
        "console reset", "console", "tv bw", "tv color",
        "difficulty0 a", "difficulty0 b", "difficulty1 a", "difficulty1 b"]
# What is held at the end, SWCHA, FIRE, SWCHB (but its unused bits), and the
# bands lit, from the top.
HELD = {
    "pal": (["p0 up fire", "p1 down", "tv bw", "console select"],
            (0xED, 0x40, 0x01), {3, 4, 7, 11, 12, 13, 14}),
    "ntsc": (["p0 right", "p1 up left fire", "difficulty0 a", "console reset select"],
             (0x7A, 0x80, 0x48), {0, 6, 8, 9, 10, 11, 14}),
}
SWCHB_BITS = 0xCB


def served(tmp, name, what, standard, *options, console=None):
    """The app starts and serves `standard`'s menu, in a console of the same
    standard or of `console`'s."""
    tv, _, lines = standard[:3]
    console = console or tv
    j, shot, _ = run(tmp, name, what, console, *options)
    serving(j, standard)
    # In a console of the other standard Stella cuts the frames its own way, and
    # a picture may have a piece of each of the two frames of 32 columns.
    if console != tv:
        halves = [menu(tmp, name + "-rom", standard, 0, console=console, count=300, variant=i)[1]
                  for i in range(2)]
        shape, pixels = png(shot)[:2], png(shot)[2]
        assert shape == halves[0][:2] == halves[1][:2], shape
        row = shape[0] * 3
        assert all(pixels[y:y + row] in (halves[0][2][y:y + row], halves[1][2][y:y + row])
                   for y in range(0, len(pixels), row)), "not the menu"
    else:
        assert png(shot) == menu(tmp, name + "-rom", standard, 0, j)[1], "not the menu"
        assert set(j["lines"][2:]) == {lines}, "lines a frame: %s" % sorted(set(j["lines"][2:]))
        frames(j, standard)


def check_served(standard):
    return lambda tmp: served(tmp, "served-" + standard[0], APP, standard)


def check_setting(name, value, standard, console):
    """The setting decides, not the console."""
    def check(tmp):
        settings = [("BOOT_FEATURE", UUID)] + ([("TV_STANDARD", value)] if value is not None else [])
        image = flash(os.path.join(tmp, name + ".flash"), settings)
        served(tmp, name, APP, standard, image, console=console)
    return check


def check_handover(standard):
    """Asked as tools/dev/swd.py asks: the console handed over, the board
    rebooted into the app, and the kept word's demo served."""
    def check(tmp):
        name = "handover-" + standard[0]
        j, shot, _ = run(tmp, name, APP, standard[0], script="60 set vcsromNextChoice 1\n"
                                                            "60 set vcsromHandoverAsk 1\n")
        v = j["variables"]
        assert (v["vcsromHandover.asked"], v["vcsromHandover.triggered"],
                v["vcsromHandover.timeouts"]) == (1, 1, 0), v
        assert (v["vcsromChoice"], v["vcsromTvStandard"], v["vcsromFailMarks"]) \
            == (HAND, standard[1], 0), v
        assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
        assert png(shot) == rom(tmp, name + "-rom", standard, standard[0])[1], \
            "not the green screen"
    return check


def started(tmp, name, what, standard, entry):
    """The menu's cursor taken down to `entry` with the joystick, and fire: that
    demo served, by one hand-over with no read of a cartridge that serves
    nothing."""
    script, at = "", 30
    for _ in range(entry):
        script += "%d p0 down\n%d p0\n" % (at, at + 4)
        at += 8
    script += "%d p0 fire\n%d p0\n" % (at, at + 4)
    j, _, _ = run(tmp, name, what, standard[0], script=script, count=at + 120)
    v = j["variables"]
    assert (v["vcsromHandover.asked"], v["vcsromHandover.triggered"], v["mdfw.dark_reads"]) \
        == (1, 1, 0), v
    assert v["vcsromChoice"] == entry + 1, \
        "%s: demo %d served" % (DEMOS[entry], v["vcsromChoice"])
    assert set(j["lines"][-40:]) == {standard[2]}, j["lines"]


def check_menu(standard):
    """Every demo started from the menu, then Booster, one up from the first."""
    def check(tmp):
        for entry in range(len(DEMOS)):
            started(tmp, "menu-%s-%d" % (standard[0], entry), APP, standard, entry)
        name = "menu-booster-" + standard[0]
        _, image = settings_flash(tmp, name, standard)
        j, _, _ = run(tmp, name, APP, standard[0], image, status=JUMPED_TO_BOOSTER,
                      script="30 p0 up\n34 p0\n40 p0 fire\n44 p0\n")
        v = j["variables"]
        assert "0x108001f5" in j["board"]["why"], j["board"]
        assert (v["vcsromPoweronReason"], v["vcsromHandover.asked"],
                v["vcsromHandover.triggered"], v["mdfw.dark_reads"]) == (FLAG, 1, 1, 0), v
    return check


def check_wrong_entry(standard):
    """The build whose fire starts the demo above the cursor."""
    return must_fail(lambda tmp: started(tmp, "wrong-" + standard[0], WRONG, standard, 2),
                     "^The input windows: demo 2 served$")


def captured(tmp, name, what, standard):
    """The capture's demo, reached by the hand-over: a command a frame, every
    byte of it taken and no other, and the colours that came back on the TV."""
    j, shot, _ = run(tmp, name, what, standard[0], script=TO_CAPTURE)
    v = j["variables"]
    stats = {k: v["vcsromChannel.stats." + k]
             for k in ("bytes", "frames", "answered", "checksum", "gaps", "overruns")}
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (CAPTURE, standard[1]), v
    frames(j, standard, least=200)
    sent = v["vcsromFrameMarks"]
    assert stats["checksum"] == 0, "wrong checksums, $84 (SHOWN) $%02X" % j["ram"][4]
    assert stats == {"bytes": (6 + BANDS) * sent, "frames": sent, "answered": sent,
                     "checksum": 0, "gaps": 0, "overruns": 0}, (stats, sent)
    reads = [v["vcsromInput.reads[%d]" % i] for i in range(4)]
    assert reads == [0] * 4, "reads of the input windows, which it does not send: %s" % reads
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    assert png(shot) == rainbow(tmp, name + "-rom", standard, sent), \
        "not the colours sent, in their bands"


def rainbow(tmp, name, standard, sent):
    """The picture the capture's demo must show after `sent` frames."""
    first = sent // 4 % BANDS  # every 4 frames the bands move up one
    colours = RAINBOW[standard[0]]
    tall = VISIBLE_LINES[standard[0]] // BANDS
    return drawn(tmp, name, standard, [(c, tall) for c in colours[first:] + colours[:first]])


def check_captured(standard):
    return lambda tmp: captured(tmp, "capture-" + standard[0], APP, standard)


def check_stray(standard):
    """The build whose program sends a byte it does not mean to: the board
    drops every command, and the screen is black."""
    return must_fail(lambda tmp: captured(tmp, "stray-" + standard[0], STRAY, standard),
                     r"^wrong checksums, \$84 \(SHOWN\) \$00$")


def inputs(tmp, name, what, standard):
    """The input windows' demo, reached by the hand-over: every input held
    alone, then some together. A whole set a frame, every bit seen both ways,
    and the board's bands on the TV."""
    held, values, lit = HELD[standard[0]]
    script = TO_INPUT + "".join("%d %s\n" % (120 + 3 * i, line)
                                for i, line in enumerate(WALK))
    script += "".join("200 %s\n" % line for line in held)
    j, shot, _ = run(tmp, name, what, standard[0], script=script)
    v = {k.replace("vcsromInput.", ""): x for k, x in j["variables"].items()}
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (INPUT, standard[1]), v
    frames(j, standard, least=200)
    assert v["partial"] == 0, "sets: %d whole, %d cut short" % (v["sets"], v["partial"])
    sent = v["vcsromFrameMarks"]
    assert [v["reads[%d]" % i] for i in range(4)] + [v["sets"]] == [sent] * 5, (v, sent)
    assert (v["missedFrames"], v["set.frame"]) == (0, sent & 0xFF), v
    assert (v["set.swcha"], v["set.fire"], v["set.swchb"] & SWCHB_BITS) == values, v
    for i, bits in enumerate((0xFF, 0xC0, SWCHB_BITS)):
        assert v["seenLow[%d]" % i] & v["seenHigh[%d]" % i] & bits == bits, \
            "value %d: a bit not seen both ways: %s" % (i, v)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    top, tall, bottom = INPUT_LINES[standard[0]]
    rows = [(0, top)]
    for band in range(15):
        colour = INPUT_COLOURS[standard[0]][band // 5] if band in lit else INPUT_OFF
        rows += [(colour, tall - 2), (0, 8 if band in (4, 9) else 2)]
    assert png(shot) == drawn(tmp, name + "-rom", standard, rows + [(0, bottom)]), \
        "not the bands of what is held"


def check_inputs(standard):
    return lambda tmp: inputs(tmp, "input-" + standard[0], APP, standard)


def check_crossing(standard):
    """The build whose program sends the joysticks through an index that
    crosses a page: the board takes the wrong read, and no set is whole."""
    return must_fail(lambda tmp: inputs(tmp, "crossing-" + standard[0], CROSSING, standard),
                     r"^sets: 0 whole, [1-9]\d* cut short$")


def banked(tmp, name, what, standard):
    """The bank switching's demo, reached by the hand-over: every bank mapped
    once a frame, the page work run once a frame and over in time, and a band
    from each bank on the TV in the colours the board wrote."""
    j, shot, _ = run(tmp, name, what, standard[0], script=TO_BANKS)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (BANKED, standard[1]), v
    assert v["vcsromPageWork.late"] == 0, "late page works: %d" % v["vcsromPageWork.late"]
    frames(j, standard, least=200)
    drawn_frames = v["vcsromFrameMarks"]
    # The reset's switch to bank 0 is one more, with its page work.
    assert (v["vcsromBanks.switches"], v["vcsromBanks.strays"], v["vcsromPageWork.calls"]) \
        == (BANKS * drawn_frames + 1, 0, drawn_frames + 1), (v, drawn_frames)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    above, tall = BANK_LINES[standard[0]]
    first = drawn_frames // 8 % BANKS
    hues = HUES[standard[0]]
    assert png(shot) == drawn(tmp, name + "-rom", standard, [(0, above)] + [
        (hues[(first + bank) % BANKS], tall) for bank in range(BANKS)]), \
        "not a band from each bank, in the board's colours"


def check_banked(standard):
    return lambda tmp: banked(tmp, "banks-" + standard[0], APP, standard)


def check_banks_fault(name, what, said, standard):
    """A build with a fault in the bank switching."""
    return must_fail(lambda tmp: banked(tmp, name + "-" + standard[0], what, standard), said)


def menu(tmp, name, standard, cursor, j=None, console=None, count=60, variant=None):
    """The run of the menu with its cursor on line `cursor`, at the frame of the
    run `j`, or at the one of the two that `variant` says."""
    with open(os.path.join(REPO, "version.txt")) as f:
        version = f.read().strip()
    entries = DEMOS + ["Back to Booster"]
    page, pages = cursor // MENU_ROWS, (len(entries) + MENU_ROWS - 1) // MENU_ROWS
    lines = ["SidecarTridge Multi-device 2600", ""]
    lines += ["%s %s" % (">" if i == cursor else " ", entry)
              for i, entry in enumerate(entries) if i // MENU_ROWS == page]
    lines += [""] * (10 - len(lines)) + ["Fire: start  SELECT: Booster",
                                         "%s %s" % (version, standard[0].upper())]
    if pages > 1:
        lines[-1] += "  < page %d of %d >" % (page + 1, pages)
    return written(tmp, name, console or standard[0], standard, 32, lines,
                   MENU_COLOURS[standard[0]], drawn_last(j) if j else variant, count)


def around(tmp, name, standard, shot):
    """What is round the text, which written() cannot tell, as it runs the same
    ROM: 12 pixels of black at each side, then the background's colour, down to
    the last visible line. The colour is the hand-over test ROM's screen in it."""
    width, height, pixels = png(shot)
    plain = rom(tmp, name, standard, standard[0], TEXT_COLOURS[standard[0]][-1], count=60)[1][2]
    row, pixel = width * 3, width * 3 // 160  # one of the 2600's 160
    seen = [y for y in range(height) if max(plain[y * row:(y + 1) * row]) > 16]
    assert len(seen) == VISIBLE_LINES[standard[0]], len(seen)
    for y in seen:
        line, colour = pixels[y * row:(y + 1) * row], plain[y * row:y * row + pixel]
        black = line[:12 * pixel] + line[-12 * pixel:]
        assert max(black) <= 16, "line %d: the border is not black" % y
        assert line[12 * pixel:13 * pixel] == line[-13 * pixel:-12 * pixel] == colour, \
            "line %d: not the background" % y


def texted(tmp, name, what, standard, count, columns, blocked=False):
    """The banked text's demo, reached by the hand-over: the pages put in once
    a frame and in time, a set of inputs a frame, and the text on the TV. With
    `blocked` the main loop stops for longer than a frame, again and again."""
    j, shot, _ = run(tmp, name, what, standard[0], script=TO_TEXT, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (TEXT, standard[1]), v
    sent = j["ram"][2] | j["ram"][3] << 8
    rate = {"pal": 50, "ntsc": 60}[standard[0]]
    if blocked:
        assert v["vcsromFramesMissed"] > sent - 10, v
    else:
        frames(j, standard, least=150)
        assert (v["vcsromInput.sets"], v["vcsromInput.partial"],
                v["vcsromChannel.stats.bytes"]) == (sent, 0, 0), v
        # Again for each second, and for the joystick.
        assert v["vcsromText.shown"] == sent // rate + 2, v
    # The reset's switch to bank 0 is one more, with its pages put in.
    assert (v["vcsromBanks.switches"], v["vcsromBanks.strays"], v["vcsromPageWork.late"],
            v["vcsromText.copies"], v["vcsromText.refused"]) \
        == (7 * sent + 1, 0, 0, sent + 1, 0), (v, sent)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    # A frame shows what was written before it began.
    lines = list(TEXTS[columns])
    lines[8] %= (sent - 1) // rate
    lines[10] %= " up fire" if columns == 32 else " U F"
    assert png(shot) == written(tmp, name + "-rom", standard[0], standard, columns, lines,
                                TEXT_COLOURS[standard[0]], drawn_last(j))[1], "not the text"
    around(tmp, name + "-plain", standard, shot)


def check_text(count, columns, standard):
    return lambda tmp: texted(tmp, "text-%s-%d" % (standard[0], count), APP, standard, count,
                              columns)


def check_blocked(count, columns, standard):
    """The same with a main loop that is late to nearly every frame."""
    return lambda tmp: texted(tmp, "blocked-" + standard[0], BLOCKING, standard, count, columns,
                              blocked=True)


def check_stale(standard):
    """The build whose players stay as 32 columns need them."""
    return must_fail(lambda tmp: texted(tmp, "stale-" + standard[0], STALE, standard, 320, 12),
                     "^not the text$")


def paged(tmp, name, what, standard, count, columns):
    """The text on one page, reached by the hand-over: a page written in each
    frame, before the 6507 reads any of it, or the run ends; and on the TV in
    that same frame."""
    j, shot, _ = run(tmp, name, what, standard[0], "time=1", "time.work=%d" % PAGE_US,
                     script=TO_PAGE, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (PAGED, standard[1]), v
    frames(j, standard, least=150)
    sent = v["vcsromFrameMarks"]
    assert (v["vcsromTextPage.written"], v["vcsromTextPage.refused"]) == (sent, 0), v
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    lines = PAGE_TEXTS[columns]
    said = "\n".join(lines) % (sent, sent // {"pal": 50, "ntsc": 60}[standard[0]],
                               v["vcsromTextPage.writeUs"])
    lines = said.split("\n")
    *_, white, background = TEXT_COLOURS[standard[0]]
    assert png(shot) == page_written(tmp, name + "-rom", standard, columns, lines, white,
                                     background, drawn_last(j)), "not the text"
    around(tmp, name + "-plain", standard, shot)


def check_page(count, columns, standard):
    return lambda tmp: paged(tmp, "page-%s-%d" % (standard[0], count), APP, standard, count,
                             columns)


def check_late_page(standard):
    """The build that writes the page while the 6507 runs the one before."""
    return must_fail(lambda tmp: paged(tmp, "late-page-" + standard[0], LATE_PAGE, standard, 250,
                                       32),
                     r"^status 12, not 0:[\s\S]*the 6507 read \$F\w+ and \$F\w+ while core 0 was")


def streamed(tmp, name, what, standard, count, blocked=False, again=False):
    """The streamed text, reached by the hand-over: every piece of every frame
    written before the 6507 runs it, or the run ends, and the text on the TV, as
    the banked program shows it. With `blocked`, the main loop stops for longer
    than a frame at each one, and the text stays as it was first. With `again`,
    lines 3 and 4 in place of 7 and 8."""
    j, shot, _ = run(tmp, name, what, standard[0], "time=1", "time.work=%d" % PAGE_US,
                     script=TO_STREAM, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (STREAMED, standard[1]), v
    sent = j["ram"][2] | j["ram"][3] << 8
    if blocked:
        assert v["vcsromFramesMissed"] > sent - 10, v
    else:
        frames(j, standard, least=150)
    # The run ends in VBLANK, or in the frame that it shows.
    assert (v["vcsromStream.frames"], v["vcsromStream.incomplete"], v["vcsromText.refused"]) \
        == (sent, 0, 0), (v, sent)
    assert v["vcsromStream.pieces"] == v["vcsromStream.entries"] == PIECES * sent, (v, sent)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    step = 0 if blocked else (sent - 1) * 2 // {"pal": 50, "ntsc": 60}[standard[0]]
    lines = [STORY[(step + i) % len(STORY)] for i in range(12)]
    if again:
        lines[6:8] = lines[2:4]
    assert png(shot) == written(tmp, name + "-rom", standard[0], standard, 32, lines,
                                STREAM_COLOURS[standard[0]], drawn_last(j))[1], "not the text"
    around(tmp, name + "-plain", standard, shot)


def check_stream(count, standard, blocked=False):
    return lambda tmp: streamed(tmp, "stream-%s-%d%s" % (standard[0], count, "b" * blocked),
                                BLOCKING if blocked else APP, standard, count, blocked=blocked)


def check_late_piece(standard):
    """The build that writes a piece when the 6507 is back in its region."""
    return must_fail(lambda tmp: streamed(tmp, "late-piece-" + standard[0], LATE_PIECE, standard,
                                          300),
                     r"^status 12, not 0:[\s\S]*the 6507 read \$F\w+ and \$F\w+ while core 1 was")


def check_skipped_piece(standard):
    """The build that never writes a piece: the one before it there, again."""
    def check(tmp):
        name = "skipped-piece-" + standard[0]
        must_fail(lambda t: streamed(t, name, SKIPPED_PIECE, standard, 300), "^not the text$")(tmp)
        streamed(tmp, name + "-again", SKIPPED_PIECE, standard, 300, again=True)
    return check


def ball(standard, step):
    """bitmapdemo.c's drawing: a ruler with a line every 8 columns, and a ball."""
    rows = {"pal": 192, "ntsc": 190}[standard[0]]
    lit = [[16 <= y < 40 and x % 8 == 0 for x in range(128)] for y in range(192)]
    left, top = bounce(step * 2, 104), 48 + bounce(step * 2, rows - 96)
    for y in range(48):
        for x in range(24):
            if (2 * (x - 11.5)) ** 2 + (y - 23.5) ** 2 < 24 ** 2:
                lit[top + y][left + x] = True
    return ([bytes(sum(row[8 * b + i] << 7 - i for i in range(8)) for b in range(16))
             for row in lit],
            [[DRAWING[standard[0]][y // 12 % 12]] * 4 for y in range(192)])


def bitmapped(tmp, name, what, standard, count, blocked=False):
    """The bitmap, reached by the hand-over: every piece of every frame written
    before the 6507 runs it, or the run ends. Its picture, and which of the demo's
    frames it is."""
    j, shot, _ = run(tmp, name, what, standard[0], "time=1", "time.work=%d" % BITMAP_US,
                     script=TO_BITMAP, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (BITMAP, standard[1]), v
    sent = j["ram"][2] | j["ram"][3] << 8
    if blocked:
        assert v["vcsromFramesMissed"] > sent - 10, v
    else:
        frames(j, standard, least=100)
    assert (v["vcsromStream.frames"], v["vcsromBitmap.frames"], v["vcsromStream.incomplete"],
            v["vcsromStream.pieces"]) == (sent, sent, 0, BITMAP_PIECES * sent), (v, sent)
    assert set(j["lines"][-90:]) == {standard[2]}, j["lines"]
    return shot, sent


def landscaped(tmp, name, what, standard, count, blocked=False):
    """The first scene, against the PNG it comes from: every pixel."""
    shot, _ = bitmapped(tmp, name, what, standard, count, blocked)
    tv = standard[0].upper()
    pixels, colours, ground = picture.convert(picture.scaled(LANDSCAPE, 96), tv)
    bad = bitmap_check.wrong(shot, tv, bitmap_check.lines_of(pixels, colours, tv, 0, False), ground)
    assert bad == 0, "not the picture: %d pixels" % bad


def check_landscape(standard, count=200, blocked=False):
    return lambda tmp: landscaped(tmp, "land-%s-%d%d" % (standard[0], count, blocked),
                                  BLOCKING if blocked else APP, standard, count, blocked)


def check_drawing(standard):
    """The second scene in four frames one after the other: each is half of a
    drawing, the two halves in turn, and both of the same drawing."""
    def check(tmp):
        tv, seen = standard[0].upper(), []
        for count in range(520, 524):
            shot, sent = bitmapped(tmp, "ball-%s-%d" % (standard[0], count), APP, standard, count)
            found = [(step, half) for step in range(sent // 2 - 2, sent // 2 + 1) for half in (0, 1)
                     if bitmap_check.wrong(shot, tv, bitmap_check.lines_of(
                         *ball(standard, step), tv, half, True),
                         TEXT_COLOURS[standard[0]][-1]) == 0]
            assert len(found) == 1, "not a half of a drawing: %s" % found
            seen += found
        first = seen[0][0] * 2 + seen[0][1]
        assert [step * 2 + half for step, half in seen] == list(range(first, first + 4)), seen
    return check


def check_late_bitmap(standard):
    """The build whose pieces take 1.7 ms: the 6507 is there before."""
    return must_fail(lambda tmp: landscaped(tmp, "late-bitmap-" + standard[0], LATE_BITMAP,
                                            standard, 200),
                     r"^status 12, not 0:[\s\S]*the 6507 read \$F\w+ and \$F\w+ while core 1 was")


def check_swapped(standard):
    return must_fail(lambda tmp: landscaped(tmp, "swapped-" + standard[0], SWAPPED, standard, 200),
                     r"^not the picture: \d+ pixels$")


def bounce(n, span):
    return span - abs(n % (2 * span) - span)


def fb_picture(tmp, name, standard, number, late):
    """The demo's picture `number` on the TV, made without its ROM and without
    the app's code. On the emulator the board's work takes no time, so the meter
    is empty, or full when `late`."""
    rows = FB_ROWS[standard[0]]
    field = rows - 7
    bar, across = bounce(number, 37), 5 + bounce(number // 3, 29)
    down = 18 + bounce(number, field - 37)
    cells = [[0] * 40 for _ in range(rows)]
    colours = [0] * rows
    for row in range(field):
        colours[row] = HUES[standard[0]][(row + number // 4) // 8 % 8]
        for column in range(40):
            ball = (row - down) ** 2 + 14 * (column - across) ** 2 <= 18 ** 2
            cells[row][column] = int((bar <= column < bar + 3) != ball)
    for row in range(field + 1, field + 5):
        cells[row], colours[row] = [int(late)] * 40, FB_LATE[standard[0]]
    cells[-1], colours[-1] = [1] * 40, FB_SCALE
    return fb_drawn(tmp, name, standard, cells, colours)


def framed(tmp, name, what, standard, fire=False):
    """The framebuffer's demo, reached by the hand-over: a new picture every
    frame, whole. With `fire` held each one is put in at half the frame: the
    screen has the one before down to a line, and the new one from there."""
    script = TO_FB + ("120 p0 fire\n" if fire else "")
    j, shot, _ = run(tmp, name, what, standard[0], script=script)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (FRAMEBUFFER, standard[1]), v
    frames(j, standard, least=200)
    sent = v["vcsromFrameMarks"]
    assert (v["vcsromFb.shown"], v["vcsromFb.copied"]) == (sent + 1, sent), (v, sent)
    assert (v["vcsromInput.sets"], v["vcsromInput.partial"]) == (sent, 0), v
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    # The picture 0 is drawn at the start, and put in at the first mark.
    new = fb_picture(tmp, name + "-new", standard, sent - 1, fire)
    if not fire:
        assert png(shot) == new, "not the picture"
        return
    old = fb_picture(tmp, name + "-old", standard, sent - 2, fire)
    width, height, pixels = png(shot)
    row = width * 3
    # The line drawn at that moment may have a piece of each.
    torn = [y for y in range(height) if pixels[:y * row] == old[2][:y * row]
            and pixels[(y + 1) * row:] == new[2][(y + 1) * row:]]
    assert torn and height // 4 < torn[0] < height * 3 // 4 and pixels not in (old[2], new[2]), \
        "no tear in the middle: %s" % torn


def check_framed(standard, fire=False):
    return lambda tmp: framed(tmp, "fb-%s%s" % (standard[0], "-fire" if fire else ""), APP,
                              standard, fire)


def check_late_copy(standard):
    """The build that puts every picture in at half the frame."""
    return must_fail(lambda tmp: framed(tmp, "late-" + standard[0], LATE, standard),
                     "^not the picture$")


def asked(tmp, name, what, standard, late=0):
    """The command channel's demo, reached by the hand-over: hello and what the
    2600 read of its answer, then three presses of fire, the last `late` of them
    with the joystick down. Each press is two commands, or four when late."""
    presses, script = 3, TO_COMMANDS
    for press in range(presses):
        held = "p0 down fire" if press >= presses - late else "p0 fire"
        script += "%d %s\n%d p0\n" % (150 + 30 * press, held, 155 + 30 * press)
    j, shot, _ = run(tmp, name, what, standard[0], script=script)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (COMMANDS, standard[1]), v
    frames(j, standard, least=200)
    sent = v["vcsromFrameMarks"]
    # hello, and a command for each try; the log, one-way, has the answer.
    tries = 2 * (presses + late)
    stats = {k: v["vcsromChannel.stats." + k] for k in (
        "bytes", "frames", "answered", "oneWay", "unknown", "checksum", "gaps", "overruns")}
    assert stats == {"bytes": 6 + 6 + len(COMMAND_TEXT[3]) + 7 * tries, "frames": 2 + tries,
                     "answered": 1 + tries, "oneWay": 1, "unknown": 0, "checksum": 0,
                     "gaps": 0, "overruns": 0}, stats
    assert (v["vcsromInput.sets"], v["vcsromInput.partial"], v["vcsromBanks.strays"],
            v["vcsromPageWork.late"], v["vcsromText.refused"]) == (sent, 0, 0, 0, 0), v
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    lines = list(COMMAND_TEXT)
    lines[6] %= presses + late
    lines[7] %= presses
    lines[10] %= 1 + tries
    colours = COMMAND_COLOURS[standard[0]][int(late > 0)]
    assert png(shot) == written(tmp, name + "-rom", standard[0], standard, 32, lines, colours,
                                drawn_last(j))[1], "not the text"


def check_asked(standard, late=0):
    return lambda tmp: asked(tmp, "asked-%s-%d" % (standard[0], late), APP, standard, late)


def check_slow_start(standard):
    """The channel started after the 2600's first command, which is lost: it asks
    again. And a build ID longer than a line, cut: the longest frame there is."""
    def check(tmp):
        name = "slow-start-" + standard[0]
        j, shot, _ = run(tmp, name, SLOW_START, standard[0], script=TO_COMMANDS)
        v = j["variables"]
        stats = [v["vcsromChannel.stats." + k] for k in ("bytes", "answered", "oneWay", "checksum")]
        assert stats == [6 + 6 + 32, 1, 1, 0], stats
        assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
        lines = list(COMMAND_TEXT)
        lines[3] = "0123456789abcdefghijklmnopqrstuv"
        lines[6], lines[7], lines[10] = lines[6] % 0, lines[7] % 0, lines[10] % 1
        assert png(shot) == written(tmp, name + "-rom", standard[0], standard, 32, lines,
                                    COMMAND_COLOURS[standard[0]][0], drawn_last(j))[1], \
            "not the text"
    return check


def check_twice(standard):
    """The build whose "the count is N" is not safe to do twice."""
    late = must_fail(lambda tmp: asked(tmp, "twice-" + standard[0], TWICE, standard, late=1),
                     "^not the text$")

    def check(tmp):
        asked(tmp, "twice-once-" + standard[0], TWICE, standard)
        late(tmp)
    return check


def snaked(tmp, name, what, standard, crash=None):
    """Snake, reached by the hand-over and played by snake.py for 1,300 frames,
    or until it goes into a wall after `crash`: the picture at the end and in
    one frame of 25 before it, and the sound the 2600 played in each frame."""
    count, tv = 1400, standard[0]
    asked_at = run(tmp, name + "-first", what, tv, script=TO_SNAKE, count=100)[0]
    first = 100 - asked_at["variables"]["vcsromFrameMarks"]
    # A frame shows, and plays, what the frame before it made.
    script, sounds, pictures, game = snake.played(tv, first, 100, crash or count, count - 1, 25)
    saved = {frame: os.path.join(tmp, "%s-%d.png" % (name, frame)) for frame in pictures}
    script += ["%d screenshot %s\n" % at for at in saved.items()]
    script.sort(key=lambda line: int(line.split()[0]))
    j, shot, _ = run(tmp, name, what, tv, script=TO_SNAKE + "".join(script), count=count,
                     trace="0015,0017,0019")
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (SNAKE, standard[1]), v
    frames(j, standard, least=count - 100)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    assert game.score >= 4 and game.state == ("over" if crash else "playing"), vars(game)
    states = ("waiting", "playing", "over")
    assert (states[v["game.state"]], v["game.score"], v["game.length"]) \
        == (game.state, game.score, len(game.body)), (v, vars(game))
    assert png(shot) == fb_drawn(tmp, name + "-rom", standard, *game.picture()), \
        "not the picture at the end"
    compare(tmp, name, standard, first, sounds, pictures, saved)


def compare(tmp, name, standard, first, sounds, pictures, saved):
    """The three bytes the 2600 played in each frame, and the pictures saved."""
    heard = {}
    with open(os.path.join(tmp, name + ".trace")) as f:
        for line in f:
            if not line.startswith("#"):
                _, frame, _, _, kind, _, value, *_ = line.split()
                if kind == "write" and int(frame) > first:
                    heard.setdefault(int(frame), []).append(int(value, 16))
    wrong = [i for i, sound in enumerate(sounds, first + 1) if heard.get(i) != list(sound)]
    assert not wrong, "not the sound, in %d frames from %d" % (len(wrong), wrong[0])
    wrong = [frame for frame, picture in pictures.items()
             if png(saved[frame]) != fb_drawn(tmp, name + "-rom", standard, *picture)]
    assert not wrong, "not the picture, in %d frames from %d" % (len(wrong), wrong[0])


def effected(tmp, name, what, standard):
    """The sound effects' board, reached by the hand-over: each effect to its end
    over the tick, and cut by it with the stick to the right."""
    tv = standard[0]
    asked_at = run(tmp, name + "-first", what, tv, script=TO_EFFECTS, count=100)[0]
    first = 100 - asked_at["variables"]["vcsromFrameMarks"]
    script, sounds, pictures, board, count = effects.board(tv, first, 100, 29)
    saved = {frame: os.path.join(tmp, "%s-%d.png" % (name, frame)) for frame in pictures}
    script += ["%d screenshot %s\n" % at for at in saved.items()]
    script.sort(key=lambda line: int(line.split()[0]))
    j, _, _ = run(tmp, name, what, tv, script=TO_EFFECTS + "".join(script), count=count,
                  trace="0015,0017,0019")
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (EFFECTS, standard[1]), v
    frames(j, standard, least=count - 100)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    compare(tmp, name, standard, first, sounds, pictures, saved)
    assert (v["vcsromEffect.played"], v["vcsromEffect.refused"]) == (board.played, board.refused), v


def check_effects(standard):
    return lambda tmp: effected(tmp, "effects-" + standard[0], APP, standard)


def check_no_priority(standard):
    """The build where the tick cuts every effect."""
    return must_fail(lambda tmp: effected(tmp, "no-priority-" + standard[0], NO_PRIORITY,
                                          standard), "^not the sound, in ")


def check_in_frames(standard):
    """The build whose effects last frames: right on PAL, short on NTSC."""
    name = "in-frames-" + standard[0]
    if standard is PAL:
        return lambda tmp: effected(tmp, name, IN_FRAMES, PAL)
    return must_fail(lambda tmp: effected(tmp, name, IN_FRAMES, NTSC), "^not the sound, in ")


def counted(tmp, name, what, standard):
    """The digits' demo, reached by the hand-over, with its clock put near
    its end: the score and the clock in one frame of 23, and in the last."""
    tv = standard[0]
    asked_at = run(tmp, name + "-first", what, tv, script=TO_DIGITS, count=100)[0]
    first = 100 - asked_at["variables"]["vcsromFrameMarks"]
    script, pictures, game, count = digits.played(tv, first, 23)
    saved = {frame: os.path.join(tmp, "%s-%d.png" % (name, frame)) for frame in pictures}
    script += ["%d screenshot %s\n" % at for at in saved.items()]
    script.sort(key=lambda line: int(line.split()[0]))
    j, _, _ = run(tmp, name, what, tv, script=TO_DIGITS + "".join(script), count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (DIGITS, standard[1]), v
    frames(j, standard, least=count - 100)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    assert game.left() == 0 and game.score > 500, vars(game)
    assert v["demo.score"] == game.score, (v, vars(game))
    wrong = [frame for frame, picture in pictures.items()
             if png(saved[frame]) != fb_drawn(tmp, name + "-rom", standard, *picture)]
    assert not wrong, "not the numbers, in %d frames from %d" % (len(wrong), wrong[0])


def check_digits(standard):
    return lambda tmp: counted(tmp, "digits-" + standard[0], APP, standard)


def check_mirrored(standard):
    """The build that draws each digit from its right to its left."""
    return must_fail(lambda tmp: counted(tmp, "mirrored-" + standard[0], MIRRORED, standard),
                     "^not the numbers, in ")


# Fire's presses, each a frame and how many it lasts, and what is held at the end, with
# the lines it makes (inputtest.c), and its colours, as the text's.
PRESSES = [(103, 12), (121, 1), (125, 2), (140, 15), (160, 1), (163, 1), (166, 1), (180, 8)]
INPUTS_AT = 250
INPUTS_HELD = {
    "pal": (["p0 up fire", "p1 down", "tv bw", "console select"],
            ["Player 0 up   -    -    -   fire", "Player 1  - down   -    -     - ",
             "Console    -   select", "Switches b/w     left B  right B",
             "SWCHA $ED  FIRE $40  SWCHB $%02X"]),
    "ntsc": (["p0 right", "p1 up left fire", "difficulty0 a", "console reset select"],
             ["Player 0  -   -    -  right   - ", "Player 1 up   -  left   -   fire",
              "Console  reset select", "Switches colour  left A  right B",
              "SWCHA $7A  FIRE $80  SWCHB $%02X"]),
}
INPUT_TEST_COLOURS = {"pal": bytes.fromhex("0e2c 5c9c 0e0e d0"),
                      "ntsc": bytes.fromhex("0e1c ccac 0e0e 80")}


def input_tested(tmp, name, what, standard, count=330):
    """The input test, reached by the hand-over: the names and the bytes of what is
    held, the frames, and fire's presses counted in both ways."""
    tv, rate = standard[0], {"pal": 50, "ntsc": 60}[standard[0]]
    held, lines = INPUTS_HELD[tv]
    script = TO_INPUT_TEST + "".join("%d p0 fire\n%d p0\n" % (at, at + long)
                                     for at, long in PRESSES)
    script += "".join("%d %s\n" % (INPUTS_AT, line) for line in held)
    j, shot, _ = run(tmp, name, what, tv, script=script, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (INPUT_TEST, standard[1]), v
    frames(j, standard, least=200)
    sets = v["vcsromInput.sets"]
    assert (sets, v["vcsromInput.partial"], v["vcsromInput.missedFrames"]) \
        == (v["vcsromFrameMarks"], 0, 0), v
    # Its own count of the same presses: the set n is of the run's frame first + n.
    first = count - 1 - sets
    down = {frame for at, long in PRESSES for frame in range(at, at + long)}
    if tv == "pal":
        down |= set(range(INPUTS_AT, count))
    every, late, looked, before = 0, 0, True, True
    drawn_at = 0
    for n in range(1, sets):  # a frame shows what was written before it began
        now = first + n in down
        every += now and not before
        if n % (rate // 10) == 0:
            late += now and not looked
            looked = now
        if n % rate == 0 or n > 1 and now != before or first + n == INPUTS_AT:
            drawn_at = n
        before = now
    assert every > late > 1, (every, late)
    text = ["WHAT YOUR PROGRAM RECEIVES", ""] + lines[:4] \
        + [lines[4] % v["vcsromInput.set.swchb"], "In a byte, a 0 is pressed",
           "Frames %d  missed 0" % drawn_at, "Fire pressed %d times" % every,
           "Seen 10 times a second: %d" % late, "SELECT, let go: one level up"]
    assert png(shot) == written(tmp, name + "-rom", tv, standard, 32, text,
                                INPUT_TEST_COLOURS[tv], drawn_last(j))[1], \
        "not the inputs' text: %s" % text


def check_input_test(standard):
    return lambda tmp: input_tested(tmp, "input-test-" + standard[0], APP, standard)


def check_held_pressed(standard):
    """The build that counts a fire held as a press in every frame."""
    return must_fail(lambda tmp: input_tested(tmp, "held-pressed-" + standard[0], HELD_PRESSED,
                                              standard), "^not the inputs' text")


# settingsdemo.c's colours, and its background is the text's; what is pressed, and the
# list that it leaves; the sector that the lookup table gives, among others'.
SETTING_COLOURS = {"pal": {"white": 0x0E, "gold": 0x2C}, "ntsc": {"white": 0x0E, "gold": 0x1C}}
SETTINGS_PRESSED = ["right", "down", "right", "right", "down", "left", "fire"]
DEFAULTS, CHANGED = ("white", 1, "on"), ("gold", 3, "off")
OTHER_APP, APP_SECTOR = "12345678-1234-4234-9234-123456789abc", 12
SECTOR_WRITES = 17  # an erase, and 16 pages of 256 bytes


def settings_screen(tmp, name, standard, j, values, cursor, said, sector):
    """The demo's screen, made without the app."""
    tv = standard[0]
    names = ["Colour: %s", "Level:  %d", "Sound:  %s"]
    text = ["SETTINGS THAT STAY", ""] \
        + ["%s %s" % (">" if i == cursor else " ", names[i] % values[i]) for i in range(3)] \
        + ["", "Left, right: change  Fire: save", said, sector, "",
           "Booster's TV_STANDARD: " + tv.upper(), "SELECT, let go: one level up"]
    shades = bytes([SETTING_COLOURS[tv][values[0]]] * 3 + [0x0E] * 3 + [TEXT_COLOURS[tv][-1]])
    return written(tmp, name + "-rom", tv, standard, 32, text, shades, drawn_last(j))[1]


def settings_kept(tmp, name, what, standard):
    """Three settings changed and saved, and there after a power-on; the rest of
    the flash as it was; then the power cut before the write, and in it."""
    tv = standard[0]
    path = os.path.join(tmp, name + ".flash")
    image = flash(path, [("BOOT_FEATURE", UUID), ("TV_STANDARD", tv.upper())],
                  sectors=[(OTHER_APP, APP_SECTOR + 1), (UUID, APP_SECTOR)])
    with open(path, "rb") as f:
        before = f.read()
    script = TO_SETTINGS + "".join("%d p0 %s\n%d p0\n" % (120 + 10 * i, press, 124 + 10 * i)
                                   for i, press in enumerate(SETTINGS_PRESSED))
    j, shot, _ = run(tmp, name, what, tv, image, "flash_save=1", "time=1", script=script, count=300)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (SETTINGS, standard[1]), v
    assert v["mdfw.flash_writes"] == SECTOR_WRITES, "flash writes: %d" % v["mdfw.flash_writes"]
    with open(path, "rb") as f:
        after = f.read()
    at = SECTORS_OFFSET + APP_SECTOR * 0x1000
    assert (before[:at], before[at + 0x1000:]) == (after[:at], after[at + 0x1000:]), \
        "written outside the app's sector"
    keys = ["MAGICVERSION", "COLOUR", "LEVEL", "SOUND"]
    values = ["305397761", "gold", "3", "false"]
    for i, (key, value) in enumerate(zip(keys, values)):
        entry = after[at + 127 * i:at + 127 * (i + 1)]
        assert (entry[:30].rstrip(b"\0"), entry[31:].rstrip(b"\0")) \
            == (key.encode(), value.encode()), entry
    assert not any(after[at + 127 * len(keys):at + 0x1000]), "something after the last setting"
    assert (v["vcsromAppSettings.sector"], v["vcsromAppSettings.loaded"],
            v["vcsromAppSettings.writes"], v["vcsromAppSettings.failed"]) \
        == (APP_SECTOR, 0, 1, 0), v
    took = v["vcsromAppSettings.writeUs"]
    assert 64000 <= took < 65000, took
    # The main loop was away for the write; core 1 was not, and the picture stayed.
    assert 3 <= v["vcsromFramesMissed"] <= 5, v
    assert set(j["lines"][100:]) == {standard[2]}, j["lines"]
    assert v["mdfw.dark_reads"] == 0, v
    assert png(shot) == settings_screen(tmp, name, standard, j, CHANGED, 2,
                                        "Saved: switch off, and look",
                                        "Sector %d, in %d ms" % (APP_SECTOR, took // 1000)), \
        "not the saved settings"

    def power_on(step, values, said):
        j, shot, _ = run(tmp, name + step, what, tv, image, script=TO_SETTINGS, count=200)
        assert j["variables"]["mdfw.flash_writes"] == 0, j["variables"]
        assert png(shot) == settings_screen(tmp, name + step, standard, j, values, 0, said,
                                            "In flash, the sector %d" % APP_SECTOR), \
            "%s: not the settings %s" % (step, values)

    power_on("-again", CHANGED, "Read from flash")
    # Another value, and the power cut at the erase: nothing lost.
    script = TO_SETTINGS + "120 p0 right\n124 p0\n130 p0 fire\n134 p0\n"
    run(tmp, name + "-cut", what, tv, image, "flash_save=1", "flash.cut=1", script=script, status=13)
    power_on("-uncut", CHANGED, "Read from flash")
    # After the erase, after the first page, before the last one: they are all
    # lost, never some of them, and the app starts with its defaults.
    for cut in (2, 3, SECTOR_WRITES):
        run(tmp, name + "-cut", what, tv, image, "flash_save=1", "flash.cut=%d" % cut, script=script,
            status=13)
        power_on("-lost", DEFAULTS, "Nothing stored: the defaults")


def check_settings(standard):
    return lambda tmp: settings_kept(tmp, "settings-" + standard[0], APP, standard)


def check_wrong_sector(standard):
    return must_fail(lambda tmp: settings_kept(tmp, "wrong-sector-" + standard[0], WRONG_SECTOR,
                                               standard), "^written outside the app's sector")


def check_every_change(standard):
    return must_fail(lambda tmp: settings_kept(tmp, "every-change-" + standard[0], EVERY_CHANGE,
                                               standard), r"^flash writes: 51$")


def check_no_sector(standard):
    """An app that Booster did not install: its defaults, and no write."""
    def check(tmp):
        name = "no-sector-" + standard[0]
        j, shot, _ = run(tmp, name, APP, standard[0],
                         script=TO_SETTINGS + "120 p0 right\n124 p0\n130 p0 fire\n134 p0\n")
        v = j["variables"]
        assert (v["vcsromAppSettings.sector"], v["mdfw.flash_writes"]) == (0xFFFFFFFF, 0), v
        assert png(shot) == settings_screen(tmp, name, standard, j, ("gold", 1, "on"), 0,
                                            "Not saved", "No sector: Booster gives it"), \
            "not the demo with no sector"
    return check


# What is pressed in the LEDs' demo, and when: up to the last choice and down to
# the first; then VOL on, a flash every second, one at a press, and three blinks
# at a press. Before it all, a stick held since the menu, which is no press.
LEDS_PRESSED = [(104, "up"), (112, "down"), (120, "down"), (150, "down"), (280, "down"), (300, "fire"), (330, "down"),
                (350, "fire")]
LEDS_TEXT = ["THE BOARD'S LEDS", "", "VOL is the app's. Up, down:", "", "  Off", "  On",
             "  A flash every second", "  A flash when you press fire", "> Three blinks when you do",
             "", "EMUL is on, dark for a moment", "every second: the app runs"]


def leds_lit(tmp, name, what, standard):
    """Every change of the two LEDs, at its time, and the demo's screen."""
    tv = standard[0]
    script = TO_LEDS + "62 p0 down\n100 p0\n" + "".join("%d p0 %s\n%d p0\n" % (at, press, at + 4)
                               for at, press in LEDS_PRESSED)
    j, shot, said = run(tmp, name, what, tv, script=script, count=450)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (LEDS, standard[1]), v
    assert v["vcsromFramesMissed"] == 0, "vcsromFramesMissed %d" % v["vcsromFramesMissed"]
    assert set(j["lines"][100:]) == {standard[2]}, j["lines"]
    frame = standard[2] * 76 * 1000 / common.CPU_HZ[tv]  # in ms
    lit = {"EMUL": [], "VOL": []}
    for led, on, at in re.findall(r"(EMUL|VOL) LED (on|off) at ([0-9.]+) ms",
                                  said[said.index("demo %d: " % LEDS):]):
        lit[led].append((on, float(at)))

    def close(at, want, within=2.0):
        assert abs(at - want) <= within, "%.1f ms, not %.1f" % (at, want)

    # EMUL: still on when the demo takes it, then dark 100 ms every second.
    (off, start), (on, again), *beats = lit["EMUL"]
    assert (off, on, v["mdfw.emul_led"]) == ("off", "on", 1), lit["EMUL"]
    close(again, start, 0.1)
    assert len(beats) >= 10 and [b[0] for b in beats] == ["off", "on"] * (len(beats) // 2), beats
    for i, (_, at) in enumerate(beats):
        close(at, start + 1000 * (i // 2 + 1) + 100 * (i % 2))
    # VOL: how long each light is, and when it comes.
    lights = [(at, off - at) for (_, at), (_, off) in zip(lit["VOL"][::2], lit["VOL"][1::2])]
    assert [e[0] for e in lit["VOL"]] == ["on", "off"] * len(lights), lit["VOL"]
    first, long = lights[0]
    close(long, 30 * frame, frame)
    flashing = [at for i, (_, at) in enumerate(beats)
                if i % 2 == 0 and 0 < at - first - long < 130 * frame]
    assert len(flashing) >= 2 and len(lights) == 1 + len(flashing) + 1 + 3, lit
    for (at, long), want in zip(lights[1:], flashing):
        close(at, want, 0.1)
        close(long, 25)
    (pressed, long), *blinks = lights[-4:]
    close(pressed, first + 180 * frame, frame)
    close(long, 25)
    for i, (at, long) in enumerate(blinks):
        close(at, blinks[0][0] + 400 * i)
        close(long, 200)
    close(blinks[0][0], pressed + 50 * frame, frame)
    title = {"pal": 0x2C, "ntsc": 0x1C}[tv]
    shades = bytes([title, 0x0E, 0x0E, 0x0E, 0x0E, title, TEXT_COLOURS[tv][-1]])
    assert png(shot) == written(tmp, name + "-rom", tv, standard, 32, LEDS_TEXT, shades,
                                drawn_last(j))[1], "not the LEDs' screen"


def check_leds(standard):
    return lambda tmp: leds_lit(tmp, "leds-" + standard[0], APP, standard)


def check_waiting_led(standard):
    return must_fail(lambda tmp: leds_lit(tmp, "waiting-led-" + standard[0], WAITING_LED, standard),
                     r"^vcsromFramesMissed [1-9]\d*$")


# What a frame's work may take, in us: the frame, less the 500 its mark may have waited.
BUDGET_US = {"pal": 19556, "ntsc": 16188}
BALL_ROW_US = 6  # emu/timed_balls.c's


def budget_run(tmp, name, what, standard, script, count):
    j, shot, _ = run(tmp, name, what, standard[0], script=TO_BUDGET + script, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (BUDGET, standard[1]), v
    assert abs(v["vcsromBudget.limitUs"] - BUDGET_US[standard[0]]) <= 1, v
    assert set(j["lines"][100:]) == {standard[2]}, j["lines"]  # the console goes on, whatever is late
    return j, v, shot


def check_balls(standard):
    """The demo's picture, by the FPU and in whole numbers, with next to no time taken."""
    def check(tmp):
        tv = standard[0]
        for step, script, count, balls_now, whole, bounded in (
                ("fpu", "120 p0 up\n150 p0\n", 213, 7, False, False),
                ("held", "61 p0 up\n", 180, 5, False, False),  # since the menu
                ("whole", "120 p0 down\n124 p0\n130 p0 left\n134 p0\n140 p0 fire\n144 p0\n", 287,
                 4, True, True)):
            name = "balls-%s-%s" % (step, tv)
            j, v, shot = budget_run(tmp, name, APP, standard, script, count)
            frames(j, standard, least=count - 100)
            assert v["demo.balls"] == balls_now, v
            # On the TV, what was drawn a frame ago; the last frame drew the next.
            cells, colours = balls.picture(tv, balls_now, v["demo.time"] - 2, whole, bounded,
                                           v["demo.shownUs"], v["vcsromBudget.limitUs"])
            assert png(shot) == fb_drawn(tmp, name + "-rom", standard, cells, colours), \
                "not the balls, %s" % step
    return check


def budgeted(tmp, name, what, standard):
    """With a time for each ball: what fits loses no frame, what does not loses some, and
    the same work stopped in time loses none."""
    tv = standard[0]
    row = balls.field(tv) * BALL_ROW_US
    j, v, shot = budget_run(tmp, name + "-fits", what, standard, "100 set demo.balls 20\n", 260)
    assert v["vcsromFramesMissed"] == v["vcsromBudget.over"] == 0, v
    assert abs(v["vcsromBudget.lastUs"] - 20 * row) <= 200, v
    cells, colours = balls.picture(tv, 20, v["demo.time"] - 2, False, False, v["demo.shownUs"],
                                   v["vcsromBudget.limitUs"])
    assert png(shot) == fb_drawn(tmp, name + "-rom", standard, cells, colours), "not the time taken"
    j, v, shot = budget_run(tmp, name + "-late", what, standard, "100 set demo.balls 60\n", 260)
    assert 20 <= v["vcsromBudget.over"] <= v["vcsromFramesMissed"], v
    assert abs(v["vcsromBudget.lastUs"] - 60 * row) <= 500, v
    # The run may end with the next picture half drawn.
    drawn = [fb_drawn(tmp, name + "-rom", standard, *balls.picture(
        tv, 60, v["demo.time"] - back, False, False, v["demo.shownUs"], v["vcsromBudget.limitUs"]))
        for back in (1, 2)]
    assert v["demo.shownUs"] > BUDGET_US[tv] and png(shot) in drawn, "not the time lost"
    # The most balls, and a press when the work is some frames long: from it on, none is lost.
    j, v, shot = budget_run(tmp, name + "-stops", what, standard,
                            "100 set demo.balls 99\n120 p0 fire\n150 p0\n160 set vcsromFramesMissed 0\n"
                            "160 set vcsromBudget.over 0\n170 p0 up\n200 p0\n", 300)
    assert v["demo.balls"] == 99, v
    assert v["vcsromFramesMissed"] == 0, "vcsromFramesMissed %d" % v["vcsromFramesMissed"]
    assert v["vcsromBudget.over"] == 0 and v["vcsromBudget.lastUs"] > BUDGET_US[tv] - 2100, v
    each = (v["vcsromBudget.limitUs"] - 1500) // (99 * BALL_ROW_US) + 1
    cells, colours = balls.picture(tv, 99, v["demo.time"] - 2, False, True, v["demo.shownUs"],
                                   v["vcsromBudget.limitUs"], each, v["demo.row"] - each)
    assert png(shot) == fb_drawn(tmp, name + "-rom", standard, cells, colours), "not every row's turn"


def check_budget(standard):
    return lambda tmp: budgeted(tmp, "budget-" + standard[0], TIMED, standard)


def check_unbounded(standard):
    return must_fail(lambda tmp: budgeted(tmp, "unbounded-" + standard[0], UNBOUNDED, standard),
                     r"^vcsromFramesMissed [1-9]\d*$")


CARD_KEYS = "FIRE:open LEFT:back RIGHT:note"


def carded(tmp, name, what, standard):
    """A folder of this computer as the card: its names, a text file page by page, a
    note written, and the card pulled and put back."""
    tv = standard[0]
    shades = {"pal": b"\x2C\x0E\x0E\x0E\x0E\x9C", "ntsc": b"\x1C\x0E\x0E\x0E\x0E\xAC"}[tv]
    card = os.path.join(tmp, name)
    games = os.path.join(card, "GAMES")
    os.makedirs(games)

    def screen(step, presses, count, text, more="", card=card, background=TEXT_COLOURS[tv][-1]):
        """A run, and `text()`, the screen that the card then has to give."""
        at = "%s-%s" % (name, step)
        script = TO_CARD + "".join("%d p0 %s\n%d p0\n" % (f, does, f + 4) for f, does in presses)
        j, shot, _ = run(tmp, at, what, tv, script=script + more, count=count, card=card)
        v = j["variables"]
        assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (CARD, standard[1]), v
        frames(j, standard, least=count - 100)
        assert png(shot) == written(tmp, at + "-rom", tv, standard, 32, (text() + [""] * 12)[:12],
                                    shades + bytes([background]), drawn_last(j))[1], \
            "not the card's screen: %s" % step

    def names(folder, selected, title, page=0):
        """In the card's own order, which is the folder's here."""
        lines = ["%s %s" % (">" if i == selected else " ",
                            (e + "/" * os.path.isdir(os.path.join(folder, e)))[:30])
                 for i, e in enumerate(os.listdir(folder))]
        return [title] + (lines[page * 10:page * 10 + 10] + [""] * 10)[:10] + [CARD_KEYS]

    def none():
        return ["NO CARD", "", "Put a microSD card in"]

    screen("none", [], 200, none, card=None, background=0)
    # A note, and a second one after a power-on.
    for wrote in (1, 2):
        screen("note-%d" % wrote, [(120, "right")], 200, lambda: names(card, 0, "Written in /MD2600.TXT"))
        with open(os.path.join(card, "MD2600.TXT"), "rb") as f:
            notes = f.read()
        assert re.fullmatch(b"".join(b"Note %5d, {6}[01] s\r\n" % (i + 1) for i in range(wrote)),
                            notes), notes
    os.remove(os.path.join(card, "MD2600.TXT"))
    # A folder of two pages, with the names longer than the screen; into it, eleven down.
    for i in range(14):
        with open(os.path.join(games, "%02d, a name longer than the screen.txt" % i), "w") as f:
            f.write("".join("%d.%d\n" % (i, line) for line in range(14)) + "x" * 40)
    down = [(120, "fire")] + [(130 + 8 * i, "down") for i in range(11)]
    screen("names", down, 260, lambda: names(games, 11, "/GAMES", 1))
    # The file there, its second page: the last line is longer than the screen.
    opened = os.listdir(games)[11]
    screen("file", down + [(230, "fire"), (240, "down"), (250, "down")], 290,
           lambda: [("/GAMES/" + opened)[-32:]]
           + ["%d.%d" % (int(opened[:2]), line) for line in range(10, 14)]
           + ["x" * 32, "x" * 8] + [""] * 4 + ["The end    LEFT:back  Page 2"])
    # And up to the root, by two steps back.
    screen("back", down + [(230, "fire"), (240, "left"), (250, "left")], 290,
           lambda: names(card, 0, "/"))
    screen("pulled", [], 320, none, "150 set emuCardPulled 1\n", background=0)
    screen("put-back", [], 460, lambda: names(card, 0, "/"),
           "150 set emuCardPulled 1\n300 set emuCardPulled 0\n")


def check_card(standard):
    return lambda tmp: carded(tmp, "card-" + standard[0], APP, standard)


def check_forgotten_card(standard):
    return must_fail(lambda tmp: carded(tmp, "forgotten-card-" + standard[0], FORGOTTEN_CARD,
                                        standard), "^not the card's screen: pulled$")


NETWORK = "Café, a name of thirty-two byte"  # as long as one may be
SECRET = "never on the screen"


def radioed(tmp, name, what, standard, says, *options, count=200, joins=1, radio=True,
            network=NETWORK, settings=(), address="10.0.2.15"):
    """The radio's demo with one network, and what it `says` of it: the screen from the
    run's own figures, the state and the address from here."""
    tv = standard[0]
    shades = {"pal": b"\x2C\x0E\x0E\x0E\x9C\x2C", "ntsc": b"\x1C\x0E\x0E\x0E\xAC\x1C"}[tv]
    image = flash(os.path.join(tmp, name + ".flash"), [
        ("BOOT_FEATURE", UUID), ("TV_STANDARD", tv.upper()), ("WIFI_SSID", network),
        ("WIFI_PASSWORD", SECRET), ("WIFI_AUTH", "5")] + list(settings), booster=True, radio=radio)
    j, shot, said = run(tmp, name, what, tv, image, *options, script=TO_RADIO, count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (RADIO, standard[1]), v
    away = (j["ram"][2] | j["ram"][3] << 8) - v["vcsromFrameMarks"]
    assert away == 0, "the main loop was away for %d frames" % away
    frames(j, standard, least=count - 100)
    assert SECRET not in said, "the password in the log"
    assert v["vcsromWifi.joins"] == joins, v
    seconds = v["vcsromFrameMarks"] // (50 if tv == "pal" else 60)
    assert v["radio.second"] == seconds >= (count - 100) // 60, v
    joined = says == "Joined"
    lines = ["THE NETWORK SET UP IN BOOSTER", "", "".join(chr(b) if 32 <= b < 127 else "?" for b in network.encode()), says,
             "Address: " + address if joined else "", "Signal: -61 dBm" if joined else "",
             "Joined in %d ms" % v["vcsromWifi.joinMs"] if joined else "",
             "Joins tried: %d" % joins, "The app goes on: %d s" % seconds, "", "",
             "SELECT: one level up"]
    assert png(shot) == written(tmp, name + "-rom", tv, standard, 32, lines,
                                shades + bytes([TEXT_COLOURS[tv][-1]]), drawn_last(j))[1], \
        "not the radio's screen: %s" % says
    return v


def check_radio(standard):
    def check(tmp):
        name = "radio-" + standard[0]
        v = radioed(tmp, name, APP, standard, "Joined", "wifi_rssi=-61", "wifi_join_ms=400")
        assert 400 <= v["vcsromWifi.joinMs"] < 2000, v
        radioed(tmp, name + "-fixed", APP, standard, "Joined", "wifi_rssi=-61", settings=[
            ("WIFI_DHCP", "false"), ("WIFI_IP", "10.0.2.77"), ("WIFI_NETMASK", "255.255.255.0"),
            ("WIFI_GATEWAY", "10.0.2.2")], address="10.0.2.77")
        radioed(tmp, name + "-joining", APP, standard, "Joining", "wifi_join_ms=20000")
        radioed(tmp, name + "-none", APP, standard, "No network: set it up in Booster", network="",
                joins=0)
        radioed(tmp, name + "-firmware", APP, standard, "No firmware: install Booster",
                radio=False, joins=0)
        radioed(tmp, name + "-nonet", APP, standard, "Not found: trying again", "wifi=nonet")
        radioed(tmp, name + "-fail", APP, standard, "It failed: trying again", "wifi=fail")
        # Ten seconds after the join that failed, another one.
        radioed(tmp, name + "-again", APP, standard, "Wrong password: trying again",
                "wifi=badauth", count=780, joins=2)
    return check


def check_blocking_radio(standard):
    return must_fail(lambda tmp: radioed(tmp, "blocking-wifi-" + standard[0], BLOCKING_WIFI,
                                         standard, "Joined", "wifi_rssi=-61", "wifi_join_ms=1500"),
                     r"^the main loop was away for \d\d frames$")


# fetch.h's states.
GOING, DONE, BAD_URL, NO_HOST, NO_ANSWER, REFUSED, TOO_BIG, CUT, FAILED = range(1, 10)


def network(tmp, name, what, standard, demo, url, room=4096, count=300, script=""):
    """One of the network's demos with its file at `url`: the run, and that the main
    loop was never away."""
    tv, script = standard[0], (TO_NET_PICTURE if demo == NET_PICTURE else TO_NET_TEXT) + script
    image = flash(os.path.join(tmp, name + ".flash"), [
        ("BOOT_FEATURE", UUID), ("TV_STANDARD", tv.upper()), ("WIFI_SSID", "net")],
        booster=True, radio=True)
    j, shot, _ = run(tmp, name, what, tv, image, "url=" + url, "room=%d" % room, script=script,
                     count=count)
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (demo, standard[1]), v
    away = (j["ram"][2] | j["ram"][3] << 8) - v["vcsromFrameMarks"]
    assert away == 0, "the main loop was away for %d frames" % away
    frames(j, standard, least=count - 100)
    return j, shot


def fetched(v):
    return tuple(v["vcsromFetch." + name] for name in ("state", "status", "bytes", "redirects"))


def net_texted(tmp, name, standard, url, says, lines=(), **more):
    """The text's demo, and all its screen: what it `says` of the file, and the file."""
    tv = standard[0]
    j, shot = network(tmp, name, LOCAL_NET, standard, NET_TEXT, url, **more)
    shades = {"pal": b"\x2C\x0E\x0E\x0E\x0E\x9C", "ntsc": b"\x1C\x0E\x0E\x0E\x0E\xAC"}[tv]
    screen = [says] + (list(lines) + [""] * 10)[:10] + ["FIRE: again  SELECT: up a level"]
    assert png(shot) == written(tmp, name + "-rom", tv, standard, 32, screen,
                                shades + bytes([TEXT_COLOURS[tv][-1]]), drawn_last(j))[1], \
        "not the text's screen: %s" % says
    return j["variables"]


def check_net_text(standard):
    """The file over http, and over https with each kind of certificate."""
    def check(tmp):
        with open(os.path.join(netserver.FILES, "hello.txt")) as f:
            text = f.read()
        for kind in ("http", "https", "ecdsa", "sha384"):
            v = net_texted(tmp, "net-%s-%s" % (kind, standard[0]), standard, netserver.url(kind),
                       "Here it is", text.splitlines())
            assert fetched(v) == (DONE, 200, len(text), 0), v
        # Again: by itself ten seconds after a failure, and with fire.
        route = "once-%s-" % standard[0]
        v = net_texted(tmp, "net-again-" + standard[0], standard, netserver.url("https", route),
                   "Here it is", text.splitlines(), count=760)
        assert netserver.asked.count("/" + route + "hello.txt") == 2, netserver.asked
        route = "open-%s?" % standard[0]
        v = net_texted(tmp, "net-fire-" + standard[0], standard, netserver.url("http", "hello.txt?" + route),
               "Here it is", text.splitlines(), count=360, script="250 p0 fire\n256 p0\n")
        assert netserver.asked.count("/hello.txt?" + route + "hello.txt") == 2, netserver.asked
        assert fetched(v) == (DONE, 200, len(text), 0), v
    return check


def check_net_ways(tmp):
    """Every other way that a server may answer, and what the player reads: the redirects,
    and each failure with its reason."""
    big, url = 0x20000, netserver.url
    target = b"relative-redirect-target-payload\n" * 64
    hello = os.path.getsize(os.path.join(netserver.FILES, "hello.txt"))
    for name, where, room, count, right in (
            ("moved", url("http", "302?"), big, 300, (DONE, 200, 65536, 1)),
            ("whole-address", url("https", "301?"), big, 300, (DONE, 200, 65536, 1)),
            ("beside", url("http", "rel?"), 4096, 300, (DONE, 200, len(target), 1)),
            ("to-https", url("http", "tohttps?"), big, 300, (DONE, 200, 65536, 1)),
            ("release", url("https", "o/r/releases/latest/download/"), 4096, 300,
             (DONE, 200, hello, 2)),
            ("query", url("https", "to-query-"), 4096, 300, (DONE, 200, hello, 1)),
            ("same-kind", url("https", "to-same-"), 4096, 300, (DONE, 200, hello, 1)),
            ("kept", url("https", "kept-"), 4096, 300, (DONE, 200, hello, 0)),
            ("kept-moved", url("http", "to-kept-"), 4096, 300, (DONE, 200, hello, 1)),
            ("empty", url("http", "empty-"), 4096, 300, (DONE, 200, 0, 0)),
            ("just-fits", url("https", "file.bin?"), 65536, 300, (DONE, 200, 65536, 0)),
            ("no-length", url("http", "open-"), 4096, 300, (DONE, 200, hello, 0)),
            ("no-length-big", url("https", "open-"), hello - 1, 300, (TOO_BIG, 200, 0, 0))):
        v = network(tmp, "net-" + name, LOCAL_NET, PAL, NET_TEXT, where, room, count)[0]["variables"]
        assert fetched(v) == right, (name, v)
    for name, where, room, count, says, right in (
            ("404", url("http", "fail-404-"), 4096, 300, "The server says no: 404", (REFUSED, 404, 0, 0)),
            ("500", url("https", "fail-500-"), 4096, 300, "The server says no: 500", (REFUSED, 500, 0, 0)),
            ("big", url("https", "file.bin?"), 65535, 300, "Too big", (TOO_BIG, 200, 0, 0)),
            ("cut", url("http", "fail-truncated-"), big, 300, "It ended half way", (CUT, 200, 10000, 0)),
            ("cut-https", url("https", "fail-truncated-"), big, 300, "It ended half way",
             (CUT, 200, 10000, 0)),
            ("cut-small", url("http", "small-"), 4096, 300, "It ended half way", (CUT, 200, 100, 0)),
            ("cut-small-https", url("https", "small-"), 4096, 300, "It ended half way",
             (CUT, 200, 100, 0)),
            ("loop", url("https", "fail-loop-"), 4096, 300, "It failed", (FAILED, 302, 0, 5)),
            ("chunked", url("http", "chunked-"), 4096, 300, "It failed", (FAILED, 200, 0, 0)),
            ("stalled", url("http", "fail-stall-"), big, 940, "It ended half way", (CUT, 200, 1000, 0)),
            ("silent", url("https", "silent-"), 4096, 940, "No answer", (NO_ANSWER, 0, 0, 0)),
            ("nobody", "http://10.0.2.2:9/", 4096, 300, "No answer", (NO_ANSWER, 0, 0, 0)),
            ("not-https", url("http").replace("http", "https"), 4096, 300, "No answer",
             (NO_ANSWER, 0, 0, 0)),
            ("no-host", "http://nobody.invalid/", 4096, 700, "Nobody has that name", (NO_HOST, 0, 0, 0)),
            ("not-http", "ftp://10.0.2.2/", 4096, 300, "Not an address", (BAD_URL, 0, 0, 0)),
            ("not-one", "", 4096, 300, "Not an address", (BAD_URL, 0, 0, 0)),
            ("going", url("https", "late-1-"), 4096, 130, "On its way", (GOING, 0, 0, 0))):
        assert fetched(net_texted(tmp, "net-" + name, PAL, where, says, room=room, count=count)) \
            == right, name
    # Every encrypted connection says which host it wants.
    assert netserver.names and set(netserver.names) == {"10.0.2.2"}, netserver.names


def check_net_picture(standard):
    """The picture, pixel by pixel; and its bar: half of it there, and in red with none."""
    def check(tmp):
        tv = standard[0].upper()
        planet = picture.convert(picture.scaled(os.path.join(netserver.FILES, "planet.png"), 96), tv)
        size = os.path.getsize(os.path.join(netserver.FILES, "planet-pal.bin"))

        def bar(columns, colour):
            rows = [bytes(16)] * 96
            for row in range(44, 52):
                lit = 128 if row in (44, 51) else columns
                rows[row] = ((1 << lit) - 1 << 128 - lit).to_bytes(16, "big")
            return rows, [bytes([colour] * 4)] * 96, 0

        for name, where, right, (pixels, colours, ground) in (
                ("https", netserver.url("https"), (DONE, 200, size, 0), planet),
                ("half", netserver.url("http", "half-"), (GOING, 200, size // 2, 0),
                 bar(size // 2 * 128 // size, 0x0E)),
                ("404", netserver.url("http", "fail-404-"), (REFUSED, 404, 0, 0),
                 bar(0, {"PAL": 0x66, "NTSC": 0x46}[tv])),
                ("other", netserver.url("http", "hello.txt?"),
                 (DONE, 200, os.path.getsize(os.path.join(netserver.FILES, "hello.txt")), 0),
                 bar(128, {"PAL": 0x66, "NTSC": 0x46}[tv]))):
            j, shot = network(tmp, "net-picture-%s-%s" % (name, tv), LOCAL_NET, standard, NET_PICTURE, where)
            assert fetched(j["variables"]) == right, (name, j["variables"])
            bad = bitmap_check.wrong(shot, tv, bitmap_check.lines_of(pixels, colours, tv, 0, False), ground)
            assert bad == 0, "not the picture, %s: %d pixels" % (name, bad)
    return check


def check_blocking_fetch(standard):
    return must_fail(lambda tmp: network(tmp, "blocking-fetch-" + standard[0], BLOCKING_FETCH, standard,
                                         NET_TEXT, netserver.url("http", "late-1-")),
                     r"^the main loop was away for \d\d frames$")


# The connector's pins, 1 to 8, and what the emulator's converter reads on GPIO 40 to
# 47: 41 is not on the connector, and its reading must not show.
PIN_GPIOS = [21, 44, 40, 45, 42, 46, 43, 47]
READINGS = [100, 4000, 1000, 2000, 3000, 4095, 512, 0]


def pinned(tmp, name, what, standard):
    """The expansion pins: what each of them is after the joystick's presses, and what
    it reads, on the whole screen."""
    tv = standard[0]
    shades = {"pal": b"\x2C\x0E\x0E\x0E\x0E\x2C", "ntsc": b"\x1C\x0E\x0E\x0E\x0E\x1C"}[tv]
    kinds = ["pulled down", "pulled up", "analogue", "output"]
    for part, moves in (
            ("start", ""),
            # Pin 1 stays; 2 and 3 analogue, and no more; 4 pulled up; 5 an output, high;
            # 6 one, low.
            ("all", "right fire down right right right down right right down right "
                    "down fire fire down right fire fire fire down"),
            # From the last pin, and back from an output that was high, which is let go.
            ("back", "up fire fire left left left up right fire left")):
        kind, level, cursor, frame, script = [0] * 8, [False] * 8, 0, 130, TO_PINS
        for move in moves.split():
            script += "%d p0 %s\n%d p0\n" % (frame, move, frame + 4)
            frame += 8
            if move in ("up", "down"):
                cursor = (cursor + (1 if move == "down" else -1)) % 8
            elif move == "left":
                kind[cursor] = max(kind[cursor] - 1, 0)
            elif move == "right" and cursor and kind[cursor] < 2:
                kind[cursor] += 1
            elif move == "fire" and cursor:
                kind[cursor], level[cursor] = 3, kind[cursor] == 3 and not level[cursor]
        j, shot, _ = run(tmp, "%s-%s" % (name, part), what, tv,
                         "adc=" + ",".join(map(str, READINGS)), script=script, count=frame + 40)
        v = j["variables"]
        assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (PINS, standard[1]), v
        frames(j, standard, least=frame - 60)
        rows = []
        for i, gpio in enumerate(PIN_GPIOS):
            says = ("%d mV" % (READINGS[gpio - 40] * 3300 // 4095) if kind[i] == 2
                    else "high" if kind[i] == 1 or level[i] and kind[i] == 3 else "low")
            rows.append("%s %d GPIO%d %-12s%s" % (">" if cursor == i else " ", i + 1, gpio, kinds[kind[i]], says))
        screen = ["THE EXPANSION PINS", "Left, right: what a pin is"] + rows \
            + ["Fire: drive it, low or high", "Pin 1 is only read here"]
        assert png(shot) == written(tmp, "%s-%s-rom" % (name, part), tv, standard, 32, screen,
                                    shades + bytes([TEXT_COLOURS[tv][-1]]), drawn_last(j))[1], \
            "not the pins' screen: %s" % part


def check_pins(standard):
    return lambda tmp: pinned(tmp, "pins-" + standard[0], APP, standard)


def check_one_reading(standard):
    return must_fail(lambda tmp: pinned(tmp, "one-reading-" + standard[0], ONE_READING, standard),
                     "^not the pins' screen: all$")


def sampled(tmp, name, what, standard):
    """The samples' drum pad, reached by the hand-over: the level of every line, the
    other channel's sound, and the picture."""
    tv = standard[0]
    asked_at = run(tmp, name + "-first", what, tv, script=TO_SAMPLES, count=100)[0]
    first = 100 - asked_at["variables"]["vcsromFrameMarks"]
    script, played, pad, count = samples.pad(tv, first, 100, 23)
    saved = {frame: os.path.join(tmp, "%s-%d.png" % (name, frame))
             for frame, (_, _, picture) in enumerate(played, first) if picture}
    script += ["%d screenshot %s\n" % at for at in saved.items()]
    script.sort(key=lambda line: int(line.split()[0]))
    j, _, _ = run(tmp, name, what, tv, script=TO_SAMPLES + "".join(script), count=count,
                  trace="0016,0018,0019,001A")
    v = j["variables"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (SAMPLES, standard[1]), v
    frames(j, standard, least=count - 100)
    assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    levels, other = {}, {}
    with open(os.path.join(tmp, name + ".trace")) as f:
        for line in f:
            if not line.startswith("#"):
                _, frame, _, clock, kind, at, value, *_ = line.split()
                if kind == "write" and int(frame) >= first:
                    sample = int(at, 16) == 0x19
                    (levels if sample else other).setdefault(int(frame), []).append(
                        (int(value, 16), int(clock)) if sample else int(value, 16))
    before = samples.BEFORE_ROWS[tv]
    last = [samples.Pad(tv).levels] + [p[0] for p in played]
    wrong = []
    for i, (level, sound, _) in enumerate(played):
        frame = first + i
        # The first lines of a frame play the end of the samples before.
        want = last[i][-before:] + level[:-before]
        assert other.get(frame) == list(sound), "not the other channel's, in frame %d" % frame
        if levels.get(frame) != [(value, 174) for value in want]:
            wrong.append(frame)
    assert not wrong, "not the samples, in %d frames from %d" % (len(wrong), wrong[0])
    compare(tmp, name, standard, first, [], {f: played[f - first][2] for f in saved}, saved)
    assert (v["vcsromSample.frames"], v["vcsromSample.late"], v["vcsromSample.cut"]) \
        == (pad.written, pad.late, pad.cut) and pad.cut and pad.late, (v, pad.written, pad.late, pad.cut)


def check_samples(standard):
    return lambda tmp: sampled(tmp, "samples-" + standard[0], APP, standard)


def check_playing(standard):
    """The build that writes the samples that are playing."""
    return must_fail(lambda tmp: sampled(tmp, "playing-" + standard[0], PLAYING, standard),
                     "^not the samples, in ")


def check_snake(standard, crash=None):
    return lambda tmp: snaked(tmp, "snake-%s%s" % (standard[0], "-crash" if crash else ""), APP,
                              standard, crash)


def check_held(standard):
    """Snake started from the menu with fire, which is never let go: it waits."""
    def check(tmp):
        script = "".join("%d p0 down\n%d p0\n" % (30 + 8 * i, 34 + 8 * i) for i in range(SNAKE - 1))
        j, _, _ = run(tmp, "held-" + standard[0], APP, standard[0], script=script + "86 p0 fire\n")
        v = j["variables"]
        assert (v["vcsromChoice"], v["game.state"]) == (SNAKE, 0), v
    return check


def check_pal_speed(standard):
    """The build that counts PAL's frames on both: right on PAL, fast on NTSC."""
    name = "pal-speed-" + standard[0]
    if standard is PAL:
        return lambda tmp: snaked(tmp, name, PAL_SPEED, PAL)
    return must_fail(lambda tmp: snaked(tmp, name, PAL_SPEED, NTSC), r"'vcsromChoice': 8")


def check_hidden_score(standard):
    """The build whose score goes out for a moment: right at the end."""
    return must_fail(lambda tmp: snaked(tmp, "hidden-" + standard[0], HIDDEN, standard),
                     "^not the picture, in ")


def check_back_from(demo, script, standard):
    """The same from a demo that keeps core 1 at the capture."""
    def check(tmp):
        tv = standard[0]
        name = "back-%s-%s" % (demo, tv)
        image = flash(os.path.join(tmp, name + ".flash"),
                      [("BOOT_FEATURE", UUID), ("TV_STANDARD", tv.upper())], booster=True)
        j, _, _ = run(tmp, name, APP, tv, image, status=JUMPED_TO_BOOSTER,
                      script=script + "200 set vcsromBackToBooster 1\n")
        v = j["variables"]
        assert "0x108001f5" in j["board"]["why"], j["board"]
        assert v["vcsromHandover.triggered"] == 2, v
        # The demo's frames, before it was asked at 200.
        assert set(j["lines"][100:200]) == {standard[2]}, j["lines"]
    return check


def one_up(tmp, name, what, demo, standard, press="board", at=150):
    """A short press of the board's SELECT in a demo, or of the console's: the
    menu, its cursor on the demo left, with no read of a cartridge that serves
    nothing. The joystick stays as `demo` holds it."""
    j, shot, _ = run(tmp, name, what, standard[0],
                     script=demo + "%d %s select\n%d %s\n" % (at, press, at + 10, press))
    v = j["variables"]
    assert v["mdfw.dark_reads"] == 0, "dark reads: %d" % v["mdfw.dark_reads"]
    assert (v["vcsromChoice"], v["vcsromTvStandard"]) == (MENU, standard[1]), v
    assert (v["vcsromHandover.asked"], v["vcsromHandover.triggered"]) == (2, 2), v
    # Steady in the demo and after it; no frames in the hand-over's wait.
    assert set(j["lines"][80:at]) == set(j["lines"][-100:]) == {standard[2]}, j["lines"]
    left = int(re.search(r"vcsromNextChoice (\d+)", demo).group(1))
    assert png(shot) == menu(tmp, name + "-rom", standard, left - 1, j)[1], \
        "not the menu"


def check_one_up(demo, script, standard, press="board", at=150):
    return lambda tmp: one_up(tmp, "up-%s-%s-%s-%d" % (press, demo, standard[0], at), APP, script,
                              standard, press, at)


def check_two_up(standard):
    """Pressed again there: Booster, by its flag. UP and DOWN do nothing."""
    def check(tmp):
        name = "up-two-" + standard[0]
        _, image = settings_flash(tmp, name, standard)
        j, _, _ = run(tmp, name, APP, standard[0], image, status=JUMPED_TO_BOOSTER,
                      script=TO_CAPTURE + "120 board up\n130 board down\n140 board\n"
                             "150 board select\n160 board\n220 board select\n230 board\n")
        v = j["variables"]
        assert "0x108001f5" in j["board"]["why"], j["board"]
        assert (v["vcsromPoweronReason"], v["vcsromHandover.asked"],
                v["vcsromHandover.triggered"], v["mdfw.dark_reads"]) == (FLAG, 3, 3, 0), v
        assert 230 <= len(j["lines"]) < 240, len(j["lines"])
        assert set(j["lines"][80:150]) == set(j["lines"][-40:]) == {standard[2]}, j["lines"]
    return check


def check_no_trigger(standard, script, presses, erased):
    """The program does not leave the cartridge: the app goes on, also after
    the factory reset's erase. `presses`: SELECT's short and long, UP's short
    and DOWN's."""
    def check(tmp):
        name = "no-go-%s-%s" % ("reset" if erased else "up", standard[0])
        path, image = settings_flash(tmp, name, standard)
        j, shot, _ = run(tmp, name, NO_GO, standard[0], image, "flash_save=1", script=script,
                         count=800)
        v = j["variables"]
        with open(path, "rb") as f:
            assert (f.read()[SETTINGS_OFFSET:] == b"\xff" * 0x1000) == erased, "the settings"
        assert (v["vcsromHandover.asked"], v["vcsromHandover.triggered"],
                v["vcsromHandover.timeouts"], v["mdfw.dark_reads"]) == (1, 0, 1, 0), v
        assert tuple(v["vcsromButtons.button[%s" % k] for k in (
            "0].shortPresses", "0].longPresses", "1].shortPresses", "2].shortPresses")) == presses, v
        alone, picture = menu(tmp, name + "-rom", standard, 0, j, count=800)
        assert (j["lines"], png(shot)) == (alone["lines"], picture), "the picture changed"
    return check


def check_bare(standard):
    """The build that reboots with no hand-over: the 6507 reads a cartridge
    that serves nothing. What it does after that is luck: it may start again,
    or run wild until the emulator stops it."""
    def check(tmp):
        name = "bare-" + standard[0]
        try:
            one_up(tmp, name, BARE, TO_CAPTURE, standard)
        except AssertionError as e:
            with open(os.path.join(tmp, name + ".json")) as f:
                v = json.load(f)["variables"]
            assert re.match(r"dark reads: |status \d+, not 0", str(e)) \
                and v["mdfw.dark_reads"] > 0 and v["vcsromHandover.asked"] == 1, \
                "failed for another reason: %s" % e
            return
        raise AssertionError("the build that reboots with no hand-over passed")
    return check


def check_fault(tmp):
    """The build with a fault serves PAL, and fails the NTSC check for that."""
    served(tmp, "fault-pal", FAULTY, PAL)
    must_fail(lambda t: served(t, "fault-ntsc", FAULTY, NTSC), "^vcsromTvStandard 0$")(tmp)


def check_blocking(standard):
    """The build whose main loop stops for 25 ms at each mark misses frames,
    and fails for that."""
    return must_fail(lambda tmp: served(tmp, "blocking-" + standard[0], BLOCKING, standard),
                     r"^vcsromFramesMissed [1-9]\d*$")


UP_DOWN_SELECT = ("60 board up\n70 board\n80 board down\n90 board\n"
                  "100 board select\n110 board\n")
CHECKS = common.CHECKS + [
    ("PAL served", check_served(PAL)),
    ("NTSC served", check_served(NTSC)),
    ("no TV_STANDARD, NTSC console: PAL", check_setting("tv-absent", None, PAL, "ntsc")),
    ("TV_STANDARD empty, NTSC console: PAL", check_setting("tv-empty", "", PAL, "ntsc")),
    ("TV_STANDARD unknown, NTSC console: PAL", check_setting("tv-unknown", "SECAM", PAL, "ntsc")),
    ("TV_STANDARD NTSC, PAL console: NTSC", check_setting("tv-other", "NTSC", NTSC, "pal")),
    ("the hand-over into its demo, PAL", check_handover(PAL)),
    ("the hand-over into its demo, NTSC", check_handover(NTSC)),
    ("the menu: every demo, and Booster, PAL", check_menu(PAL)),
    ("the menu: every demo, and Booster, NTSC", check_menu(NTSC)),
    ("the build whose fire starts another demo, PAL", check_wrong_entry(PAL)),
    ("the build whose fire starts another demo, NTSC", check_wrong_entry(NTSC)),
    ("the console's SELECT in the inputs: the menu, PAL",
     check_one_up("input", TO_INPUT, PAL, "console")),
    ("the console's SELECT in the inputs: the menu, NTSC",
     check_one_up("input", TO_INPUT, NTSC, "console")),
    ("the console's SELECT in the text: the menu, PAL",
     check_one_up("text", TO_TEXT, PAL, "console")),
    ("the console's SELECT in the text: the menu, NTSC",
     check_one_up("text", TO_TEXT, NTSC, "console")),
    ("SELECT in the hand-over's demo: the menu, PAL", check_one_up("hand", TO_HAND, PAL)),
    ("SELECT in the hand-over's demo: the menu, NTSC", check_one_up("hand", TO_HAND, NTSC)),
    ("SELECT before that demo reads the go word: the menu, PAL",
     check_one_up("hand", TO_HAND, PAL, at=90)),
    ("SELECT before that demo reads the go word: the menu, NTSC",
     check_one_up("hand", TO_HAND, NTSC, at=90)),
    ("the capture: a command a frame, the colours back, PAL", check_captured(PAL)),
    ("the capture: a command a frame, the colours back, NTSC", check_captured(NTSC)),
    ("back to Booster from the capture, PAL", check_back_from("capture", TO_CAPTURE, PAL)),
    ("back to Booster from the capture, NTSC", check_back_from("capture", TO_CAPTURE, NTSC)),
    ("the inputs: a set a frame, each bit both ways, the bands, PAL", check_inputs(PAL)),
    ("the inputs: a set a frame, each bit both ways, the bands, NTSC", check_inputs(NTSC)),
    ("back to Booster from the inputs, PAL", check_back_from("input", TO_INPUT, PAL)),
    ("back to Booster from the inputs, NTSC", check_back_from("input", TO_INPUT, NTSC)),
    ("the banks: a band from each, the page work in time, PAL", check_banked(PAL)),
    ("the banks: a band from each, the page work in time, NTSC", check_banked(NTSC)),
    ("back to Booster from the banks, PAL", check_back_from("banks", TO_BANKS, PAL)),
    ("back to Booster from the banks, NTSC", check_back_from("banks", TO_BANKS, NTSC)),
    ("SELECT in the banks: the menu, PAL", check_one_up("banks", TO_BANKS, PAL)),
    ("SELECT in the banks: the menu, NTSC", check_one_up("banks", TO_BANKS, NTSC)),
] + [
    ("the text: %d columns%s, %s" % (columns, what, standard[0].upper()),
     check_text(count, columns, standard))
    for count, columns, what in ((250, 32, ", a frame"), (251, 32, ", the next"), (320, 12, ""))
    for standard in (PAL, NTSC)
] + [
    ("the text with the main loop stopped at every frame, PAL", check_blocked(290, 12, PAL)),
    ("the text with the main loop stopped at every frame, NTSC", check_blocked(290, 32, NTSC)),
    ("the build whose players do not follow the text's width, PAL", check_stale(PAL)),
    ("the build whose players do not follow the text's width, NTSC", check_stale(NTSC)),
    ("back to Booster from the text, PAL", check_back_from("text", TO_TEXT, PAL)),
    ("back to Booster from the text, NTSC", check_back_from("text", TO_TEXT, NTSC)),
    ("SELECT in the text: the menu, PAL", check_one_up("text", TO_TEXT, PAL)),
    ("SELECT in the text: the menu, NTSC", check_one_up("text", TO_TEXT, NTSC)),
] + [
    ("the text on one page: %d columns%s, %s" % (columns, what, standard[0].upper()),
     check_page(count, columns, standard))
    for count, columns, what in ((250, 32, ", a frame"), (251, 32, ", the next"), (320, 12, ""))
    for standard in (PAL, NTSC)
] + [
    ("the text on one page: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("the build that writes it too late, ", check_late_page),
        ("SELECT, to the menu, ", lambda s: check_one_up("page", TO_PAGE, s)),
        ("back to Booster, ", lambda s: check_back_from("page", TO_PAGE, s)))
] + [
    ("the streamed text: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("a frame, ", lambda s: check_stream(300, s)),
        ("the next, ", lambda s: check_stream(301, s)),
        ("with the main loop stopped at every frame, ",
         lambda s: check_stream(290, s, blocked=True)),
        ("the build that writes a piece too late, ", check_late_piece),
        ("the build that never writes a piece, ", check_skipped_piece),
        ("SELECT, to the menu, ", lambda s: check_one_up("stream", TO_STREAM, s)),
        ("back to Booster, ", lambda s: check_back_from("stream", TO_STREAM, s)))
] + [
    ("the sound effects: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("each one, heard and cut, ", check_effects),
        ("the build where nothing matters more, ", check_no_priority),
        ("the build that counts frames, ", check_in_frames),
        ("SELECT, to the menu, ", lambda s: check_one_up("effects", TO_EFFECTS, s)),
        ("back to Booster, ", lambda s: check_back_from("effects", TO_EFFECTS, s)))
] + [
    ("the samples: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("every line's, and the other channel, ", check_samples),
        ("the build that writes what is playing, ", check_playing),
        ("SELECT, to the menu, ", lambda s: check_one_up("samples", TO_SAMPLES, s)),
        ("back to Booster, ", lambda s: check_back_from("samples", TO_SAMPLES, s)))
] + [
    ("the digits: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("a score, and a clock to its end, ", check_digits),
        ("the build that mirrors them, ", check_mirrored),
        ("SELECT, to the menu, ", lambda s: check_one_up("digits", TO_DIGITS, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("digits", TO_DIGITS, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("digits", TO_DIGITS, s)))
] + [
    ("the input test: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("the names, the bytes and the presses, ", check_input_test),
        ("the build that takes a held fire for presses, ", check_held_pressed),
        ("SELECT, to the menu, ", lambda s: check_one_up("input-test", TO_INPUT_TEST, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("input-test", TO_INPUT_TEST, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("input-test", TO_INPUT_TEST, s)))
] + [
    ("the settings: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("saved, there after a power-on, and the power cut, ", check_settings),
        ("an app with no sector, ", check_no_sector),
        ("the build that writes in its neighbour's, ", check_wrong_sector),
        ("the build that writes at every change, ", check_every_change),
        ("SELECT, to the menu, ", lambda s: check_one_up("settings", TO_SETTINGS, s)),
        ("back to Booster, ", lambda s: check_back_from("settings", TO_SETTINGS, s)))
] + [
    ("the LEDs: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("each light, at its time, ", check_leds),
        ("the build that waits for a flash's end, ", check_waiting_led),
        ("SELECT, to the menu, ", lambda s: check_one_up("leds", TO_LEDS, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("leds", TO_LEDS, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("leds", TO_LEDS, s)))
] + [
    ("the microSD card: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("its names, a file, a note, and pulled and put back, ", check_card),
        ("the build that forgets it, ", check_forgotten_card),
        ("SELECT, to the menu, ", lambda s: check_one_up("card", TO_CARD, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("card", TO_CARD, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("card", TO_CARD, s)))
] + [
    ("the radio: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("its join, and what may stop it, ", check_radio),
        ("the build that waits for the join, ", check_blocking_radio),
        ("SELECT, to the menu, ", lambda s: check_one_up("radio", TO_RADIO, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("radio", TO_RADIO, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("radio", TO_RADIO, s)))
] + [
    ("the network: every way to answer, PAL", check_net_ways)
] + [
    ("the network: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("a text, http and https, ", check_net_text),
        ("a picture, and its bar, ", check_net_picture),
        ("the build that waits for the file, ", check_blocking_fetch),
        ("SELECT in the text, to the menu, ", lambda s: check_one_up("net-text", TO_NET_TEXT, s)),
        ("SELECT in the picture, to the menu, ",
         lambda s: check_one_up("net-picture", TO_NET_PICTURE, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("net-text", TO_NET_TEXT, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("net-text", TO_NET_TEXT, s)))
] + [
    ("the expansion pins: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("what each is and reads, ", check_pins),
        ("the build that reads only one, ", check_one_reading),
        ("SELECT, to the menu, ", lambda s: check_one_up("pins", TO_PINS, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("pins", TO_PINS, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("pins", TO_PINS, s)))
] + [
    ("the time budget: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("the balls, by the FPU and in whole numbers, ", check_balls),
        ("what fits, what does not, and what stops in time, ", check_budget),
        ("the build that never stops, ", check_unbounded),
        ("SELECT, to the menu, ", lambda s: check_one_up("budget", TO_BUDGET, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("budget", TO_BUDGET, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("budget", TO_BUDGET, s)))
] + [
    ("the bitmap: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("the picture, ", check_landscape),
        ("with the main loop stopped at every frame, ",
         lambda s: check_landscape(s, 290, blocked=True)),
        ("the drawing, two frames each, ", check_drawing),
        ("the picture again, after it, ", lambda s: check_landscape(s, 60 + 2 * SCENE * 60 + 60)),
        ("the build that writes a piece too late, ", check_late_bitmap),
        ("the build that swaps the groups' colours, ", check_swapped),
        ("SELECT, to the menu, ", lambda s: check_one_up("bitmap", TO_BITMAP, s)),
        ("back to Booster, ", lambda s: check_back_from("bitmap", TO_BITMAP, s)))
] + [
    ("the framebuffer: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("a whole picture every frame, ", check_framed),
        ("torn in the middle with fire held, ", lambda s: check_framed(s, fire=True)),
        ("the build that copies too late, ", check_late_copy),
        ("SELECT, to the menu, ", lambda s: check_one_up("fb", TO_FB, s)),
        ("the console's SELECT, to the menu, ", lambda s: check_one_up("fb", TO_FB, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("fb", TO_FB, s)))
] + [
    ("the commands: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("hello and three presses, ", check_asked),
        ("a press with late answers, ", lambda s: check_asked(s, late=1)),
        ("the build whose safe command is not, ", check_twice),
        ("a channel that starts late, and a long answer, ", check_slow_start),
        ("SELECT, to the menu, ", lambda s: check_one_up("commands", TO_COMMANDS, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("commands", TO_COMMANDS, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("commands", TO_COMMANDS, s)))
] + [
    ("Snake: " + what + standard[0].upper(), check(standard))
    for standard in (PAL, NTSC)
    for what, check in (
        ("a game, its picture and its sound, ", check_snake),
        ("a crash, ", lambda s: check_snake(s, crash=1150)),
        ("fire held since the menu is no start, ", check_held),
        ("the build that counts PAL's frames, ", check_pal_speed),
        ("the build that hides the score while it eats, ", check_hidden_score),
        ("SELECT, to the menu, ", lambda s: check_one_up("snake", TO_SNAKE, s)),
        ("the console's SELECT, to the menu, ",
         lambda s: check_one_up("snake", TO_SNAKE, s, "console")),
        ("back to Booster, ", lambda s: check_back_from("snake", TO_SNAKE, s)))
] + [
    ("SELECT in the capture: the menu, PAL", check_one_up("capture", TO_CAPTURE, PAL)),
    ("SELECT in the inputs: the menu, PAL", check_one_up("input", TO_INPUT, PAL)),
    ("SELECT twice: Booster, PAL", check_two_up(PAL)),
    ("the reset asked over SWD, PAL",
     check_reset("asked", TO_CAPTURE + "150 set vcsromSelectAsk 2\n", NO_SETTINGS, 150, PAL)),
    ("SELECT with no trigger: nothing changes, PAL",
     check_no_trigger(PAL, UP_DOWN_SELECT, (1, 0, 1, 1), False)),
    ("SELECT held 10 s with no trigger: the app goes on, PAL",
     check_no_trigger(PAL, "60 board select\n", (0, 1, 0, 0), True)),
    ("the build that reboots with no hand-over, PAL", check_bare(PAL)),
    ("SELECT in the capture: the menu, NTSC", check_one_up("capture", TO_CAPTURE, NTSC)),
    ("SELECT in the inputs: the menu, NTSC", check_one_up("input", TO_INPUT, NTSC)),
    ("SELECT twice: Booster, NTSC", check_two_up(NTSC)),
    ("the reset asked over SWD, NTSC",
     check_reset("asked", TO_CAPTURE + "150 set vcsromSelectAsk 2\n", NO_SETTINGS, 150, NTSC)),
    ("SELECT with no trigger: nothing changes, NTSC",
     check_no_trigger(NTSC, UP_DOWN_SELECT, (1, 0, 1, 1), False)),
    ("SELECT held 10 s with no trigger: the app goes on, NTSC",
     check_no_trigger(NTSC, "60 board select\n", (0, 1, 0, 0), True)),
    ("the build that reboots with no hand-over, NTSC", check_bare(NTSC)),
    ("the build that always serves PAL fails", check_fault),
    ("the build that blocks its main loop misses frames, PAL", check_blocking(PAL)),
    ("the build that blocks its main loop misses frames, NTSC", check_blocking(NTSC)),
    ("the build that sends a stray byte gets no answer, PAL", check_stray(PAL)),
    ("the build that sends a stray byte gets no answer, NTSC", check_stray(NTSC)),
    ("the build whose index crosses a page sends no whole set, PAL", check_crossing(PAL)),
    ("the build whose index crosses a page sends no whole set, NTSC", check_crossing(NTSC)),
] + [
    (what + ", " + standard[0].upper(), check_banks_fault(name, build, said, standard))
    for what, name, build, said in (
        ("the build that writes a hotspot fights the bus", "written", WRITTEN,
         r"^status 11, not 0:[\s\S]*the 6507 wrote to \$FFF5, which the board drives"),
        ("the build whose page work is too long switches late", "slow", SLOW,
         r"^late page works: [1-9]\d*$"))
    for standard in (PAL, NTSC)
]

# The source each fault replaces, the one with it, and the build it makes.
FAULTS = [
    ("rp/src/tvsetting.c", "emu/always_pal.c", FAULTY),
    ("rp/src/frame.c", "emu/blocking_loop.c", BLOCKING),
    ("rp/src/main.c", "emu/stray_byte.c", STRAY),
    ("rp/src/main.c", "emu/crossing_index.c", CROSSING),
    ("rp/src/main.c", "emu/bare_reboot.c", BARE),
    ("rp/src/main.c", "emu/written_hotspot.c", WRITTEN),
    ("rp/src/banksdemo.c", "emu/slow_page_work.c", SLOW),
    ("rp/src/text.c", "emu/stale_setup.c", STALE),
    ("rp/src/menu.c", "emu/wrong_entry.c", WRONG),
    ("rp/src/fbdemo.c", "emu/late_copy.c", LATE),
    ("rp/src/commanddemo.c", "emu/counts_twice.c", TWICE),
    ("rp/src/snake.c", "emu/pal_speed.c", PAL_SPEED),
    ("rp/src/snake.c", "emu/hidden_score.c", HIDDEN),
    ("rp/src/effect.c", "emu/no_priority.c", NO_PRIORITY),
    ("rp/src/effect.c", "emu/effect_in_frames.c", IN_FRAMES),
    ("rp/src/sample.c", "emu/playing_samples.c", PLAYING),
    ("rp/src/digits.c", "emu/mirrored_digits.c", MIRRORED),
    ("rp/src/inputtest.c", "emu/held_is_pressed.c", HELD_PRESSED),
    ("rp/src/channel.c", "emu/slow_start.c", SLOW_START),
    ("rp/src/main.c", "emu/no_go_word.c", NO_GO),
    ("rp/src/textpagedemo.c", "emu/late_page.c", LATE_PAGE),
    ("rp/src/text.c", "emu/late_piece.c", LATE_PIECE),
    ("rp/src/text.c", "emu/skipped_piece.c", SKIPPED_PIECE),
    ("rp/src/bitmap.c", "emu/late_bitmap.c", LATE_BITMAP),
    ("rp/src/bitmap.c", "emu/swapped_groups.c", SWAPPED),
    ("rp/src/appsettings.c", "emu/wrong_sector.c", WRONG_SECTOR),
    ("rp/src/appsettings.c", "emu/saves_every_change.c", EVERY_CHANGE),
    ("rp/src/leds.c", "emu/waiting_led.c", WAITING_LED),
    ("rp/src/budgetdemo.c", "emu/timed_balls.c", TIMED),
    ("rp/src/budgetdemo.c", "emu/unbounded_balls.c", UNBOUNDED),
    ("rp/src/carddemo.c", "emu/forgotten_card.c", FORGOTTEN_CARD),
    ("rp/src/wifi.c", "emu/blocking_wifi.c", BLOCKING_WIFI),
    ("rp/src/netdemo.c", "emu/local_net.c", LOCAL_NET),
    ("rp/src/netdemo.c", "emu/blocking_fetch.c", BLOCKING_FETCH),
    ("rp/src/pmod.c", "emu/one_reading.c", ONE_READING),
]

if __name__ == "__main__":
    build(FAULTS)
    sys.exit(check_all("app_test", CHECKS))
