"""#211 (her b3 log 20261109-v0.77b3-0822): the PARITYTEST HEAPCENSUS burst at a match start.
A: the PARITYTEST HEAPCENSUS list (173-202 rows, 18.8 KB at 11.8 B/ms) went out in one frame = a 1.4-1.6 s hitch; it goes HEAP_CENSUS_SLICE rows a frame now. SERIAL_VERBOSE only, a release image keeps the old burst.
Source pins; no map data needed."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
RUMBLE = (ROOT / "src" / "rumble.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class CensusSlice(unittest.TestCase):
    def setUp(self):
        a = LEVEL.index("#define HEAP_CENSUS_SLICE")
        self.block = LEVEL[LEVEL.rindex("#if SERIAL_VERBOSE", 0, a):LEVEL.index("\n#endif\n", a)]

    def test_slice_is_verbose_only_and_six_rows(self):
        self.assertIn("#define HEAP_CENSUS_SLICE 6u", self.block)
        self.assertIn("static int heap_census_slice(", self.block)

    def test_tick_sends_a_slice_a_frame(self):
        self.assertIn("heap_census_slice(heap_census_where, heap_census_done, HEAP_CENSUS_SLICE)", self.block)
        self.assertIn("heap_census_done += HEAP_CENSUS_SLICE;", self.block)

    def test_release_branch_keeps_the_old_burst(self):
        tail = LEVEL[LEVEL.index("#else\nstatic void heap_census_tick(int playing) {"):]
        self.assertIn("if (serial_verbose) heap_census_walk(heap_census_where, 1);", tail[:400])

    def test_summary_row_only_on_the_last_slice(self):
        self.assertIn("if (skip + max < big_n && skip + max < HEAP_CENSUS_LINES) return 0;", self.block)

    def test_tracker_row(self):
        gaps = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("| F-CENSUS-SLICE (#211 A) |", gaps)


if __name__ == "__main__":
    unittest.main()
