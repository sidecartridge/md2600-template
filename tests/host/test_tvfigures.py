"""The board's figures for each TV standard (rp/src/tvsetting.c) agree with
the 2600 program's (target/atari2600/src/handrom.asm): a frame's lines."""

import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def asm_lines(text: str) -> dict:
    """The "NNN in all" lines of each branch of the ROM's TV block."""
    block = text[text.index("IF TV_NTSC"):text.index("ENDIF", text.index("IF TV_NTSC"))]
    ntsc, pal = block.split("ELSE")
    total = lambda part: int(re.search(r"(\d+) in all", part).group(1))
    return {"NTSC": total(ntsc), "PAL": total(pal)}


def c_lines(text: str) -> dict:
    return {m.group(1): int(m.group(2)) for m in re.finditer(
        r'\.name = "(\w+)", \.lines = (\d+)', text)}


class TvFigures(unittest.TestCase):
    def test_lines_agree(self):
        rom = asm_lines((REPO / "target/atari2600/src/handrom.asm").read_text())
        board = c_lines((REPO / "rp/src/tvsetting.c").read_text())
        self.assertEqual(rom, {"PAL": 312, "NTSC": 262})
        self.assertEqual(board, rom)


if __name__ == "__main__":
    unittest.main()
