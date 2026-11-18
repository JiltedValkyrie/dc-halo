"""Per-instance detail (LOD) for every model (user decision C, 2026-10-19; docs/PERF_NOTES.md): the pure rule in src/placement_lod.h
(compiled and run on the host) and its wiring in src/level.c draw_models, which must keep heroes, cinematic movie stars and the
Automatic character rule exactly as before."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def draw_models_body():
    start = LEVEL.index("static void draw_models(")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class RuleTests(unittest.TestCase):
    def test_placement_lod_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "placement_lod_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests" / "placement_lod_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("placement lod ok", result.stdout)

    def test_codes_match_level_c(self):
        """placement_lod.h PLOD_* are the src/level.c PLACEMENT_LOD_* codes (and the .pl / OP_LOD / spawn flag values)."""
        self.assertIn("enum { PLACEMENT_LOD_AUTO, PLACEMENT_LOD_HIGH, PLACEMENT_LOD_LOW };", LEVEL)
        header = (ROOT / "src" / "placement_lod.h").read_text(encoding="utf-8")
        self.assertIn("enum { PLOD_AUTO = 0, PLOD_HIGH = 1, PLOD_LOW = 2 };", header)


class WiringTests(unittest.TestCase):
    def test_draw_models_applies_the_rule_to_every_model(self):
        body = draw_models_body()
        self.assertIn('#include "placement_lod.h"', LEVEL)
        self.assertIn("placement_lod_mode(&lod_in)", body)
        # the old character-only gate is gone: the rule sees every model, and only heroes / movie stars are exempt
        self.assertNotIn("mode == IMPOSTOR_DRAW_NEAR && m->character && !m->hero", body)
        # 2026-10-26 (abdcc61, 3123c81): OUTPOST / FIREFIGHT lowest tier (props, pickups, vehicles, lowest-model enemies) is exempt too, so an editor HIGH cannot undo it
        self.assertRegex(body, r"\.exempt = m->hero \|\| \(firefight_mode && m->ff_low_far && !cinema_mode\) \|\| \(cinema_mode && pl->movie_star\) \|\| ff_lowest_tier\(pl\),")
        self.assertRegex(body, r"\.character = m->character")
        self.assertRegex(body, r"\.auto_low = \(\(actor_tris_low && \(int\)placement_order\[k\]\.i != near_ally\) \|\| dist2 > actor_low_d2\)")   # #429: the nearest ally inside the line ignores the 5000 triangle line   # #321: her one distance, squared once per map load (default 12 wu)
        self.assertRegex(body, r"\.list_full = choice\.list_full")          # 'high' still yields when the object share is spent

    def test_rule_runs_after_every_lowering_rule_and_before_the_camera_inside_fix(self):
        body = draw_models_body()
        rule = body.index("placement_lod_mode(&lod_in)")
        self.assertLess(body.index("mode = impostor_choose(&choice)"), rule)
        self.assertLess(body.index("vehicle_lod(&vehicle_defs.types"), rule)    # vehicles too
        self.assertLess(body.index("scenery_low_line()"), rule)   # the far scenery low line (level.c scenery_low_line, the table moved there with DYNAMIC draw distance)
        self.assertLess(rule, body.index("impostor_camera_inside(pl->r"))         # the hollow-model fix still wins
        self.assertLess(rule, body.index("if (mode == IMPOSTOR_DRAW_CARD)"))

    def test_every_source_fills_placement_lod(self):
        self.assertIn("p->lod = placement_lod_byte(r[29]);", LEVEL)              # .pl rows of every kind
        self.assertRegex(LEVEL, r"p->lod=\(uint8_t\)\(\(campaign\.spawns\[a->id\]\.flags&CAMPAIGN_SPAWN_LOD_MASK\)")   # AI spawns
        self.assertIn("p->lod=a->lod;", LEVEL)                                    # cutscene actors (OP_LOD)


if __name__ == "__main__":
    unittest.main()
