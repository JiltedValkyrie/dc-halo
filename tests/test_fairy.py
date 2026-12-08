"""FAIRY 2026-10-24 (user): the cone's tip under the heel (tests/fairy_tip_test.c with level.c's own FAIRY_* numbers), every visible character within 20 wu,
half-dark floor shadows, FOGGY HILL (HIGH)'s gameplay soft casters. OpenCE has no FAIRY: a Dreamcast departure."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from test_depth_cues import ROOT, LEVEL, function

SHADOW_H = (ROOT / "src/shadow.h").read_text(encoding="utf-8")


def level_define(name):
    m = re.search(r"#define " + name + r" ([0-9.]+f)", LEVEL)
    assert m, name
    return m.group(1)


class Tip(unittest.TestCase):
    def test_marine_turning_walking_growing(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        defs = [f"-D{n}={level_define(n)}" for n in ("FAIRY_HEEL_BACK", "FAIRY_FOOT_SCALE", "FAIRY_FOOT_MIN", "FAIRY_FOOT_MAX")]
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *defs, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/fairy_tip_test.c"), str(ROOT / "src/shadow.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("fairy_tip_test: ok", out.stdout)
        self.assertIn("3.0 .. 9.0 radii", out.stdout)   # the cone grew over the whole range


class Wiring(unittest.TestCase):
    def test_range_strength_and_caps(self):
        self.assertIn("#define SHADOW_FAIRY_RANGE 20.0f", SHADOW_H)
        self.assertIn("#define SHADOW_FLOOR_STRENGTH 0.5f", SHADOW_H)
        self.assertIn("#define SHADOW_FAIRY_CASTERS 32", SHADOW_H)
        self.assertIn("#define SHADOW_QUEUE 32", SHADOW_H)
        draw = function("draw_shadows")
        self.assertIn("shadow_fairy_range_fade(shz_sqrtf(q->dist2), reflection_zoom())", draw)   # x the scope's zoom
        self.assertIn("cone_q.diameter = 1e30f", draw)   # a cone takes its range, not the 30-45 px size fade
        self.assertIn("intensity *= SHADOW_FLOOR_STRENGTH;", draw)   # every floor shadow: blobs, boxes, cones
        self.assertLess(draw.index("intensity *= SHADOW_FLOOR_STRENGTH;"), draw.index("if (fig_f) {   /* FAIRY: a cone per foot"))   # before the cone / blob split
        self.assertIn("SHADOW_FLOOR_STRENGTH * intensity * fade", function("sb_draw"))   # the bench draws what the game draws

    def test_foggy_hill_high(self):
        hero = function("shadow_soft_hero")
        self.assertIn("if (shadow_in_cutscene()) return soft_casters < SOFT_CASTERS;", hero)
        self.assertIn("return soft_casters < shadow_soft_actors;", hero)
        self.assertIn("!m->character", hero)   # characters only: no vehicle, no prop
        self.assertIn("pl->corpse", hero)
        self.assertIn("shadow_soft_actors = video_shadow_soft_actors[s];", LEVEL)


if __name__ == "__main__":
    unittest.main()
