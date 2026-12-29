"""The digits as rp/src/digits.c must draw them, and digitsdemo.c's score and clock,
written apart from them: app_test.py gives both the same presses and compares the
pictures. snake.py draws its score with these too."""

GLYPHS = ["### .#. ### ### #.# ### ### ### ### ###",
          "#.# ##. ..# ..# #.# #.. #.. ..# #.# #.#",
          "#.# .#. ### ### ### ### ### ..# ### ###",
          "#.# .#. #.. ..# ..# ..# #.# ..# #.# ..#",
          "### ### ### ### ..# ### ### ..# ### ###"]
FPS = {"pal": 50, "ntsc": 60}
ROWS = {"pal": 113, "ntsc": 95}
SCORE, CLOCK, OVER = {"pal": 0x2E, "ntsc": 0x1E}, {"pal": 0x9A, "ntsc": 0xAA}, \
    {"pal": 0x66, "ntsc": 0x46}


def write(cells, colours, row, column, text, tall, colour):
    """`text`, digits only, with its dots `tall` rows high."""
    for down in range(5 * tall):
        colours[row + down] = colour
        for i, digit in enumerate(text):
            glyph = GLYPHS[down // tall][4 * int(digit):][:3]
            at = column + 4 * i
            cells[row + down][at:at + 3] = [int(dot == "#") for dot in glyph]


class Counter:
    def __init__(self, tv):
        self.tv, self.score, self.frames, self.fire = tv, 0, 0, True

    def left(self):
        return max(0, 60 - self.frames // FPS[self.tv])

    def frame(self, held):
        self.frames += 1
        if "reset" in held:
            self.score = self.frames = 0
        elif "fire" in held and not self.fire and self.left():
            self.score += 10
        self.fire = "fire" in held

    def picture(self):
        cells, colours = [[0] * 40 for _ in range(ROWS[self.tv])], [0] * ROWS[self.tv]
        write(cells, colours, 30, 12, "%04d" % self.score, 3, SCORE[self.tv])
        colour = (CLOCK if self.left() else OVER)[self.tv]
        write(cells, colours, 60, 13, "%d" % (self.left() // 60), 2, colour)
        write(cells, colours, 60, 19, "%02d" % (self.left() % 60), 2, colour)
        for row in (62, 63, 66, 67):
            cells[row][17] = 1
        return cells, colours


def played(tv, first, every):
    """The demo from the frame `first` of the run: fire held since before it, RESET, and
    a press every 7 frames. The clock is put near its end, so the run is short, and goes
    on a little after it. The script, the picture on the TV in one frame of `every`, by
    its number, the demo at the end, and how many frames the run has."""
    late = 500  # the frame when the clock has 3 seconds left
    count = late + 5 * FPS[tv]
    changes = {first - 4: "fire", 100: "", 120: "fire", 125: "", 200: "reset", 204: ""}
    for at in range(210, count - 10, 7):
        changes[at], changes[at + 3] = "fire", ""
    game, pictures, held = Counter(tv), {}, "fire"
    for frame in range(first, count - 1):
        before = held  # the app has a frame's inputs in the next one
        held = changes.get(frame, held)
        if frame == late:
            game.frames = 57 * FPS[tv]
        game.frame(before)
        if (frame + 1) % every == 0 or frame + 2 == count:
            pictures[frame + 1] = game.picture()  # shown a frame after it is made
    script = ["%d console %s\n%d p0 %s\n" % (at, what if what == "reset" else "",
                                             at, what if what == "fire" else "")
              for at, what in changes.items()]
    return script + ["%d set demo.frames %d\n" % (late, 57 * FPS[tv])], pictures, game, count
