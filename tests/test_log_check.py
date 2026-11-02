"""Serial log check (Junior, QA): tools/log_check.py reads the boot-check rows of a b-image log and gives one PASS / FAIL / NONE line each."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import log_check as lc

GOOD = """VIDEO preset=BALANCED res=640x480 AA=2X draw=DYNAMIC
HEAP after load: free 3755 KB, arena free 479 KB
VRAM LEDGER: end of load: 463 KB free (reserve 448 KB), cards 0 KB
BOMBARD tag 2618 range 7.0 matched 3
START POINT: opening ran quiet, 823 ticks, ended, 206 ms
PLAYERPOS -338.6 27.2 39.6 yaw=0.00 map=a30_b vehicle_type=-1
SFX block v_aussie_c (5 clips) NOT loaded: no AICA room for 15 KB (resident 1733 KB, budget 1787 KB, pinned 1733 KB)
"""


def by_name(text):
    return {n: (s, d) for s, n, d in lc.check(text)}


class LogCheck(unittest.TestCase):
    def test_a_clean_log_passes_every_check(self):
        res = by_name(GOOD)
        for name in ("VIDEO", "HEAP", "VRAM", "UPFAIL", "BOMBARD", "START", "PLAYERPOS"):
            self.assertEqual("PASS", res[name][0], (name, res[name]))
        self.assertIn("1733 / 1787", res["SFX"][1])

    def test_each_failure_is_caught(self):
        self.assertEqual("FAIL", by_name(GOOD.replace("free 3755 KB", "free 626 KB"))["HEAP"][0])
        self.assertEqual("FAIL", by_name(GOOD.replace("463 KB free", "400 KB free"))["VRAM"][0])
        self.assertEqual("FAIL", by_name(GOOD + "Texture upload failed: 128x128\n")["UPFAIL"][0])
        self.assertEqual("FAIL", by_name(GOOD.replace("matched 3", "matched 0"))["BOMBARD"][0])
        self.assertEqual("FAIL", by_name(GOOD.replace("ticks, ended", "ticks, cap"))["START"][0])
        self.assertEqual("FAIL", by_name(GOOD.replace("-338.6", "nan"))["PLAYERPOS"][0])

    def test_a_missing_row_is_none_not_fail(self):
        res = by_name("HEAP after load: free 3000 KB\n")
        self.assertEqual("NONE", res["VIDEO"][0])
        self.assertEqual("NONE", res["BOMBARD"][0])
        self.assertEqual("PASS", res["UPFAIL"][0])


if __name__ == "__main__":
    unittest.main()
