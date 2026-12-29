#!/usr/bin/env python3
"""drums: the four sounds of the samples' demo, made here, each a WAV file for
tools/dev/clip.py.

    drums.py NAME OUT.wav       NAME: kick, snare, cymbal or tom

Nobody's recording: a kick is a tone that falls, a snare a tone and noise, a cymbal
noise with nothing low in it, and a tom a higher kick with another tone over it. Each
one dies away. Standard library only.
"""

import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "tools", "dev"))
import clip  # noqa: E402

RATE = clip.RATE


def fading(seconds, half, sound):
    """`sound` of each moment, half as loud every `half` seconds, and to nothing at
    the end."""
    count = round(seconds * RATE)
    return [sound(i / RATE) * 0.5 ** (i / RATE / half) * min(1, (count - i) / (0.02 * RATE))
            for i in range(count)]


def drum(name):
    noise = random.Random(name)
    if name == "kick":  # from 190 Hz down to 50
        return fading(0.35, 0.09, lambda t: math.sin(
            2 * math.pi * (50 * t + 140 * 0.03 * (1 - math.exp(-t / 0.03)))))
    if name == "snare":
        body = fading(0.25, 0.03, lambda t: math.sin(2 * math.pi * 185 * t))
        return [b + n for b, n in zip(body, fading(0.25, 0.05, lambda _: noise.uniform(-0.9, 0.9)))]
    if name == "cymbal":
        rough = fading(0.5, 0.11, lambda _: noise.uniform(-1, 1))
        return [a - b for a, b in zip(rough, [0.0] + rough)]
    if name == "tom":  # from 180 Hz down to 110
        def turns(t):
            return 110 * t + 70 * 0.05 * (1 - math.exp(-t / 0.05))
        return fading(0.4, 0.09, lambda t: math.sin(2 * math.pi * turns(t))
                      + 0.25 * math.sin(3 * math.pi * turns(t)))
    sys.exit(__doc__)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    clip.write_wav(sys.argv[2], [s / 2.2 for s in drum(sys.argv[1])], RATE)
