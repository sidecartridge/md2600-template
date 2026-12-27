"""Snake as rp/src/snake.c must play it, written apart from it: app_test.py plays
this one, gives the same joystick to the app, and compares the picture and the
sound of every frame."""

PLACES = 38
FPS = {"pal": 50, "ntsc": 60}
HEIGHT = {"pal": 33, "ntsc": 27}
ROWS = {"pal": 113, "ntsc": 95}
HUES = {"pal": bytes.fromhex("2a4a 6a8a caba 9a5a"), "ntsc": bytes.fromhex("1a2a 4a5a 7a8a aaca")}
SCORE = {"pal": 0x2E, "ntsc": 0x1E}
OVER = {"pal": (0x66, 0x62), "ntsc": (0x46, 0x42)}
TICK, EAT, CRASH = (12, 24, 3), (4, 6, 12), (8, 20, 15)
STICK = {"up": (0, -1), "down": (0, 1), "left": (-1, 0), "right": (1, 0)}


class Snake:
    def __init__(self, tv):
        self.tv, self.fps, self.height = tv, FPS[tv], HEIGHT[tv]
        self.random, self.released, self.flash = 1, False, 0
        self.sound = (0, 0, 0)
        self.counts = {"fade": 0, "flash": 0, "step": 0}
        self.begin()
        self.state = "waiting"

    def begin(self):
        row = self.height // 2
        self.body = [(9 + i, row) for i in range(4)]
        self.growing = self.score = self.counts["step"] = 0
        self.direction = self.wanted = "right"
        self.food = None

    def due(self, what, times):
        self.counts[what] += times
        if self.counts[what] < self.fps:
            return False
        self.counts[what] -= self.fps
        return True

    def chance(self):
        for shift in (13, -17, 5):
            n = self.random
            self.random ^= (n << shift if shift > 0 else n >> -shift) & 0xFFFFFFFF
        return self.random

    def wall(self, place):
        return place[0] in (0, PLACES - 1) or place[1] in (0, self.height - 1)

    def new_food(self):
        free = [(x, y) for y in range(1, self.height - 1) for x in range(1, PLACES - 1)
                if (x, y) not in self.body]
        self.food = free[self.chance() % len(free)]

    def ahead(self, way):
        (x, y), (dx, dy) = self.body[-1], STICK[way]
        return x + dx, y + dy

    def deadly(self, place):
        return self.wall(place) or place in self.body[0 if self.growing else 1:]

    def back(self, way):
        return [-n for n in STICK[way]] == list(STICK[self.direction])

    def steer(self, stick):
        if stick and not self.back(stick):
            self.wanted = stick

    def step(self):
        self.direction = self.wanted
        place = self.ahead(self.direction)
        if self.deadly(place):
            self.state, self.released, self.sound = "over", False, CRASH
            return
        if self.growing:
            self.growing -= 1
        else:
            self.body.pop(0)
        self.body.append(place)
        if place == self.food:
            self.score += 1
            self.growing += 3
            self.sound = EAT
            self.new_food()
        elif self.sound[2] == 0:
            self.sound = TICK

    def frame(self, stick):
        """A frame with the joystick held one way, or None."""
        if self.due("fade", 17) and self.sound[2]:
            self.sound = self.sound[:2] + (self.sound[2] - 1,)
        if self.due("flash", 4):
            self.flash ^= 1
        if self.state == "playing":
            self.steer(stick)
            if self.due("step", min(6 + self.score // 4, 16)):
                self.step()
            return
        self.chance()
        if not stick and self.sound[2] == 0:
            self.released = True
        if stick and self.released:
            self.begin()
            self.new_food()
            self.state = "playing"
            self.steer(stick)

    def player(self):
        """Where a player who does not look far ahead would go."""
        (x, y), (to_x, to_y) = self.body[-1], self.food
        ways = [way for way in STICK if not self.back(way) and not self.deadly(self.ahead(way))]
        return min(ways, default=None, key=lambda way: (
            abs(x + STICK[way][0] - to_x) + abs(y + STICK[way][1] - to_y)))

    def picture(self):
        """The framebuffer's cells and colours."""
        rows, tall = ROWS[self.tv], self.height * 3
        cells, colours = [[0] * 40 for _ in range(rows)], [0] * rows
        for row in range(5, 8):
            cells[row][1:39] = [int(i < self.score) for i in range(38)]
            colours[row] = SCORE[self.tv]
        food = self.food if self.state == "playing" else None
        for row in range(tall):
            colours[9 + row] = OVER[self.tv][self.flash] if self.state == "over" \
                else HUES[self.tv][row * 8 // tall]
            for x in range(PLACES):
                place = (x, row // 3)
                cells[9 + row][1 + x] = int(self.wall(place) or place == food
                                            or (place in self.body and row % 3 < 2))
        return cells, colours


def played(tv, first, start, crash, end, every):
    """A game from the frame `first` of the run to `end`: started at `start` and,
    from `crash` on, let run into a wall. The script of its joystick, the game
    after each of the app's frames as its sound, the picture on the TV in one
    frame of `every`, by its number, and the game at the end."""
    game, script, sounds, pictures, held = Snake(tv), [], [], {}, None
    for frame in range(first, end):
        before = held  # the app has a frame's inputs in the next one
        if frame == start:
            held = "up"
        elif game.state == "playing" and frame < crash:
            held = game.player()
        elif frame >= crash:
            held = None
        if held != before:
            script.append("%d p0 %s\n" % (frame, held or ""))
        game.frame(before)
        sounds.append(game.sound)
        if (frame + 1) % every == 0:  # a frame shows what the one before it made
            pictures[frame + 1] = game.picture()
    return script, sounds, pictures, game
