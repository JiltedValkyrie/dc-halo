"""#210 (her b4 shot: REC ROOM at 320x240 sat low, a black band on top and the bottom cut): the maths of the fix, from KOS's own mode table (third_party/KallistiOS video.c) and level.c.

KOS DM_320x240_NTSC starts the picture at field line 24 and ends its border at 263, past the 262 lines of the field; DM_640x480_NTSC_IL starts at frame line 36 = field line 18 and ends
at 516 = 258. level_pvr_start takes the 320x240 entry with the 480i start: bitmapy 18, border 18..257 (240 lines). Six lines of 240 are 2.5 %: the band she saw (about 3 %)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VIDEO = ROOT / "third_party/KallistiOS/kernel/arch/dreamcast/hardware/video.c"
LEVEL = ROOT / "src/level.c"


def mode(text, name):
    """(scanlines, clocks, bitmapx, bitmapy, scanint1, scanint2, borderx1, borderx2, bordery1, bordery2) of the vid_builtin entry `name`."""
    at = text.index("/* " + name + " */")
    nums = re.findall(r"-?\d+", text[text.index("{", at):text.index("}", at)].split("\n", 6)[6])
    return tuple(int(n) for n in nums[:10])


@unittest.skipUnless(VIDEO.exists(), "third_party/KallistiOS is not checked out")
class Offset(unittest.TestCase):
    def setUp(self):
        text = VIDEO.read_text(encoding="utf-8", errors="replace")
        self.ntsc240 = mode(text, "DM_320x240_NTSC")
        self.il480 = mode(text, "DM_640x480_NTSC_IL")

    def test_kos_table_reads_as_expected(self):
        self.assertEqual(self.ntsc240[:4], (262, 857, 164, 24))
        self.assertEqual(self.ntsc240[8:], (24, 263))
        self.assertEqual(self.il480[:4], (524, 857, 164, 18))
        self.assertEqual(self.il480[8:], (36, 516))

    def test_the_stock_mode_is_low_and_overruns_the_field(self):
        scan, _clk, _bx, bitmapy, *_rest, y1, y2 = self.ntsc240
        self.assertEqual(y2 - y1 + 1, 240)
        self.assertGreater(y2, scan, "the bottom border ends past the field's last line: the cut she saw")
        field_start_480i = self.il480[8] // 2   # frame lines -> field lines
        self.assertEqual(bitmapy - field_start_480i, 6)   # six lines low
        self.assertAlmostEqual(6 / 240, 0.025)   # about 3 % of the picture

    def test_level_c_takes_the_480i_start_and_stays_in_the_field(self):
        level = LEVEL.read_text(encoding="utf-8", errors="replace")
        match = re.search(r"m\.bitmapy = (\d+); m\.bordery1 = (\d+); m\.bordery2 = (\d+) \+ (\d+);", level)
        self.assertIsNotNone(match)
        bitmapy, y1, y2_start, span = (int(g) for g in match.groups())
        self.assertEqual((bitmapy, y1), (self.il480[8] // 2, self.il480[8] // 2))   # the 480i start, in field lines
        self.assertEqual(span + 1, 240)   # the picture's 240 lines
        self.assertLessEqual(y2_start + span, self.ntsc240[0])   # the last line is inside the 262-line field
        self.assertEqual(y2_start + span, 257)


if __name__ == "__main__":
    unittest.main()
