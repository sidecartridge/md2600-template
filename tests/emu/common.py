"""What tests/emu/app_test.py is written with: the app built and run on emuMD2600
with no window, its report and its picture, pictures made without the app to
compare them with, builds with a fault, and the checks of the parts every app
keeps (CHECKS): the power-on check, the settings and the way back to Booster.

Started from emuMD2600 (github.com/sidecartridge/emuMD2600)
tests/md2600-template/template_test.py at v1.0.0, GPL-3.0-or-later; its
run_test.py's helpers are used from the submodule.
"""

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
UUID = re.search(r"^uuid = (\S+)", open(INI).read(), re.M).group(1)

# The standards: vcsromTvStandard, the lines of a frame, the frame marks that a
# second may have (PAL has 49.86 of them), and the hand-over test ROM's header and array.
PAL = ("pal", 0, 312, (49, 50, 51), "hand_firmware.h", "hand_rom")
NTSC = ("ntsc", 1, 262, (59, 60, 61), "hand_ntsc_firmware.h", "hand_ntsc_rom")
CPU_HZ = {"pal": 1182298, "ntsc": 1193182}
SCREEN_COLOUR_OFFSET = 0x04E  # handrom.asm's
BRIGHT = {"pal": 0x28, "ntsc": 0x18}  # a colour to find the visible lines with
VISIBLE_LINES = {"pal": 228, "ntsc": 192}
# textrom.asm's and textpagerom.asm's: the background's colour, and the players' setup.
TEXT_BACKGROUND, TEXT_SETUP = 0xEF3, 0xEF8
FB_ROWS = {"pal": 113, "ntsc": 95}  # fbrom.asm's
# SELECT held from frame 60: the reset's frame, 10 s later.
HELD_FRAMES = {"pal": 558, "ntsc": 657}
RUN_APP, SELECT_HELD, FLAG, NO_SETTINGS = 0, 1, 2, 3  # poweron_reason_t
NO_BOOSTER = 1  # STARTUP_NO_BOOSTER
JUMPED_TO_BOOSTER, STOPPED = 10, 6  # mdfw run's exit statuses

# The flash (docs/booster.md): Booster's image and its settings' sector.
BOOSTER_OFFSET, SETTINGS_OFFSET = 0x800000, 0xFFF000
SECTORS_OFFSET, LOOKUP_OFFSET = 0xC00000, 0xFF5000  # the apps' own settings, and whose each is
BOOSTER_VECTORS = (0x20082000).to_bytes(4, "little") + (0x108001F5).to_bytes(4, "little")


# The radio's firmware, Booster's (cyw43_shared_firmware.h): its header, which is all
# that the app reads here: magic, version, two lengths, where they are.
RADIO_OFFSET = 0xBC0000
RADIO = b"CY43FIRM" + b"".join(n.to_bytes(4, "little") for n in (1, 230321, 984, 32))


def flash(path, settings=None, booster=False, sectors=(), radio=False):
    """A flash image: Booster's first two vectors, its settings, and the apps'
    `sectors`, each a UUID and a number."""
    image = bytearray(b"\xff" * 0x1000000)
    if booster:
        image[BOOSTER_OFFSET:BOOSTER_OFFSET + 8] = BOOSTER_VECTORS
    if radio:
        image[RADIO_OFFSET:RADIO_OFFSET + len(RADIO)] = RADIO
    if sectors:
        table = b"".join(u.encode() + n.to_bytes(2, "little") for u, n in sectors)
        image[LOOKUP_OFFSET:LOOKUP_OFFSET + 0x1000] = table.ljust(0x1000, b"\0")
    if settings is not None:
        at = SETTINGS_OFFSET
        for key, value in [("MAGICVERSION", "305397761")] + settings:
            entry = key.encode().ljust(30, b"\0") + b"\1" + value.encode().ljust(96, b"\0")
            image[at:at + len(entry)] = entry
            at += len(entry)
    with open(path, "wb") as f:
        f.write(image)
    return "flash=" + path


def settings_flash(tmp, name, standard):
    return os.path.join(tmp, name + ".flash"), flash(
        os.path.join(tmp, name + ".flash"),
        [("BOOT_FEATURE", UUID), ("TV_STANDARD", standard[0].upper())], booster=True)


def run(tmp, name, what, tv, *options, script=None, status=0, count=300, trace=None,
        card=None):
    """One run with no window: its report, its last picture and what it said.
    `trace` is the addresses whose accesses go to NAME.trace, as --trace-at has
    them; `card` the folder that is the microSD card, none if None."""
    report, shot = os.path.join(tmp, name + ".json"), os.path.join(tmp, name + ".png")
    cmd = [MDFW, "run", "--headless", "--timeout", "120", "--tv", tv, "--frames", str(count),
           "--report", report, "--screenshot", shot]
    if card:
        cmd += ["--sd", card]
    if script:
        with open(os.path.join(tmp, name + ".txt"), "w") as f:
            f.write(script)
        cmd += ["--script", f.name]
    if trace:
        cmd += ["--trace", os.path.join(tmp, name + ".trace"), "--trace-at", trace]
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


def serving(j, standard):
    """The run `j` started as it must, and serves the table's first entry for
    `standard`."""
    v = j["variables"]
    assert v["vcsromTvStandard"] == standard[1], "vcsromTvStandard %d" % v["vcsromTvStandard"]
    assert (v["vcsromLive"], v["vcsromPoweronReason"], v["vcsromStartupError"]) \
        == (1, RUN_APP, 0), v
    # The 6507's first reads are its reset vector's; the EMUL LED is on.
    assert (v["vcsromFirstAddr[0]"], v["vcsromFirstAddr[1]"]) == (0xFFC, 0xFFD), v
    assert (v["vcsromChoice"], v["mdfw.emul_led"], v["vcsromFailMarks"]) == (0, 1, 0), v


SCREENS = {}  # drawn()'s: a run for each colour of each standard, once


def screen(tmp, name, standard, colour):
    """The picture of the hand-over test ROM in `colour`."""
    key = standard[0], colour
    if key not in SCREENS:
        SCREENS[key] = rom(tmp, name, standard, standard[0], colour, count=60)[1]
    return SCREENS[key]


def drawn(tmp, name, standard, rows, cells=None):
    """The picture of `rows`, each a colour and its lines, from the first
    visible line to the last, made without the app or its ROMs: a colour's lines
    are those of the hand-over test ROM in that colour. With `cells`, a list for
    each line, those that are 0 are black."""
    bright = BRIGHT[standard[0]]
    seen = {colour: screen(tmp, name, standard, colour)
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


def fb_drawn(tmp, name, standard, cells, colours):
    """The framebuffer's picture (fb.h): 40 `cells` a row, and a colour."""
    # Two black lines, then two for each row.
    return drawn(tmp, name, standard, [(0, 2)] + [(c, 2) for c in colours],
                 [[0] * 40] * 2 + [row for row in cells for _ in range(2)])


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


def page_written(tmp, name, standard, columns, lines, colour, background, variant):
    """The picture of a text on one page (textpage.h), made as written() makes
    the banked text's."""
    suffix = "_ntsc" if standard[0] == "ntsc" else ""
    data = firmware("textpage%s_firmware.h" % suffix, "textpage%s_rom" % suffix, 4096)
    txttool.TEXT_COLOUR = colour
    page = txttool.generate(lines, variant, columns)
    data[:len(page)] = bytes(page)
    data[TEXT_BACKGROUND] = background
    data[TEXT_SETUP:TEXT_SETUP + 8] = bytes(txttool.setup(columns, variant))
    path = os.path.join(tmp, name + ".bin")
    with open(path, "wb") as f:
        f.write(data)
    return png(run(tmp, name, path, standard[0], count=60)[1])


def drawn_last(j):
    """Which of the two frames of 32 columns a run's picture is."""
    return ((j["ram"][2] | j["ram"][3] << 8) - 1) % 2


def must_fail(check, said):
    """A check of a build with a fault: `check` must fail, and for the reason
    that the pattern `said` describes."""
    def checked(tmp):
        try:
            check(tmp)
        except AssertionError as e:
            assert re.search(said, str(e)), "failed for another reason: %s" % e
            return
        raise AssertionError("the build with the fault passed")
    return checked


def check_version(tmp):
    with open(os.path.join(REPO, "version.txt")) as f:
        version = f.read().strip()
    said = subprocess.run([MDFW, "info", APP], check=True, stdout=subprocess.PIPE, text=True).stdout
    assert version in said, "mdfw.ini's version is not version.txt's %s: %s" % (version, said)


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


def check_back(tmp):
    """Back to Booster with the console running: handed over, then the jump."""
    image = flash(os.path.join(tmp, "back.flash"), [("BOOT_FEATURE", UUID)], booster=True)
    j, _, _ = run(tmp, "back", APP, "pal", image, script="60 set vcsromBackToBooster 1\n",
                     status=JUMPED_TO_BOOSTER)
    assert "0x108001f5" in j["board"]["why"], j["board"]
    assert j["variables"]["vcsromHandover.triggered"] == 1, j["variables"]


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


def build(faults):
    """The app, and each build with a fault: the source it replaces, the one in
    its place and the .mdfw it makes."""
    os.makedirs(OUT, exist_ok=True)
    # Without its Stella no check can run: say how to build it, once.
    r = subprocess.run([MDFW, "run", "--headless", "--frames", "1", "--tv", "pal",
                        os.path.join(EMU, "tests", "rom", "bars-pal.bin")], cwd=OUT,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("app_test: emuMD2600's Stella does not run:\n%s"
                 "Build it, once for this computer, in some minutes, with:\n"
                 "  emu/emumd2600/tools/mdfw stella" % r.stdout)
    builds = [([], APP)] + [(["--replace", source + "=" + os.path.join(REPO, fault)], output)
                            for source, fault, output in faults]
    for replace, output in builds:
        r = subprocess.run([MDFW, "build", "-f", INI, "-o", output] + replace)
        if r.returncode:
            sys.exit("app_test: %s did not build" % output)


# What a change of main.c must never break: an app takes them all.
CHECKS = [
    ("mdfw.ini's version is version.txt's", check_version),
    ("SELECT held: Booster runs", check_jump("jump-select", "select=0+1000")),
    ("another app chosen: Booster runs", check_jump("jump-other", app="BOOSTER")),
    ("SELECT held, no Booster: error 1",
     check_refused("no-booster", SELECT_HELD, "select=0+100000")),
    ("no settings, no Booster: error 1",
     check_refused("no-settings", NO_SETTINGS, "settings=0")),
    ("back to Booster with the console running", check_back),
] + [
    ("SELECT held 10 s: the settings erased, Booster, " + standard[0].upper(),
     check_reset("held", "60 board select\n", SELECT_HELD, HELD_FRAMES[standard[0]], standard))
    for standard in (PAL, NTSC)
]
