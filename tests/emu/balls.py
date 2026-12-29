"""The time budget's picture as rp/src/budgetdemo.c and balls.c must draw it, written
apart from them: app_test.py compares it with the TV's."""

import struct

import digits

BOTTOM = 18  # the numbers, the meter and its scale
HUES = {"pal": [0x28, 0x48, 0x68, 0x88, 0xC8, 0xD8, 0x98, 0x58],
        "ntsc": [0x18, 0x28, 0x48, 0x58, 0x78, 0x88, 0xA8, 0xC8]}
ALL, BOUNDED = {"pal": 0x0E, "ntsc": 0x0E}, {"pal": 0x2C, "ntsc": 0x1C}
IN_TIME, LATE = {"pal": 0x56, "ntsc": 0xC6}, {"pal": 0x66, "ntsc": 0x46}


def field(tv):
    return digits.ROWS[tv] - BOTTOM


def single(x):
    """As the FPU keeps it, in 32 bits."""
    return struct.unpack("f", struct.pack("f", x))[0]


def bounce(n, span):
    return span - abs(n % (2 * span) - span)


def lit(row, column, balls, whole):
    distances = [1 + (row - r) ** 2 + 14 * (column - c) ** 2 for r, c in balls]
    if whole:
        return sum(60 * 1024 // d for d in distances) * 8 >= (8 + len(balls)) * 1024
    strength = 0.0
    for d in distances:
        strength = single(strength + single(60 / d))
    return strength * 8 >= 8 + len(balls)


def places(tv, count, time):
    return [(bounce(11 * i + time * (1 + i % 5) // 4, field(tv) - 1),
             bounce(7 * i + time * (1 + i % 3) // 8, 39)) for i in range(count)]


def picture(tv, count, time, whole, bounded, shown, limit, each=None, following=0):
    """`each`: how many rows a frame draws, all of them if None; `following`: the row that
    the next frame starts at. The rows before it are of `time`, and so on back."""
    rows = field(tv)
    each = each or rows
    when = {(following - 1 - back) % rows: time - back // each for back in range(rows)}
    then = {at: places(tv, count, at) for at in set(when.values())}
    cells = [[int(lit(row, column, then[when[row]], whole)) for column in range(40)]
             for row in range(rows)] + [[0] * 40 for _ in range(BOTTOM)]
    colours = [HUES[tv][row // 8 % 8] for row in range(rows)] + [0] * BOTTOM
    colour = (BOUNDED if bounded else ALL)[tv]
    digits.write(cells, colours, rows + 1, 2, "%02d" % count, 2, colour)
    digits.write(cells, colours, rows + 1, 19, "%05d" % shown, 2, colour)
    wide = min(40, -(-shown * 40 // limit))
    for row in range(rows + 12, rows + 16):
        cells[row] = [1] * wide + [0] * (40 - wide)
        colours[row] = (IN_TIME if shown <= limit else LATE)[tv]
    cells[rows + 16], colours[rows + 16] = [1] * 40, 0x06
    return cells, colours
