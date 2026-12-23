#!/usr/bin/env python3
"""The app on emuMD2600, with no board: its own main() starts, serves each TV
standard's ROM, hands the console over and refuses to start as it should.

    make emu-check

builds mdfw.ini's .mdfw and runs it in emuMD2600's Stella with no window, for
PAL and NTSC, then two builds with one fault each, which must fail:
emu/always_pal.c the NTSC check, emu/blocking_loop.c the frames' one. Exit 0
when every check passes. A pass says nothing about timing, nor about the bus
engine, which is emuMD2600's model (docs/verification.md).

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
UUID = re.search(r"^uuid = (\S+)", open(INI).read(), re.M).group(1)

# The standards: vcsromTvStandard, the lines of a frame, the frame marks a
# second, the ROM's header and array, and the screen's blue (main.c's
# screenColours), which the kept word's choice 1 serves.
PAL = ("pal", 0, 312, (50, 51), "hand_firmware.h", "hand_rom", 0xB6)
NTSC = ("ntsc", 1, 262, (59, 60, 61), "hand_ntsc_firmware.h", "hand_ntsc_rom", 0x86)
CPU_HZ = {"pal": 1182298, "ntsc": 1193182}
SCREEN_COLOUR_OFFSET = 0x04E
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


def run(tmp, name, what, tv, *options, script=None, status=0):
    """One run with no window: its report, its last picture and what it said."""
    report, shot = os.path.join(tmp, name + ".json"), os.path.join(tmp, name + ".png")
    cmd = [MDFW, "run", "--headless", "--timeout", "120", "--tv", tv, "--frames", "300",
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


def rom(tmp, name, standard, console, blue=False):
    """The app's ROM run by itself, with no app: its frames' lines and its
    last picture."""
    header, array, colour = standard[4:]
    with open(os.path.join(REPO, "rp", "src", "include", header)) as f:
        text = re.sub(r"//.*|/\*.*?\*/", "", f.read())
    body = re.search(array + r"\[[^=]*=\s*\{([^}]*)\}", text).group(1)
    data = bytearray(int(b, 0) for b in body.replace(",", " ").split())
    assert len(data) == 4096, len(data)
    if blue:
        data[SCREEN_COLOUR_OFFSET] = colour
    path = os.path.join(tmp, name + ".bin")
    with open(path, "wb") as f:
        f.write(data)
    j, shot, _ = run(tmp, name, path, console)
    return j["lines"], png(shot)


def frames(j, standard):
    """The board followed the console's frames one by one: as many as the ROM
    counted in its own RAM ($82-$83), of the standard's length."""
    v = j["variables"]
    assert v["vcsromFramesMissed"] == 0, "vcsromFramesMissed %d" % v["vcsromFramesMissed"]
    counted = j["ram"][2] | j["ram"][3] << 8
    assert v["vcsromFrameMarks"] == counted >= 295, (v, counted)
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
        assert png(shot) == rom(tmp, name + "-rom", standard, standard[0], blue=True)[1], \
            "not the blue screen"
    return check


def check_back(tmp):
    """Back to Booster with the console running: handed over, then the jump."""
    image = flash(os.path.join(tmp, "back.flash"), [("BOOT_FEATURE", UUID)], booster=True)
    j, _, _ = run(tmp, "back", APP, "pal", image, script="60 set vcsromBackToBooster 1\n",
                     status=JUMPED_TO_BOOSTER)
    assert "0x108001f5" in j["board"]["why"], j["board"]
    assert j["variables"]["vcsromHandover.triggered"] == 1, j["variables"]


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
    ("back to Booster with the console running", check_back),
    ("SELECT held: Booster runs", check_jump("jump-select", "select=0+1000")),
    ("another app chosen: Booster runs", check_jump("jump-other", app="BOOSTER")),
    ("SELECT held, no Booster: error 1",
     check_refused("no-booster", SELECT_HELD, "select=0+100000")),
    ("no settings, no Booster: error 1",
     check_refused("no-settings", NO_SETTINGS, "settings=0")),
    ("the build that always serves PAL fails", check_fault),
    ("the build that blocks its main loop misses frames, PAL", check_blocking(PAL)),
    ("the build that blocks its main loop misses frames, NTSC", check_blocking(NTSC)),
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
                            (faulty("rp/src/frame.c", "emu/blocking_loop.c"), BLOCKING)):
        r = subprocess.run([MDFW, "build", "-f", project, "-o", output])
        if r.returncode:
            sys.exit("app_test: %s did not build" % project)


def main():
    build()
    return check_all("app_test", CHECKS)


if __name__ == "__main__":
    sys.exit(main())
