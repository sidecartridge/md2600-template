#!/usr/bin/env python3
"""The app on emuMD2600, with no board: its own main() starts, serves each TV
standard's ROM, hands the console over and refuses to start as it should.

    make emu-check

builds mdfw.ini's .mdfw and runs it in emuMD2600's Stella with no window, for
PAL and NTSC, then four builds with one fault each, which must fail:
emu/always_pal.c the NTSC check, emu/blocking_loop.c the frames' one,
emu/stray_byte.c the capture's, emu/crossing_index.c the inputs'. Exit 0 when
every check passes. A pass says nothing about timing, nor about the bus engine,
which is emuMD2600's model (docs/verification.md).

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

APP = os.path.join(OUT, "app.mdfw")
FAULTY = os.path.join(OUT, "always-pal.mdfw")
BLOCKING = os.path.join(OUT, "blocking-loop.mdfw")
STRAY = os.path.join(OUT, "stray-byte.mdfw")
CROSSING = os.path.join(OUT, "crossing-index.mdfw")
UUID = re.search(r"^uuid = (\S+)", open(INI).read(), re.M).group(1)

# The standards: vcsromTvStandard, the lines of a frame, the frame marks a
# second, the ROM's header and array, and the screen's blue (main.c's
# screenBlue), which the kept word's choice 1 serves.
PAL = ("pal", 0, 312, (50, 51), "hand_firmware.h", "hand_rom", 0xB6)
NTSC = ("ntsc", 1, 262, (59, 60, 61), "hand_ntsc_firmware.h", "hand_ntsc_rom", 0x86)
CPU_HZ = {"pal": 1182298, "ntsc": 1193182}
SCREEN_COLOUR_OFFSET = 0x04E
CAPTURE = 2  # main.c's CHOICE_CAPTURE
# capturerom.asm: its colours, a band each, and the lines they fill.
RAINBOW = {
    "pal": bytes.fromhex("2848 6888 a8c8 d8b8 9878 5838"),
    "ntsc": bytes.fromhex("1828 3848 5868 7888 98a8 b8c8"),
}
BANDS = 12
VISIBLE_LINES = {"pal": 228, "ntsc": 192}
TO_CAPTURE = "60 set vcsromNextChoice 2\n60 set vcsromHandoverAsk 1\n"
INPUT = 3  # main.c's CHOICE_INPUT
TO_INPUT = "60 set vcsromNextChoice 3\n60 set vcsromHandoverAsk 1\n"
# inputrom.asm's picture: the lines above, of a band, and below; and
# inputdemo.c's colours, one a group of five bands.
INPUT_LINES = {"pal": (24, 12, 12), "ntsc": (12, 10, 18)}
INPUT_COLOURS = {"pal": (0x66, 0xD6, 0x56), "ntsc": (0x46, 0x86, 0xC6)}
INPUT_OFF = 0x02
# Each input alone, for 3 frames; the switches are left as Stella starts them,
# colour and both difficulties B.
WALK = ["p0 right", "p0 left", "p0 down", "p0 up", "p0 fire", "p0",
        "p1 right", "p1 left", "p1 down", "p1 up", "p1 fire", "p1",
        "console reset", "console select", "console", "tv bw", "tv color",
        "difficulty0 a", "difficulty0 b", "difficulty1 a", "difficulty1 b"]
# What is held at the end, SWCHA, FIRE, SWCHB (but its unused bits), and the
# bands lit, from the top.
HELD = {
    "pal": (["p0 up fire", "p1 down", "tv bw", "console select"],
            (0xED, 0x40, 0x01), {3, 4, 7, 11, 12, 13, 14}),
    "ntsc": (["p0 right", "p1 up left fire", "difficulty0 a", "console reset"],
             (0x7A, 0x80, 0x4A), {0, 6, 8, 9, 10, 14}),
}
SWCHB_BITS = 0xCB
RUN_APP, SELECT_HELD, NO_SETTINGS = 0, 1, 3  # poweron_reason_t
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


def rom(tmp, name, standard, console, colour=None, count=300):
    """The hand-over test ROM run by itself, with no app, its screen in
    `colour` when there is one: its frames' lines and its last picture."""
    header, array = standard[4:6]
    with open(os.path.join(REPO, "rp", "src", "include", header)) as f:
        text = re.sub(r"//.*|/\*.*?\*/", "", f.read())
    body = re.search(array + r"\[[^=]*=\s*\{([^}]*)\}", text).group(1)
    data = bytearray(int(b, 0) for b in body.replace(",", " ").split())
    assert len(data) == 4096, len(data)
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
    """The app starts and serves `standard`'s ROM, in a console of the same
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
    assert (v["vcsromChoice"], v["mdfw.emul_led"], v["vcsromFailMarks"]) == (0, 1, 0), v
    assert (j["lines"], png(shot)) == rom(tmp, name + "-rom", standard, console), \
        "not the ROM's own lines and picture"
    # In a console of the other standard Stella cuts the frames its own way.
    if console == tv:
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
    rebooted into the app, and the kept word's choice served."""
    def check(tmp):
        name = "handover-" + standard[0]
        j, shot, _ = run(tmp, name, APP, standard[0], script="60 set vcsromNextChoice 1\n"
                                                            "60 set vcsromHandoverAsk 1\n")
        v = j["variables"]
        assert (v["vcsromHandover.asked"], v["vcsromHandover.triggered"],
                v["vcsromHandover.timeouts"]) == (1, 1, 0), v
        assert (v["vcsromChoice"], v["vcsromTvStandard"], v["vcsromFailMarks"]) \
            == (1, standard[1], 0), v
        assert set(j["lines"][-100:]) == {standard[2]}, j["lines"]
        assert png(shot) == rom(tmp, name + "-rom", standard, standard[0],
                                 colour=standard[6])[1], \
            "not the blue screen"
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


def drawn(tmp, name, standard, rows):
    """The picture of `rows`, each a colour and its lines, from the first
    visible line to the last, made without the demos' ROMs: a colour's lines
    are those of the hand-over test ROM in that colour."""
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
    for y, colour in zip(visible, colours):
        out[y * row:(y + 1) * row] = seen[colour][2][y * row:(y + 1) * row]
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


CHECKS = [
    ("mdfw.ini's version is version.txt's", check_version),
    ("PAL served", check_served(PAL)),
    ("NTSC served", check_served(NTSC)),
    ("no TV_STANDARD, NTSC console: PAL", check_setting("tv-absent", None, PAL, "ntsc")),
    ("TV_STANDARD empty, NTSC console: PAL", check_setting("tv-empty", "", PAL, "ntsc")),
    ("TV_STANDARD unknown, NTSC console: PAL", check_setting("tv-unknown", "SECAM", PAL, "ntsc")),
    ("TV_STANDARD NTSC, PAL console: NTSC", check_setting("tv-other", "NTSC", NTSC, "pal")),
    ("the hand-over into the other colour, PAL", check_handover(PAL)),
    ("the hand-over into the other colour, NTSC", check_handover(NTSC)),
    ("the capture: a command a frame, the colours back, PAL", check_captured(PAL)),
    ("the capture: a command a frame, the colours back, NTSC", check_captured(NTSC)),
    ("back to Booster with the console running", check_back),
    ("back to Booster from the capture, PAL", check_back_from("capture", TO_CAPTURE, PAL)),
    ("back to Booster from the capture, NTSC", check_back_from("capture", TO_CAPTURE, NTSC)),
    ("the inputs: a set a frame, each bit both ways, the bands, PAL", check_inputs(PAL)),
    ("the inputs: a set a frame, each bit both ways, the bands, NTSC", check_inputs(NTSC)),
    ("back to Booster from the inputs, PAL", check_back_from("input", TO_INPUT, PAL)),
    ("back to Booster from the inputs, NTSC", check_back_from("input", TO_INPUT, NTSC)),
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
                            (faulty("rp/src/main.c", "emu/crossing_index.c"), CROSSING)):
        r = subprocess.run([MDFW, "build", "-f", project, "-o", output])
        if r.returncode:
            sys.exit("app_test: %s did not build" % project)


def main():
    build()
    return check_all("app_test", CHECKS)


if __name__ == "__main__":
    sys.exit(main())
