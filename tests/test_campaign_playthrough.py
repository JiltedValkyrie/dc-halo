"""FEATURE_GAPS F14: the campaign playthrough driver as the regression net of the compiled campaigns.

tests/campaign_playthrough_test.c plays every built map's REAL package (src/campaign.c: the validator and the VM) with a trigger director (the player walks into the trigger volumes, the
encounters die in turn) for 45 game minutes and checks every event the VM raises: CAMP_MOVIE needs a scene of that map's cinematics.bin, CAMP_BSP a named BSP, every event is acked. This test
builds the driver, runs it over every built map and pins a floor under what the scripts reach (finished tracks, BSP switches, scenes played), so a compiler change that strands scripts shows
up here. A map whose package is not built is skipped; without a host compiler the test FAILS under CAMPAIGN_STRICT=1 and skips otherwise. It cannot cover what only the level does (BSP
geometry, actors, rendering, audio): see docs/plans/FEATURE_GAPS.md "Simulator"."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
CC = shutil.which(os.environ.get("CC", "gcc"))
MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # a10 has its own harness (test_campaign_integration)
# floors under the 2026-10-30 baseline: tracks that reached their END, scenes played, BSP switches
FLOOR = {"a30": (48, 0, 3), "a50": (39, 0, 0), "b30": (33, 1, 5), "b40": (62, 1, 8), "c10": (42, 1, 9), "c20": (71, 1, 2), "c40": (5, 1, 6), "d20": (47, 4, 7), "d40": (39, 2, 6)}   # 80 % of the baseline (a movie count is a small integer: its floor is the baseline itself; a30 / a50 play none, a50 switches nothing)


@unittest.skipUnless(CC or os.environ.get("CAMPAIGN_STRICT") == "1", "no host compiler (set CAMPAIGN_STRICT=1 to fail instead)")
class Playthrough(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise AssertionError("CAMPAIGN_STRICT=1 and no host compiler on PATH")
        cls.tmp = tempfile.TemporaryDirectory()
        exe = Path(cls.tmp.name) / "playthrough.exe"
        subprocess.run([CC, "-std=c99", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-Dmemalign(a,n)=malloc(n)",
                        str(ROOT / "tests/campaign_playthrough_test.c"), str(ROOT / "src/campaign.c"), str(ROOT / "src/autosave.c"), "-lm", "-o", str(exe)], check=True, capture_output=True)
        built = [m for m in MAPS if (BUILD / m / "campaign" / f"{m}.dccp").exists()]
        cls.rows = {}
        if built:
            run = subprocess.run([str(exe), str(BUILD), *built], capture_output=True, text=True)
            cls.returncode = run.returncode
            cls.stdout = run.stdout
            for line in run.stdout.splitlines():
                if line.startswith("{"):
                    row = json.loads(line)
                    cls.rows[row["map"]] = row

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_no_violation_on_any_map(self):
        if not self.rows:
            self.skipTest("no built campaign package")
        self.assertEqual(0, self.returncode, self.stdout)
        for m, row in self.rows.items():
            self.assertNotIn("error", row, row)
            self.assertEqual(0, row["violations"], row)

    def test_every_built_map_reaches_its_floor(self):
        if not self.rows:
            self.skipTest("no built campaign package")
        for m, row in self.rows.items():
            ended, movies, bsps = FLOOR[m]
            self.assertGreaterEqual(row["ended"], ended, row)
            self.assertGreaterEqual(row["movies"], movies, row)
            self.assertGreaterEqual(row["bsp_switches"], bsps, row)
            self.assertLessEqual(row["movies"], 40, row)   # a scene that loops without end would show here

    def test_movies_name_scenes_of_the_package(self):
        if not self.rows:
            self.skipTest("no built campaign package")
        for m, row in self.rows.items():
            if row["movies"]:
                self.assertGreater(row["scenes"], 0, (m, row))


if __name__ == "__main__":
    unittest.main()
