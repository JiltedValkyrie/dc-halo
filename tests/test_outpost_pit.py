"""OUTPOST contract 3 river pocket kill (src/outpost_pit.h; Halo: DCE DEPARTURE, her ruling 2026-10-29), host tested in C (tests/outpost_pit_test.c), tied to PIT_SHIELD and wired in level.c.
Run: python -m unittest tests.test_outpost_pit"""
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Pit(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "outpost_pit_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/outpost_pit_test.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("outpost_pit_test: ok", run.stdout)

    def test_box_sits_behind_the_shield(self):
        for p in (str(ROOT), str(ROOT / "tools" / "assets")):
            if p not in sys.path:
                sys.path.insert(0, p)
        import arena_bake
        d = arena_bake.PIT_SHIELD
        h = (ROOT / "src/outpost_pit.h").read_text(encoding="utf8")
        v = {k: float(m) for k, m in re.findall(r"#define (OPT_[XYZ][01]) (-?[\d.]+)f", h)}
        self.assertEqual(v["OPT_X1"], d["c"][0])                       # the wall's x
        self.assertGreaterEqual(v["OPT_Y0"], d["c"][1] - d["half"])    # inside the wall's span ...
        self.assertLessEqual(v["OPT_Y1"], d["c"][1] + d["half"])
        self.assertLess(v["OPT_Z1"], 57.9)                             # ... under the bank

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('#include "outpost_pit.h"', level)
        tick = level[level.index("static void firefight_pit_tick(void) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("opt_in_pocket(ff.contract, a->pos)", tick)
        self.assertIn("ff_is_bot_id(a->id)", tick)
        self.assertIn("gameplay_damage_actor(&gameplay, i, 1.0e6f, &combat_world);", tick)
        ft = level[level.index("static void firefight_tick(float dt, int accept, int back) {"):][:400]
        self.assertIn("firefight_pit_tick();", ft)


if __name__ == "__main__":
    unittest.main()
