"""The samples as rp/src/sample.c must mix them, written apart from it, and
sampledemo.c's drum pad: app_test.py gives both the same joystick and compares the
level of every line of every frame, the other channel's three bytes, and the picture."""

import os
import re

from effects import ROWS

INCLUDE = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.realpath(__file__)))), "rp", "src", "include")
LINES = {"pal": 312, "ntsc": 262}
# fbsoundrom.asm's: VBLANK's lines and the two black ones, the first of a frame, play
# the end of the samples of the one before.
BEFORE_ROWS = {"pal": 47, "ntsc": 39}
VOICES = 4
# What pad() writes in the picture's sound at its frame SOUND_AT, for the other channel.
SOUND_AT, SOUND = 20, (12, 5, 9)
# Each pad: its drum, and its first row under the wave and its first column.
PADS = {"up": ("cymbal", 0, 16), "left": ("snare", 12, 6), "down": ("kick", 12, 16),
        "right": ("tom", 12, 26)}
WAVE, LATE, PAD = {"pal": 0x7A, "ntsc": 0xAA}, {"pal": 0x66, "ntsc": 0x46}, \
    {"pal": 0x2A, "ntsc": 0x1A}


def drum(name):
    with open(os.path.join(INCLUDE, name + ".h")) as f:
        body = re.search(r"_samples\[(\d+)\] = \{([^}]*)\}", f.read())
    samples = [int(v) for v in body.group(2).split(",")[:-1]]
    assert len(samples) == int(body.group(1)), name
    return samples


class Pad:
    def __init__(self, tv):
        self.tv, self.lines = tv, LINES[tv]
        self.drums = {name: drum(name) for name, _, _ in PADS.values()}
        self.music, self.at = drum("music"), 0
        self.sounding, self.cut, self.late, self.written = [], 0, 0, 0
        self.before, self.skipped, self.lit = {"up", "down", "left", "right"}, False, {}
        self.sound = 0, 0, 0
        self.levels = [8] * self.lines
        self.staged = None
        self.shown = ([[0] * 40 for _ in range(ROWS[tv])], [0] * ROWS[tv]), (0, 0, 0)

    def frame(self, held):
        """A frame with these held: the levels that start with it, and the other
        channel's sound and the picture that it shows."""
        self.skipped = "fire" in held and not self.skipped
        if self.skipped:
            self.late += 1
            return self.levels, self.shown[1], self.shown[0]
        self.written += 1
        self.shown = self.staged or self.shown
        mixed = [self.music[(self.at + i) % len(self.music)] for i in range(self.lines)]
        self.at += self.lines
        for rest in self.sounding:
            for line, sample in enumerate(rest[:self.lines]):
                mixed[line] += sample
        self.sounding = [rest[self.lines:] for rest in self.sounding if len(rest) > self.lines]
        self.levels = [min(15, max(0, (m + 136) // 16)) for m in mixed]
        for way in ("up", "left", "down", "right"):
            if way in held - self.before:
                if len(self.sounding) == VOICES:
                    self.sounding.pop(0)
                    self.cut += 1
                self.sounding.append(self.drums[PADS[way][0]])
                self.lit[way] = 6
        self.before = held
        self.staged = self.picture("fire" in held), self.sound
        self.lit = {way: left - 1 for way, left in self.lit.items() if left > 1}
        return self.levels, self.shown[1], self.shown[0]

    def picture(self, late):
        rows, top = ROWS[self.tv], (ROWS[self.tv] - 75) // 2
        cells = [[0] * 40 for _ in range(rows)]
        colours = [(LATE if late else WAVE)[self.tv] if 0 <= row - top < 48 else PAD[self.tv]
                   for row in range(rows)]
        for column in range(40):
            part = self.levels[column * self.lines // 40:(column + 1) * self.lines // 40]
            for level in range(min(part), max(part) + 1):
                for row in range(3):
                    cells[top + 45 - 3 * level + row][column] = 1
        for way, (_, first, left) in PADS.items():
            for row in range(10):
                edge = way in self.lit or not 1 < row < 8
                cells[top + 53 + first + row][left:left + 8] = [1] + [int(edge)] * 6 + [1]
        return cells, colours


def presses():
    """What is held from each frame on, after the start: each drum to its end, all at
    once, one more than can sound, and the same with fire held."""
    held, at = [], 0
    for way in ("down", "left", "up", "right"):
        held += [(at, way), (at + 3, "")]
        at += 40
    held += [(at, "down left"), (at + 2, "up right"), (at + 6, "")]
    at += 40
    for i in range(6):
        held += [(at, "up" if i % 2 else "right"), (at + 2, "")]
        at += 4
    held += [(at + 30, "fire"), (at + 40, "fire down"), (at + 50, "fire left"), (at + 61, "fire"),
             (at + 91, "right"), (at + 95, "")]
    return held, at + 130


def pad(tv, first, start, every):
    """The pad from the frame `first` of the run: the joystick's script; each of the
    app's frames, as Pad.frame() has it, but the picture only of one in `every`; the
    pad at the end, and how many frames the run has."""
    game, played, held = Pad(tv), [], set()
    changes, length = presses()
    changes = {start + at: what for at, what in changes}
    for frame in range(first, start + length):
        before = held  # the app has a frame's inputs in the next one
        held = set(changes[frame].split()) if frame in changes else held
        if frame == start + SOUND_AT:
            game.sound = SOUND
        levels, sound, picture = game.frame(before)
        played.append((levels, sound, picture if frame % every == 0 else None))
    script = ["%d p0 %s\n" % at for at in changes.items()]
    script += ["%d set fbPicture.sound.%s %d\n" % (start + SOUND_AT, name, value)
               for name, value in zip(("audc", "audf", "audv"), SOUND)]
    return script, played, game, start + length
