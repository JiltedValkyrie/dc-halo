"""The crowd swarm (her perf order 2026-11-15 via Lead; DEPARTURE perf, campaign only): while more than SWARM_CROWD infection / carrier forms are awake, level.c walks such a form
with point rays (src/swarm_move.h) instead of OpenCE's mover. tests/swarm_move_test.c runs the step on an analytic world; the pins below keep level.c's wiring to the rule."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(name):
    m = re.search(r"^static [^\n(]*\b" + name + r"\([^;\n]*\)\s*\{", LEVEL, re.M)   # the definition, not a prototype
    i = LEVEL.index("{", m.start())
    depth = 0
    for j in range(i, len(LEVEL)):
        depth += {"{": 1, "}": -1}.get(LEVEL[j], 0)
        if depth == 0:
            return LEVEL[m.start():j + 1]
    raise AssertionError(name)


class SwarmStepTests(unittest.TestCase):
    def test_step_on_the_analytic_world(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "swarm_move_test.exe"
            for fast in ([], ["-ffast-math"]):   # the SH-4 build uses -ffast-math (the NaN guard is a bit test)
                subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *fast, "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/swarm_move_test.c"), "-lm", "-o", str(exe)], check=True)
                run = subprocess.run([str(exe)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("0 fails", run.stdout)


class SwarmWiringTests(unittest.TestCase):
    def test_campaign_only_and_only_a_crowd(self):
        frame = function("swarm_frame")
        self.assertIn("if (!campaign_mode || firefight_mode || mp_mode || cinematic_on || !amove_on()) return;", frame)
        self.assertIn("swarm_on = n > SWARM_CROWD;", frame)
        self.assertIn("#define SWARM_CROWD 8", LEVEL)
        self.assertIn("swarm_frame();", LEVEL)

    def test_only_pop_forms_after_the_travel_lod(self):
        travel = function("actor_move_travel")
        self.assertLess(travel.index("travel_lod_skip("), travel.index("swarm_walk(slot,pos,delta)"))
        self.assertIn("(a->kind==GP_INFECTION || a->kind==GP_CARRIER) && !(a->ai_flags&GP_AI_SEATED)", travel)
        self.assertIn("if(r>=0) return r;", travel)   # -1: the mover takes the step
        self.assertTrue(travel.rstrip().endswith("return actor_move_slot(user,slot,pos,delta);\n}"))

    def test_the_rays_see_the_level_the_hulls_and_the_doors(self):
        self.assertIn("coll_trace(a, b, 0.0f, &t)", function("swarm_ray"))
        self.assertIn("vehcoll_trace(&vehicle_coll, &vehicles, &vehicle_defs, a, b, 0.0f, -1, 0, &t)", function("swarm_ray"))
        self.assertIn("bip_world_clip(origin, pos, radius, amove_origin_lift(&who), n)", function("swarm_walk"))

    def test_the_run_over_never_takes_the_swarm(self):
        self.assertNotIn("actor_move_travel", function("vehicle_runover_frame"))
        self.assertNotIn("swarm_walk", function("vehicle_runover_frame"))


if __name__ == "__main__":
    unittest.main()
