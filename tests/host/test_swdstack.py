"""swd.py's stack: the deepest word that is no mark any more."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "dev"))
import swd  # noqa: E402


class StackUsed(unittest.TestCase):
    def test_depth(self):
        mark = struct.pack("<I", swd.STACK_MARK)
        # 16 bytes marked of 24: the stack grows down from the end.
        self.assertIsNone(swd.stack_used(mark * 4, 24))
        self.assertEqual(swd.stack_used(mark * 3 + b"used", 24), 12)
        # What lies deeper counts, marks above it or not.
        self.assertEqual(swd.stack_used(mark + b"used" + mark * 2, 24), 20)
        self.assertEqual(swd.stack_used(b"used" * 4, 24), 24)


if __name__ == "__main__":
    unittest.main()
