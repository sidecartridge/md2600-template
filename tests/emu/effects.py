"""The sound effects as rp/src/effect.c must play them, written apart from it, and
effectdemo.c's board: app_test.py gives both the same joystick and compares the
sound of every frame, and the picture. An effect is its steps: AUDC, AUDF, AUDV and
how many fiftieths of a second."""

FPS = {"pal": 50, "ntsc": 60}
TICK = [(12, 24, 3, 3), (12, 24, 2, 3), (12, 24, 1, 3)]
EFFECTS = [
    [(4, 15, 12, 4), (4, 11, 12, 6), (4, 11, 8, 4), (4, 11, 4, 4), (4, 11, 2, 4)],
    [(4, 28, 10, 2), (4, 24, 10, 2), (4, 20, 10, 2), (4, 17, 10, 2), (4, 14, 8, 2),
     (4, 12, 6, 2), (4, 10, 4, 2)],
    [(4, 4, 12, 1), (4, 6, 12, 1), (4, 8, 11, 1), (4, 11, 10, 1), (4, 14, 9, 1), (4, 18, 7, 2),
     (4, 23, 5, 2), (4, 29, 3, 2)],
    [(8, 8, 15, 3), (8, 12, 15, 4), (8, 16, 13, 5), (8, 20, 11, 6), (8, 24, 9, 7), (8, 28, 6, 8),
     (8, 31, 3, 10)],
    [(4, 11, 10, 8), (4, 15, 10, 8)] * 2 + [(4, 11, 10, 8), (4, 15, 10, 4), (4, 15, 6, 2),
                                            (4, 15, 2, 2)],
    [(4, 14, 12, 5), (4, 14, 0, 2), (4, 11, 12, 5), (4, 11, 0, 2), (4, 9, 12, 5), (4, 9, 0, 2),
     (4, 6, 12, 14), (4, 6, 8, 5), (4, 6, 4, 5), (4, 6, 2, 5)]]
ROWS = {"pal": 113, "ntsc": 95}
HUES = {"pal": bytes.fromhex("2a5a 7a9a baca"), "ntsc": bytes.fromhex("1aca aa9a 7a5a")}
CUT, BAR = {"pal": 0x66, "ntsc": 0x46}, 0x08


def unrolled(steps):
    """An effect as the sound of each fiftieth of a second."""
    return [step[:3] for step in steps for _ in range(step[3])]


class Player:
    """What plays, as all of its frames at once."""

    def __init__(self, tv):
        self.fps, self.left, self.priority = FPS[tv], [], 0

    def play(self, steps, priority):
        if self.left and self.priority > priority:
            return False
        ticks = unrolled(steps)
        frames = (len(ticks) * self.fps + 49) // 50  # until the last one has ended
        self.left = [ticks[n * 50 // self.fps] for n in range(frames)]
        self.priority = priority
        return True

    def frame(self):
        return self.left.pop(0) if self.left else (0, 0, 0)


class Board:
    def __init__(self, tv):
        self.tv, self.player, self.before = tv, Player(tv), set()
        self.chosen, self.heard, self.running, self.cut = 0, 0, False, False
        self.beat = self.bar = self.lit = self.played = self.refused = 0

    def start(self, steps, priority):
        done = self.player.play(steps, priority)
        self.played, self.refused = self.played + done, self.refused + (not done)
        return done

    def frame(self, held):
        """A frame with these held; the sound that it plays."""
        new, self.before = held - self.before, held
        if new & {"up", "down", "fire"}:
            self.chosen = (self.chosen + ("down" in new) - ("up" in new)) % 6
            self.heard, self.cut = 0, False
            self.running = "fire" in new and self.start(EFFECTS[self.chosen], 1)
            if self.running:
                self.bar = 0
        self.beat += 3
        if self.beat >= FPS[self.tv]:
            self.beat -= FPS[self.tv]
            if self.start(TICK, int("right" in held)):
                self.bar = 9 * FPS[self.tv] // 50
                self.cut, self.running = self.cut or self.running, False
        self.running = self.running and bool(self.player.left)
        self.heard += self.running
        self.lit, self.bar = int(self.bar > 0), max(0, self.bar - 1)
        return self.player.frame()

    def picture(self):
        """The framebuffer's cells and colours."""
        rows, ticks = ROWS[self.tv], unrolled(EFFECTS[self.chosen])
        cells, colours, top = [[0] * 40 for _ in range(rows)], [0] * rows, (rows - 70) // 2
        full = (self.heard - 1) * 50 // FPS[self.tv] + 1 if self.heard else 0
        for row in range(60):
            line, block = cells[top + row], row // 10
            colours[top + row] = CUT[self.tv] if self.cut else HUES[self.tv][block]
            if 0 < row % 10 < 9:
                line[1:6] = [1] * 5 if block == self.chosen else [1, 1, 0, 0, 0]
            for column in range(32):
                at = column * len(ticks) // 32
                high = ticks[at][2] * 4
                line[7 + column] = int(60 - row == high or (at < full and 60 - row <= high))
        for row in range(top + 66, top + 70):
            colours[row], cells[row][7:39] = BAR, [self.lit] * 32
        return cells, colours


def presses():
    """Every effect twice: heard to its end over the tick, then cut by it. What is
    held from each frame on, after the start."""
    held, at = [], 0
    for effect in range(6):
        for right in ("", "right "):
            held += [(at, right + "fire"), (at + 5, right)]
            at += 90
        held += [(at, "down"), (at + 4, "")]
        at += 10
    # The list's other end, and an effect that starts again before its end; with the
    # stick to the left, which is nothing.
    held += [(at, "up"), (at + 4, "left"), (at + 10, "left fire"), (at + 14, "left"),
             (at + 30, "left fire"), (at + 34, "left")]
    return held, at + 130


def board(tv, first, start, every):
    """The board from the frame `first` of the run: the joystick's script, the sound
    after each of the app's frames, the picture on the TV in one frame of `every`,
    by its number, the board at the end, and how many frames the run has."""
    game, sounds, pictures, held = Board(tv), [], {}, set()
    changes, length = presses()
    changes = {start + at: what for at, what in changes}
    for frame in range(first, start + length):
        before = held  # the app has a frame's inputs in the next one
        held = set(changes[frame].split()) if frame in changes else held
        sounds.append(game.frame(before))
        if (frame + 1) % every == 0:
            pictures[frame + 1] = game.picture()
    script = ["%d p0 %s\n" % at for at in changes.items()]
    return script, sounds, pictures, game, start + length + 1
