#!/usr/bin/env python3
"""The app on emuMD2600, with no board: its own main() starts, serves each TV
standard's ROM, hands the console over and refuses to start as it should.

    make emu-check

builds mdfw.ini's .mdfw and runs it in emuMD2600's Stella with no window, for
PAL and NTSC, then eleven builds with one fault each, which must fail:
emu/always_pal.c the NTSC check, emu/blocking_loop.c the frames' one,
emu/stray_byte.c the capture's, emu/crossing_index.c the inputs',
emu/bare_reboot.c SELECT's, emu/written_hotspot.c and emu/slow_page_work.c the
banks', emu/stale_setup.c the text's, emu/wrong_entry.c the menu's, emu/late_copy.c the
framebuffer's, emu/counts_twice.c the command channel's. One more, emu/slow_start.c, must pass. Exit 0 when every check passes. A pass says nothing about
timing, nor about the bus engine, which is emuMD2600's model (docs/verification.md).

Started from emuMD2600 (github.com/sidecartridge/emuMD2600)
tests/md2600-template/template_test.py at v1.0.0, GPL-3.0-or-later; its
run_test.py's helpers are used from the submodule.
"""

import configparser
import json
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.realpath(__file__))))
EMU = os.path.join(REPO, "emu", "emumd2600")
OUT = os.path.join(REPO, "build", "emu")
INI = os.path.join(REPO, "mdfw.ini")
if not os.path.isfile(os.path.join(EMU, "tools", "mdfw")):
    sys.exit("app_test: emuMD2600 is missing. Get it with:\n"
             "  git submodule update --init emu/emumd2600")
sys.path.insert(0, os.path.join(EMU, "tests"))
from run_test import MDFW, check_all, png  # noqa: E402
sys.path.insert(0, os.path.join(REPO, "target", "atari2600"))
import txttool  # noqa: E402

APP = os.path.join(OUT, "app.mdfw")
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
SLOW_START = os.path.join(OUT, "slow-start.mdfw")
NO_GO = os.path.join(OUT, "no-go-word.mdfw")
UUID = re.search(r"^uuid = (\S+)", open(INI).read(), re.M).group(1)

# The standards: vcsromTvStandard, the lines of a frame, the frame marks a
# second, and the hand-over test ROM's header and array.
PAL = ("pal", 0, 312, (50, 51), "hand_firmware.h", "hand_rom")
NTSC = ("ntsc", 1, 262, (59, 60, 61), "hand_ntsc_firmware.h", "hand_ntsc_rom")
CPU_HZ = {"pal": 1182298, "ntsc": 1193182}
SCREEN_COLOUR_OFFSET = 0x04E  # handrom.asm's
# The menu's list (demos.c, menu.c), and its colours, as the text's below.
DEMOS = ["The hand-over", "The capture", "The input windows", "Bank switching", "Text",
         "The framebuffer", "The command channel"]
MENU, HAND, CAPTURE, INPUT, BANKED, TEXT, FRAMEBUFFER, COMMANDS = range(8)
MENU_ROWS = 8  # of a page
MENU_COLOURS = {"pal": bytes.fromhex("2c0e 0e0e 0e9c d0"),
                "ntsc": bytes.fromhex("1c0e 0e0e 0eac 80")}
# capturerom.asm: its colours, a band each, and the lines they fill.
RAINBOW = {
    "pal": bytes.fromhex("2848 6888 a8c8 d8b8 9878 5838"),
    "ntsc": bytes.fromhex("1828 3848 5868 7888 98a8 b8c8"),
}
BANDS = 12
VISIBLE_LINES = {"pal": 228, "ntsc": 192}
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
TEXT_BACKGROUND, TEXT_SETUP = 0xEF3, 0xEF8
TO_FB = "60 set vcsromNextChoice 6\n60 set vcsromHandoverAsk 1\n"
# fbrom.asm's rows; fbdemo.c's colours are HUES, then the meter's when
# the copy is late, and its scale's.
FB_ROWS = {"pal": 113, "ntsc": 95}
FB_LATE, FB_SCALE = {"pal": 0x66, "ntsc": 0x46}, 0x06
TO_COMMANDS = "60 set vcsromNextChoice 7\n60 set vcsromHandoverAsk 1\n"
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
# SELECT held from frame 60: the reset's frame, 10 s later.
HELD_FRAMES = {"pal": 558, "ntsc": 657}
RUN_APP, SELECT_HELD, FLAG, NO_SETTINGS = 0, 1, 2, 3  # poweron_reason_t
NO_BOOSTER = 1  # STARTUP_NO_BOOSTER
JUMPED_TO_BOOSTER, STOPPED = 10, 6  # mdfw run's exit statuses

# The flash (docs/booster.md): Booster's image and its settings' sector.
BOOSTER_OFFSET, SETTINGS_OFFSET = 0x800000, 0xFFF000
BOOSTER_VECTORS = (0x20082000).to_bytes(4, "little") + (0x108001F5).to_bytes(4, "little")


def flash(path, settings=None, booster=False):
    """A flash image: Booster's first two vectors, and its settings."""
    image = bytearray(b"\xff" * 0x1000000)
    if booster:
        image[BOOSTER_OFFSET:BOOSTER_OFFSET + 8] = BOOSTER_VECTORS
    if settings is not None:
        at = SETTINGS_OFFSET
        for key, value in [("MAGICVERSION", "305397761")] + settings:
            entry = key.encode().ljust(30, b"\0") + b"\1" + value.encode().ljust(96, b"\0")
            image[at:at + len(entry)] = entry
            at += len(entry)
    with open(path, "wb") as f:
        f.write(image)
    return "flash=" + path


def run(tmp, name, what, tv, *options, script=None, status=0, count=300):
    """One run with no window: its report, its last picture and what it said."""
    report, shot = os.path.join(tmp, name + ".json"), os.path.join(tmp, name + ".png")
    cmd = [MDFW, "run", "--headless", "--timeout", "120", "--tv", tv, "--frames", str(count),
           "--report", report, "--screenshot", shot]
    if script:
        with open(os.path.join(tmp, name + ".txt"), "w") as f:
            f.write(script)
        cmd += ["--script", f.name]
    for option in options:
        cmd += ["-O", option]
    r = subprocess.run(cmd + [what], cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True, errors="replace")
    assert r.returncode == status, "status %d, not %d:\n%s" % (r.returncode, status, r.stdout)
    with open(report) as f:
        return json.load(f), shot, r.stdout


def firmware(header, array, size):
    """A ROM as the app has it, from its header."""
    with open(os.path.join(REPO, "rp", "src", "include", header)) as f:
        text = re.sub(r"//.*|/\*.*?\*/", "", f.read())
    body = re.search(array + r"\[[^=]*=\s*\{([^}]*)\}", text).group(1)
    data = bytearray(int(b, 0) for b in body.replace(",", " ").split())
    assert len(data) == size, len(data)
    return data


def rom(tmp, name, standard, console, colour=None, count=300):
    """The hand-over test ROM run by itself, with no app, its screen in
    `colour` when there is one: its frames' lines and its last picture."""
    data = firmware(*standard[4:6], 4096)
    if colour is not None:
        data[SCREEN_COLOUR_OFFSET] = colour
    path = os.path.join(tmp, name + ".bin")
    with open(path, "wb") as f:
        f.write(data)
    j, shot, _ = run(tmp, name, path, console, count=count)
    return j["lines"], png(shot)


def frames(j, standard, least=295):
    """The board followed the console's frames one by one: as many as the ROM
    counted in its own RAM ($82-$83), of the standard's length."""
    v = j["variables"]
    assert v["vcsromFramesMissed"] == 0, "vcsromFramesMissed %d" % v["vcsromFramesMissed"]
    counted = j["ram"][2] | j["ram"][3] << 8
    assert v["vcsromFrameMarks"] == counted >= least, (v, counted)
    assert v["vcsromFrameRate"] in standard[3], v
    length = standard[2] * 76 * 1000000 / CPU_HZ[standard[0]]
    assert abs(v["vcsromFrameUs"] - length) <= 5, (v, length)


def served(tmp, name, what, standard, *options, console=None):
    """The app starts and serves `standard`'s menu, in a console of the same
    standard or of `console`'s."""
    tv, number, lines = standard[:3]
    console = console or tv
    j, shot, _ = run(tmp, name, what, console, *options)
    v = j["variables"]
    assert v["vcsromTvStandard"] == number, "vcsromTvStandard %d" % v["vcsromTvStandard"]
    assert (v["vcsromLive"], v["vcsromPoweronReason"], v["vcsromStartupError"]) \
        == (1, RUN_APP, 0), v
    # The 6507's first reads are its reset vector's; the EMUL LED is on.
    assert (v["vcsromFirstAddr[0]"], v["vcsromFirstAddr[1]"]) == (0xFFC, 0xFFD), v
    assert (v["vcsromChoice"], v["mdfw.emul_led"], v["vcsromFailMarks"]) == (MENU, 1, 0), v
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
    def check(tmp):
        try:
            started(tmp, "wrong-" + standard[0], WRONG, standard, 2)
        except AssertionError as e:
            assert str(e) == "The input windows: demo 2 served", \
                "failed for another reason: %s" % e
            return
        raise AssertionError("the build with the fault passed")
    return check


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


def drawn(tmp, name, standard, rows, cells=None):
    """The picture of `rows`, each a colour and its lines, from the first
    visible line to the last, made without the demos' ROMs: a colour's lines
    are those of the hand-over test ROM in that colour. With `cells`, a list for
    each line, those that are 0 are black."""
    bright = RAINBOW[standard[0]][0]
    seen = {colour: rom(tmp, name, standard, standard[0], colour, count=60)[1]
            for colour in {bright} | {colour for colour, _ in rows}}
    width, height, pixels = seen[bright]
    row = width * 3
    visible = [y for y in range(height) if max(pixels[y * row:(y + 1) * row]) > 16]
    colours = [colour for colour, tall in rows for _ in range(tall)]
    assert len(visible) == VISIBLE_LINES[standard[0]] == len(colours), \
        (len(visible), len(colours))
    out = bytearray(pixels)
    for line, (y, colour) in enumerate(zip(visible, colours)):
        out[y * row:(y + 1) * row] = seen[colour][2][y * row:(y + 1) * row]
        for column, lit in enumerate(cells[line] if cells else ()):
            if not lit:
                wide = row // len(cells[line])
                at = y * row + column * wide
                out[at:at + wide] = seen[0][2][at:at + wide]
    return width, height, bytes(out)


def check_captured(standard):
    return lambda tmp: captured(tmp, "capture-" + standard[0], APP, standard)


def check_stray(standard):
    """The build whose program sends a byte it does not mean to: the board
    drops every command, and the screen is black."""
    def check(tmp):
        try:
            captured(tmp, "stray-" + standard[0], STRAY, standard)
        except AssertionError as e:
            assert str(e) == "wrong checksums, $84 (SHOWN) $00", \
                "failed for another reason: %s" % e
            return
        raise AssertionError("the build that sends a stray byte passed")
    return check


def check_back(tmp):
    """Back to Booster with the console running: handed over, then the jump."""
    image = flash(os.path.join(tmp, "back.flash"), [("BOOT_FEATURE", UUID)], booster=True)
    j, _, _ = run(tmp, "back", APP, "pal", image, script="60 set vcsromBackToBooster 1\n",
                     status=JUMPED_TO_BOOSTER)
    assert "0x108001f5" in j["board"]["why"], j["board"]
    assert j["variables"]["vcsromHandover.triggered"] == 1, j["variables"]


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
    def check(tmp):
        try:
            inputs(tmp, "crossing-" + standard[0], CROSSING, standard)
        except AssertionError as e:
            assert re.fullmatch(r"sets: 0 whole, [1-9]\d* cut short", str(e)), \
                "failed for another reason: %s" % e
            return
        raise AssertionError("the build whose index crosses a page passed")
    return check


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
    """A build with a fault in the bank switching, which must fail for it."""
    def check(tmp):
        try:
            banked(tmp, name + "-" + standard[0], what, standard)
        except AssertionError as e:
            assert re.search(said, str(e)), "failed for another reason: %s" % e
            return
        raise AssertionError("the build with the fault passed")
    return check


def written(tmp, name, console, standard, columns, lines, shades, variant, count=60):
    """The run of a screen of text made without the app's code: the ROM by
    itself, with the pages, the setup and the background put in here, the pages
    by txttool.py. Its report and its picture."""
    suffix = "_ntsc" if standard[0] == "ntsc" else ""
    data = firmware("text%s_firmware.h" % suffix, "text%s_rom" % suffix, 32768)
    *colours, background = shades
    for bank, colour in enumerate(colours, 1):
        txttool.TEXT_COLOUR = colour
        page = txttool.bank_page(lines, variant, columns, bank)
        data[bank * 4096:bank * 4096 + len(page)] = bytes(page)
    data[TEXT_BACKGROUND] = background
    data[TEXT_SETUP:TEXT_SETUP + 8] = bytes(txttool.setup(columns, variant))
    path = os.path.join(tmp, name + ".bin")
    with open(path, "wb") as f:
        f.write(data)
    j, shot, _ = run(tmp, name, path, console, count=count)
    return j, png(shot)


def drawn_last(j):
    """Which of the two frames of 32 columns a run's picture is."""
    return ((j["ram"][2] | j["ram"][3] << 8) - 1) % 2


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
    def check(tmp):
        try:
            texted(tmp, "stale-" + standard[0], STALE, standard, 320, 12)
        except AssertionError as e:
            assert str(e) == "not the text", "failed for another reason: %s" % e
            return
        raise AssertionError("the build with the fault passed")
    return check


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
    # Two black lines, then two for each row.
    return drawn(tmp, name, standard, [(0, 2)] + [(c, 2) for c in colours],
                 [[0] * 40] * 2 + [row for row in cells for _ in range(2)])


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
    def check(tmp):
        try:
            framed(tmp, "late-" + standard[0], LATE, standard)
        except AssertionError as e:
            assert str(e) == "not the picture", "failed for another reason: %s" % e
            return
        raise AssertionError("the build with the fault passed")
    return check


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
    def check(tmp):
        asked(tmp, "twice-once-" + standard[0], TWICE, standard)
        try:
            asked(tmp, "twice-" + standard[0], TWICE, standard, late=1)
        except AssertionError as e:
            assert str(e) == "not the text", "failed for another reason: %s" % e
            return
        raise AssertionError("the build with the fault passed")
    return check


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


def settings_flash(tmp, name, standard):
    return os.path.join(tmp, name + ".flash"), flash(
        os.path.join(tmp, name + ".flash"),
        [("BOOT_FEATURE", UUID), ("TV_STANDARD", standard[0].upper())], booster=True)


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


def check_reset(name, script, reason, least, standard):
    """The factory reset: the global settings' sector erased and nothing else
    of the flash, the picture steady to the end, then Booster."""
    def check(tmp):
        full = name + "-" + standard[0]
        path, image = settings_flash(tmp, full, standard)
        with open(path, "r+b") as f:  # the sector before is not blank either
            f.seek(SETTINGS_OFFSET - 0x1000)
            f.write(b"\x55" * 0x1000)
        with open(path, "rb") as f:
            before = f.read()
        j, _, _ = run(tmp, full, APP, standard[0], image, "flash_save=1", script=script,
                      status=JUMPED_TO_BOOSTER, count=900)
        with open(path, "rb") as f:
            after = f.read()
        v = j["variables"]
        assert "0x108001f5" in j["board"]["why"], j["board"]
        assert (v["vcsromPoweronReason"], v["mdfw.dark_reads"]) == (reason, 0), v
        assert v["vcsromHandover.triggered"] == v["vcsromHandover.asked"], v
        assert least <= len(j["lines"]) < least + 10, len(j["lines"])
        assert set(j["lines"][100:]) == {standard[2]}, j["lines"]
        assert before[SETTINGS_OFFSET:] != after[SETTINGS_OFFSET:] == b"\xff" * 0x1000, \
            "the settings are not erased"
        assert after[:SETTINGS_OFFSET] == before[:SETTINGS_OFFSET], "more than the settings erased"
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


def check_jump(name, *options, app=UUID):
    """At power-on Booster runs instead, and the app serves nothing."""
    def check(tmp):
        image = flash(os.path.join(tmp, name + ".flash"), [("BOOT_FEATURE", app)], booster=True)
        j, _, _ = run(tmp, name, APP, "pal", image, *options, status=JUMPED_TO_BOOSTER)
        assert "0x108001f5" in j["board"]["why"], j["board"]
        assert j["variables"]["vcsromLive"] == 0, j["variables"]
    return check


def check_refused(name, reason, *options):
    """Booster should run and is not in flash: the app serves nothing and
    blinks its error 1."""
    def check(tmp):
        j, _, _ = run(tmp, name, APP, "pal", *options, status=STOPPED)
        v = j["variables"]
        assert (v["vcsromLive"], v["vcsromPoweronReason"], v["vcsromStartupError"]) \
            == (0, reason, NO_BOOSTER), v
        # On for 200 ms, off for 1.7 s, on: the 2 s before the 6507 starts.
        assert v["mdfw.emul_led_changes"] == 3, v
    return check


def check_fault(tmp):
    """The build with a fault serves PAL, and fails the NTSC check for that."""
    served(tmp, "fault-pal", FAULTY, PAL)
    try:
        served(tmp, "fault-ntsc", FAULTY, NTSC)
    except AssertionError as e:
        assert str(e) == "vcsromTvStandard 0", "failed for another reason: %s" % e
        return
    raise AssertionError("the build that always serves PAL passed the NTSC check")


def check_blocking(standard):
    """The build whose main loop stops for 25 ms at each mark misses frames,
    and fails for that."""
    def check(tmp):
        try:
            served(tmp, "blocking-" + standard[0], BLOCKING, standard)
        except AssertionError as e:
            assert re.fullmatch(r"vcsromFramesMissed [1-9]\d*", str(e)), \
                "failed for another reason: %s" % e
            return
        raise AssertionError("the build that blocks its main loop passed")
    return check


def check_version(tmp):
    with open(os.path.join(REPO, "version.txt")) as f:
        version = f.read().strip()
    said = subprocess.run([MDFW, "info", APP], check=True, stdout=subprocess.PIPE, text=True).stdout
    assert version in said, "mdfw.ini's version is not version.txt's %s: %s" % (version, said)


UP_DOWN_SELECT = ("60 board up\n70 board\n80 board down\n90 board\n"
                  "100 board select\n110 board\n")
CHECKS = [
    ("mdfw.ini's version is version.txt's", check_version),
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
    ("back to Booster with the console running", check_back),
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
    ("SELECT in the capture: the menu, PAL", check_one_up("capture", TO_CAPTURE, PAL)),
    ("SELECT in the inputs: the menu, PAL", check_one_up("input", TO_INPUT, PAL)),
    ("SELECT twice: Booster, PAL", check_two_up(PAL)),
    ("SELECT held 10 s: the settings erased, Booster, PAL",
     check_reset("held", "60 board select\n", SELECT_HELD, HELD_FRAMES["pal"], PAL)),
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
    ("SELECT held 10 s: the settings erased, Booster, NTSC",
     check_reset("held", "60 board select\n", SELECT_HELD, HELD_FRAMES["ntsc"], NTSC)),
    ("the reset asked over SWD, NTSC",
     check_reset("asked", TO_CAPTURE + "150 set vcsromSelectAsk 2\n", NO_SETTINGS, 150, NTSC)),
    ("SELECT with no trigger: nothing changes, NTSC",
     check_no_trigger(NTSC, UP_DOWN_SELECT, (1, 0, 1, 1), False)),
    ("SELECT held 10 s with no trigger: the app goes on, NTSC",
     check_no_trigger(NTSC, "60 board select\n", (0, 1, 0, 0), True)),
    ("the build that reboots with no hand-over, NTSC", check_bare(NTSC)),
    ("SELECT held: Booster runs", check_jump("jump-select", "select=0+1000")),
    ("another app chosen: Booster runs", check_jump("jump-other", app="BOOSTER")),
    ("SELECT held, no Booster: error 1",
     check_refused("no-booster", SELECT_HELD, "select=0+100000")),
    ("no settings, no Booster: error 1",
     check_refused("no-settings", NO_SETTINGS, "settings=0")),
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


def faulty(source, fault):
    """The same project with one source replaced, and its paths made absolute,
    as it is written elsewhere: its .ini."""
    project = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";",))
    project.optionxform = str
    project.read(INI)
    assert source in project["sources"]["files"].split(), "mdfw.ini has no %s to replace" % source
    for section, key in (("sources", "files"), ("variables", "report")):
        project[section][key] = project[section][key].replace(source, fault)
    for section, key in (("sources", "files"), ("sources", "exclude"), ("compile", "shims"),
                         ("compile", "include"), ("compile", "board"), ("variables", "report"),
                         ("wifi", "lwip")):
        if project.has_option(section, key):
            project[section][key] = "\n".join(
                os.path.join(REPO, line) for line in project[section][key].split("\n") if line)
    name = os.path.basename(fault)[:-2].replace("_", "-")
    project["firmware"]["build_dir"] = name
    path = os.path.join(OUT, name + ".ini")
    with open(path, "w") as f:
        project.write(f)
    return path


def build():
    os.makedirs(OUT, exist_ok=True)
    # Without its Stella no check can run: say how to build it, once.
    r = subprocess.run([MDFW, "run", "--headless", "--frames", "1", "--tv", "pal",
                        os.path.join(EMU, "tests", "rom", "bars-pal.bin")], cwd=OUT,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("app_test: emuMD2600's Stella does not run:\n%s"
                 "Build it, once for this computer, in some minutes, with:\n"
                 "  emu/emumd2600/tools/mdfw stella" % r.stdout)
    for project, output in ((INI, APP),
                            (faulty("rp/src/tvsetting.c", "emu/always_pal.c"), FAULTY),
                            (faulty("rp/src/frame.c", "emu/blocking_loop.c"), BLOCKING),
                            (faulty("rp/src/main.c", "emu/stray_byte.c"), STRAY),
                            (faulty("rp/src/main.c", "emu/crossing_index.c"), CROSSING),
                            (faulty("rp/src/main.c", "emu/bare_reboot.c"), BARE),
                            (faulty("rp/src/main.c", "emu/written_hotspot.c"), WRITTEN),
                            (faulty("rp/src/banksdemo.c", "emu/slow_page_work.c"), SLOW),
                            (faulty("rp/src/text.c", "emu/stale_setup.c"), STALE),
                            (faulty("rp/src/menu.c", "emu/wrong_entry.c"), WRONG),
                            (faulty("rp/src/fbdemo.c", "emu/late_copy.c"), LATE),
                            (faulty("rp/src/commanddemo.c", "emu/counts_twice.c"), TWICE),
                            (faulty("rp/src/channel.c", "emu/slow_start.c"), SLOW_START),
                            (faulty("rp/src/main.c", "emu/no_go_word.c"), NO_GO)):
        r = subprocess.run([MDFW, "build", "-f", project, "-o", output])
        if r.returncode:
            sys.exit("app_test: %s did not build" % project)


def main():
    build()
    return check_all("app_test", CHECKS)


if __name__ == "__main__":
    sys.exit(main())
