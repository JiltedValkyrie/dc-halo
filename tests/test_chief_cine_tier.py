"""Her word 2026-10-30 (after the b6 x20 shot): on BALANCED the cutscene Chief is HIGH at every distance (level.c chief_balanced_pick, CHIEF_HIGH_ALWAYS 1). Her earlier ruling the same day, HIGH under 5 wu and MEDIUM beyond (hysteresis to 5.5 wu),
stays in the source behind CHIEF_HIGH_ALWAYS 0 and is tested too.
CUTSCENE DETAIL itself stays MEDIUM on Balanced; the other stars and every other preset are untouched. The host test includes the block of level.c as it is."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class ChiefTier(unittest.TestCase):
    def test_wiring(self):
        level = read("src/level.c")
        self.assertIn("#define CHIEF_HIGH_NEAR 5.0f", level)
        self.assertIn("#define CHIEF_HIGH_FAR 5.5f", level)
        self.assertIn("#define CHIEF_HIGH_ALWAYS 1", level)
        self.assertIn("chief_cine_near = video && video->object_detail == VIDEO_OBJECT_DYNAMIC && cine_tier == MODEL_TIER_BALANCED;", level)
        self.assertIn("? chief_balanced_pick(m->tier.rows ? (int)placement_order[k].i + 1 : 0, dist2, model_tier_cinematic(&m->tier, cine_tier,", level)
        menu = read("src/menu.h")
        self.assertIn("#define VIDEO_CUT_DEFAULT 1", menu)   # CUTSCENE DETAIL of Balanced stays MEDIUM

    @unittest.skipUnless(CC, "host gcc missing")
    def test_host(self):
        self.run_host(always=True)

    @unittest.skipUnless(CC, "host gcc missing")
    def test_host_the_five_wu_rule_stays_available(self):
        self.run_host(always=False)

    def run_host(self, always):
        level = read("src/level.c")
        block = level[level.index("#define CHIEF_HIGH_NEAR"):level.index("static unsigned chief_balanced_pick(")]
        fn = level[level.index("static unsigned chief_balanced_pick("):]
        fn = fn[:fn.index("\n}\n") + 3]
        if not always:
            block = block.replace("#define CHIEF_HIGH_ALWAYS 1", "#define CHIEF_HIGH_ALWAYS 0")
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "chief_tier_block.h").write_text(block + fn, encoding="utf8")
            exe = Path(tmp) / "chief_tier.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", tmp, str(ROOT / "tests/chief_tier_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("chief_tier: ok", run.stdout)


class InLevelCinematic(unittest.TestCase):
    """FEATURE_GAPS F83 (her directive 2026-10-31): x30's in-level cinematic (cinematic_on without cinema_mode) draws the Chief as gameplay does; only the baked cutscenes (cinema_mode) keep the full Chief."""

    def test_the_tier_pick_is_the_baked_cutscenes_only(self):
        level = read("src/level.c")
        self.assertIn("cinema_mode && m->chief   /* F83:", level)
        self.assertIn("(cinema_mode || cinematic_on) && m->character && !m->chief ? cine_tier : m->character ? play_tier : hero_tier;", level)   # the Chief of an in-level cinematic: play_tier, the player's own

    def test_the_env_level_is_the_plain_visor_outside_a_baked_cutscene(self):
        level = read("src/level.c")
        self.assertIn("if (m->chief && !cinema_mode && !draw_env_vehicle) draw_env_level = ENV_LEVEL_VISOR;", level)
        i = level.index("draw_env_level = draw_env_vehicle ? ENV_LEVEL_FULL : env_level_for(env_level, cinema_mode, pl->seated);")
        self.assertLess(i, level.index("if (m->chief && !cinema_mode && !draw_env_vehicle) draw_env_level = ENV_LEVEL_VISOR;"))   # a vehicle keeps its own level

    def test_the_mask_pass_and_reflection_x_stay_the_baked_cutscenes(self):
        level = read("src/level.c")
        gate = level[level.index("static int cine_armour_mask_on("):]
        gate = gate[:gate.index("\n}\n")]
        self.assertIn("(cinema_mode || (gallery_on && gallery_baked_entry))", gate)   # no cinematic_on: the in-level scene draws no mask pass
        self.assertNotIn("cinematic_on", gate)


if __name__ == "__main__":
    unittest.main()
