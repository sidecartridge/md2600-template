#!/usr/bin/env python3
"""music: the piece that the samples' demo plays on and on, made here, a WAV file for
tools/dev/clip.py.

    music.py OUT.wav

Four bars that end where they begin, nobody's recording: a bass, a broken chord and a
melody. Standard library only.
"""

import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "tools", "dev"))
import clip  # noqa: E402

RATE = clip.RATE
LENGTH = 400 * 312       # samples: 8 seconds
BEAT = LENGTH / 16       # 120 a minute
HIGHEST = 6500           # Hz: a harmonic above it would come back as another note

# How loud each harmonic is.
BASS = [(k, 1 / k) for k in range(1, 9)]
PLUCK = [(1, 1), (2, 0.5), (3, 0.25), (4, 0.12)]
LEAD = [(k, 1 / k) for k in (1, 3, 5, 7, 9)]

# A bar each: the bass's note, and the chord's three.
CHORDS = [(45, (57, 60, 64)), (41, (57, 60, 65)), (48, (55, 60, 64)), (43, (55, 59, 62))]
# The beat, how many, the note.
BASS_LINE = [(0, 0.75, 0), (0.75, 0.25, 0), (1, 0.5, 12), (1.5, 0.5, 0),
             (2, 0.5, 0), (2.5, 0.5, 12), (3, 0.5, 0), (3.5, 0.5, 7)]
BROKEN = (0, 1, 2, 3, 2, 1, 2, 3)
MELODY = [(0, 1, 76), (1, 0.5, 74), (1.5, 0.5, 72), (2, 1.5, 69), (3.5, 0.5, 72),
          (4, 1, 77), (5, 0.5, 76), (5.5, 0.5, 74), (6, 2, 72),
          (8, 1, 76), (9, 0.5, 79), (9.5, 0.5, 76), (10, 1.5, 72), (11.5, 0.5, 74),
          (12, 1, 74), (13, 0.5, 76), (13.5, 0.5, 74), (14, 1.5, 71), (15.5, 0.5, 74)]


def note(out, beat, beats, key, volume, harmonics, fade, vibrato=0.0):
    """A note, that dies away in some `fade` seconds. What passes the end goes on at
    the beginning, where the piece does."""
    hertz = 440 * 2 ** ((key - 69) / 12)
    harmonics = [(k, a) for k, a in harmonics if hertz * k < HIGHEST]
    start, count = int(beat * BEAT), int(beats * BEAT)
    for i in range(count):
        t = i / RATE
        loud = min(1, t / 0.004) * math.exp(-t / fade) * min(1, (count - i) / (0.012 * RATE))
        turn = 2 * math.pi * hertz * t
        if vibrato:
            turn += vibrato * math.sin(2 * math.pi * 5.5 * t) * min(1, t * 3)
        out[(start + i) % LENGTH] += volume * loud * sum(a * math.sin(k * turn)
                                                         for k, a in harmonics)


def piece():
    out = [0.0] * LENGTH
    for bar, (root, chord) in enumerate(CHORDS):
        for beat, beats, up in BASS_LINE:
            note(out, 4 * bar + beat, beats, root + up, 0.55, BASS, 0.35)
        for i in range(16):
            key = (chord + (chord[0] + 12,))[BROKEN[i % 8]] + 12
            note(out, 4 * bar + i / 4, 0.25, key, 0.17, PLUCK, 0.12)
    for beat, beats, key in MELODY:
        note(out, beat, 0.96 * beats, key, 0.42, LEAD, 0.9, 0.12)
    return out


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    clip.write_wav(sys.argv[1], [s / 2.2 for s in piece()], RATE)
