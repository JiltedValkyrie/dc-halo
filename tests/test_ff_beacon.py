"""FIREFIGHT's loot beacons (Halo: DCE DEPARTURE; src/ff_beacon.h, level.c draw_loot_beacons; docs/plans/FIREFIGHT.md "Loot beacons").
Numbers are host tested in C (tests/ff_beacon_test.c); level.c's glue is pinned as source text. Run: python -m unittest tests.test_ff_beacon"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ff_beacon_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/ff_beacon_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ff_beacon_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_firefight_only(self):
        self.assertIn("if (!firefight_mode || verts_left <= FFL_VERTS) return;", self.level)   # the campaign draws nothing
        self.assertIn('#include "ff_beacon.h"', self.level)

    def test_called_once_after_the_projectiles(self):
        self.assertEqual(self.level.count("draw_loot_beacons()"), 1)   # the one call (the definition says (void))
        self.assertIn("FX_TIMED(2, draw_projectiles()));\n        PROFILE_JOB(FP_FX, FX_TIMED(2, draw_loot_beacons()));", self.level.replace("\r\n", "\n"))

    def test_budget_and_min_width_restored(self):
        body = self.level[self.level.index("static void draw_loot_beacons(void) {"):self.level.index("static void draw_projectiles(void) {")]
        self.assertIn("drawn < FFL_MAX", body)
        self.assertIn("p->occupied", body)
        self.assertIn("streak_min_px = old_min;", body)
        self.assertIn("shz_fmodf(", body)


if __name__ == "__main__":
    unittest.main()
