"""The needler's needle as the CE shape (Halo: DCE; src/needle_shape.h, level.c draw_projectiles / draw_energy_shot / draw_plasma_floor; docs/archive/feature/WEAPON_AUDIT.md W7).
The numbers and the pure decisions are host tested in C (tests/needle_shape_test.c); the shared shot is tests/energy_glow_test.c (tests/test_energy_glow.py); level.c cannot be built on the host, so its glue is pinned as source text.
Run: python -m unittest tests.test_needle_shape tests.test_energy_glow"""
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
            exe = Path(tmp) / "needle_shape_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/sh4der-core/include"), "-I" + str(ROOT / "third_party/sh4dow-dc/include"),
                                    str(ROOT / "tests/needle_shape_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("needle_shape_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8")
    header = (ROOT / "src/needle_shape.h").read_text(encoding="utf8")

    def test_the_header_is_the_one_source_of_the_needle_numbers(self):
        self.assertIn("#define NEEDLE_LEN_WU 0.18f", self.header)
        self.assertIn("#define NEEDLE_HALF_WU 0.0068f", self.header)
        self.assertIn("#include <sh4zam/shz_sh4zam.h>", self.header)   # the math is SH4ZAM's (AGENTS: SH4ZAM first)
        self.assertNotIn("NEEDLE_TIP", self.header)                      # the tip and the pixel minimum are the shared shot's (energy_glow.h)

    def test_the_needle_branch_is_the_shared_energy_shot(self):
        self.assertIn('#include "needle_shape.h"', self.level)
        self.assertIn('#include "energy_glow.h"', self.level)
        start = self.level.index("        } else if (d->area_cutoff <= 0.0f) {")
        branch = self.level[start:self.level.index("        } else if (p->flags & GP_PF_ATTACHED) {   /* a stuck projectile that is not a needle", start)]
        self.assertNotIn("FX_SHEET_NEEDLE", branch)   # the core is the flash sprite: the needler's map is no longer drawn (0 VRAM)
        self.assertIn("needle_pick_dir(p->vel, attached, needle_last_dir[i].dir, known, dir);", branch)
        self.assertIn("needle_tail(head, dir, tail);", branch)
        self.assertIn("draw_energy_shot(head, tail, NEEDLE_HALF_WU, ENERGY_NEEDLER_RGB);", branch)
        self.assertIn("if (!attached) draw_energy_trail(i, p, head, ENERGY_NEEDLER_RGB);", branch)   # the contrail flies; a stuck needle has none
        self.assertIn("energy_verts_used += before - verts_left;", branch)

    def test_a_stuck_needle_keeps_its_last_direction(self):
        self.assertIn("static struct { uint32_t serial; float dir[3]; int have; } needle_last_dir[GP_MAX_PROJECTILES];", self.level)
        self.assertIn("const int known = needle_last_dir[i].have && needle_last_dir[i].serial == p->serial;", self.level)
        self.assertIn("if (!attached) {\n                for (int k = 0; k < 3; k++) needle_last_dir[i].dir[k] = dir[k];", self.level)

    def test_the_budget_is_unchanged(self):
        self.assertIn("#define FX_VERTEX_RESERVE 1800", self.level)
        gameplay = (ROOT / "src/gameplay.h").read_text(encoding="utf8")
        self.assertIn("#define GP_MAX_PROJECTILES 64", gameplay)

    def test_the_stuck_pulse_and_the_flare_keep_their_calls(self):
        # the stuck pulse is for a stuck projectile that is not a needle (a rocket, a grenade); its zero-length streak is now a round glow (draw_streak)
        self.assertIn("draw_streak(FX_SHEET_FLASH, 1, head, head, 0.016f, argb);", self.level)
        self.assertIn("draw_streak(FX_SHEET_FLASH, 1, p, p, 0.025f + charge * 0.045f, 0xff70ff90u);", self.level)


if __name__ == "__main__":
    unittest.main()
