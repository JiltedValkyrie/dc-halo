"""FIREFIGHT's bigger, easier to see bullets (Halo: DCE DEPARTURE; src/ff_bullets.h, level.c draw_projectiles / draw_proj_streak / the tracers; docs/archive/firefight/FIREFIGHT.md "Bullets").
The numbers are host tested in C (tests/ff_bullets_test.c); level.c cannot be built on the host, so its glue is pinned as source text: the campaign's own calls stay as they were.
Run: python -m unittest tests.test_ff_bullets"""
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
            exe = Path(tmp) / "ff_bullets_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/ff_bullets_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ff_bullets_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_the_campaign_calls_are_unchanged(self):
        self.assertIn("if (!firefight_mode) { draw_streak(sheet, add, head, tail, size, argb); return; }", self.level)   # the wrapper falls through outside FIREFIGHT
        self.assertIn("if (!d || (d->render_class == WPN_RENDER_BULLET && !firefight_mode)) continue;", self.level)      # a bullet is only drawn in FIREFIGHT
        self.assertIn("else if(tracer_round) add_bullet_tracer(start,end);", self.level)                                    # the player's tracer outside FIREFIGHT (#172: the tracer rounds only)
        self.assertIn("else add_tracer(s[i].origin, end, 0.07f, 0.012f, 0xffffe0a0u);", self.level)                        # the vehicle gun's
        self.assertIn("streak_min_px = firefight_mode ? FFB_MIN_PX : 0.6f;", self.level)
        self.assertIn("    streak_min_px = 0.6f;\n}", self.level)                                                           # reset at the end of draw_projectiles

    def test_every_projectile_streak_goes_through_the_wrapper(self):
        start = self.level.index("static void draw_projectiles(void) {")
        end = self.level.index("static void update_tracers(float dt) {")
        body = self.level[start:end]
        # the flare of the plasma pistol (before the loop), the grenade balls and the stuck needle's pulse keep draw_streak; every other streak of a flying projectile is enlarged.
        # The plasma bolts and the needle are the shared energy shot (src/energy_glow.h): draw_energy_shot enlarges them itself (ffb_size, no white core).
        loop = body[body.index("for (int i = 0; i < GP_MAX_PROJECTILES; i++) {"):body.index("for (int i = 0; i < MAX_TRACERS; i++) {")]
        wrapped = loop.count("draw_proj_streak(")
        self.assertEqual(wrapped, 5, wrapped)   # bullet, tracer shell and mortar (2), rocket, needle in flight (the fallback for a class that is not a needle)
        self.assertEqual(loop.count("draw_energy_shot("), 3)   # the plasma bolt, the needle and the plasma grenade glow (0bd3ca14, tests/test_plasma_glow.py)
        self.assertIn("ffb_color(gameplay_factions_hostile(&gameplay, GP_PLAYER_FACTION, p->faction))", loop)

    def test_every_hitscan_shot_gets_a_tracer_in_firefight(self):
        self.assertIn("if(pd && (pd->contrail_tag!=WPN_NONE || firefight_mode)) {", self.level)
        self.assertIn("if (pd && (pd->contrail_tag != WPN_NONE || firefight_mode)) {", self.level)
        self.assertIn("add_tracer(start,end,FFB_TRACER_LIFE,FFB_TRACER_SIZE,FFB_FRIEND_RGB);", self.level)

    def test_the_core_is_budgeted(self):
        self.assertIn("if (verts_left > FFB_CORE_VERTS) draw_streak(FX_SHEET_FLASH, 1, head, tail, ffb_core_size(size), FFB_CORE_RGB);", self.level)
        self.assertIn("if (firefight_mode && verts_left > FFB_CORE_VERTS) {", self.level)
        self.assertIn('#include "ff_bullets.h"', self.level)


if __name__ == "__main__":
    unittest.main()
