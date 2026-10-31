"""FIREFIGHT's loot beacons (Halo: DCE DEPARTURE; src/ff_beacon.h, level.c draw_loot_beacons; docs/archive/firefight/FIREFIGHT.md "Loot beacons").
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

    def test_floor_glow_for_every_pickup_and_the_shaft_as_before(self):
        level = self.level.replace("\r\n", "\n")
        body = level[level.index("static void draw_loot_beacons(void) {"):level.index("static void draw_projectiles(void) {")]
        self.assertIn("draw_floor_glow(p->pos, FFL_FLOOR_HALF, ffl_scale(rgb, FFL_FLOOR_LEVEL))", body)   # one flat glow, the beam colour of the kind, while it lies there
        # her ruling 2026-10-25 "leave the spires up": the shaft, its pulsing base glow and the rising spark stand on every pickup until it is taken, as HEAD b5ca922 drew them (no clock, no fade-out)
        for line in ("draw_streak(FX_SHEET_FLASH, 1, top, base, FFL_SHAFT_WIDTH, ffl_scale(rgb, 0.55f * pulse));",
                     "draw_streak(FX_SHEET_FLASH, 1, glow_top, base, FFL_GLOW_SIZE * pulse, ffl_scale(rgb, 0.8f * pulse));",
                     "draw_streak(FX_SHEET_FLASH, 1, spark_top, spark, FFL_SPARK_SIZE, ffl_scale(0xffffffffu, 1.0f - rise));"):
            self.assertIn(line, body)
        for gone in ("born", "ffl_spire", "ffl_track", "SPIRE_TICKS"):
            self.assertNotIn(gone, level[level.index("static void draw_floor_glow("):level.index("static void draw_projectiles(void) {")])
        glow = level[level.index("static void draw_floor_glow("):level.index("static void draw_loot_beacons(void) {")]
        self.assertIn("glow_quad(quad, argb);", glow)                                                      # the quad goes through glow_quad, which draws and counts it
        self.assertIn("FFL_FLOOR_LIFT", glow)
        quad = level[level.index("static void glow_quad("):level.index("static void draw_floor_glow(")]
        self.assertIn("verts_left = verts_left > 4 ? verts_left - 4 : 0;", quad)                           # 4 vertices a glow, counted (the beacon quad still costs 4 of the budget)
        self.assertIn("if (verts_left <= 12 || !fx_sheet_ready(FX_SHEET_FLASH)) return;", quad)
        self.assertIn("fx_hdr[FX_SHEET_FLASH][1]", quad)                                                   # the additive flash sprite
        beacon = (ROOT / "src/ff_beacon.h").read_text(encoding="utf8")
        for gone in ("FFL_SPIRE", "ffl_track", "ffl_spire_alpha", "FFL_SEEN_MAX"):
            self.assertNotIn(gone, beacon)

    def test_called_once_after_the_projectiles(self):
        self.assertEqual(self.level.count("draw_loot_beacons()"), 1)   # the one call (the definition says (void))
        self.assertIn("FX_TIMED(2, draw_projectiles()));\n        PROFILE_JOB(FP_FX, FX_TIMED(2, draw_loot_beacons()));", self.level.replace("\r\n", "\n"))

    def test_budget_and_min_width_restored(self):
        body = self.level[self.level.index("static void draw_loot_beacons(void) {"):self.level.index("static void draw_projectiles(void) {")]
        self.assertIn("drawn >= FFL_MAX", body)
        self.assertIn("floors < FFL_FLOOR_MAX", body)
        self.assertIn("streak_min_px = old_min;", body)
        self.assertIn("shz_fmodf(", body)


if __name__ == "__main__":
    unittest.main()
