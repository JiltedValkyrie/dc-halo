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
    """FEATURE_GAPS F83 + F85 (her directives 2026-10-31): x30's in-level cinematic (cinematic_on without cinema_mode) draws the Chief as gameplay does: Halo's low model, the plain visor, and the free glint;
    only the baked cutscenes (cinema_mode) and the viewer keep the full Chief tiers."""

    def test_the_tier_pick_is_the_baked_cutscenes_only(self):
        level = read("src/level.c")
        self.assertIn("MODEL_TIER_FIDELITY : cinema_mode && m->chief", level)   # the baked cutscenes only (F83); the rule is explained in the comment above the statement
        self.assertIn("            : chief_low_only(m) ? MODEL_TIER_PERFORMANCE", level)
        self.assertIn("static int chief_low_only(const model_t *m) { return m->chief && !cinema_mode && !gallery_on && !m->alt_campaign; }", level)   # F85: gameplay, in-level scenes, body and corpse: the low at every OBJECT DETAIL
        self.assertIn(": cinema_mode ? (m->cine_hero ? cine_tier : MODEL_TIER_PERFORMANCE)", level)   # F-CUTSCENE-DETAIL: CUTSCENE DETAIL is the heroes'
        self.assertIn(": cinematic_on && m->character && !m->chief ? cine_tier : m->character ? play_tier : hero_tier;", level)   # in-level scenes and play as before

    def test_the_hero_list(self):
        level = read("src/level.c")
        body = level.split("static int cine_hero_name(")[1].split("static model_t *viewmodel;")[0]
        for name in ("cyborg", "cortana", "captain", "monitor", "pilot", "marine_suicidal"):
            self.assertIn('"characters\\\\' + name + '"', body)
        self.assertIn('"cinematics\\\\johnson"', body)
        self.assertIn('map_current() == MAP_A10 && !strncmp(name, "characters\\\\marine_armored", 25)', body)   # the length is the string's
        self.assertEqual(len("characters\\marine_armored".replace("\\", "\\")), 25)

    def test_the_env_level_is_the_plain_visor_outside_a_baked_cutscene(self):
        level = read("src/level.c")
        self.assertIn("if (m->chief && !cinema_mode && !draw_env_vehicle) draw_env_level = ENV_LEVEL_VISOR;", level)
        i = level.index("draw_env_level = draw_env_vehicle ? ENV_LEVEL_FULL : env_level_for(env_level, cinema_mode, pl->seated);")
        self.assertLess(i, level.index("if (m->chief && !cinema_mode && !draw_env_vehicle) draw_env_level = ENV_LEVEL_VISOR;"))   # a vehicle keeps its own level

    def test_the_glint_is_free_and_always_on_for_the_chief(self):
        """F85: no ARMOUR / CHARACTER SHINE value (draw_env_on), QUALITY preset, OBJECT DETAIL tier or DYNDIST step gates the mask pass; only a missing base pass skips it."""
        level = read("src/level.c")
        gate = level[level.index("static int cine_armour_mask_on("):]
        gate = gate[:gate.index("\n}\n")]
        self.assertIn("if (!takes_glint || draw_env_base_missing || !m->env", gate)
        self.assertNotIn("draw_env_on", gate)
        self.assertNotIn("armour_refl", gate)
        self.assertNotIn("cinematic_on", gate)
        self.assertIn("draw_env_light[0] * chief_glint_gain(m) > ARMOUR_BAKED_REFLECTION", gate)   # alpha x REFLECTION X above the 0.5 baked into the colour map

    def test_reflection_x_scales_the_glint_everywhere_but_the_visor_stays_as_f83(self):
        level = read("src/level.c")
        self.assertIn("static float chief_refl_scale(const model_t *m) { return m->chief && (tuners_live() || cinema_mode) ? chief_knob(GH_CH_REFL) : 1.0f; }", level)   # the visor alpha: unchanged (F83)
        self.assertIn("static float chief_glint_gain(const model_t *m) { return m->chief && !(tuners_live() || cinema_mode) ? chief_knob(GH_CH_REFL) : 1.0f; }", level)   # the glint takes the rest
        self.assertIn("draw_ring_gain = chief_glint_gain(m);\n                draw_ring_part(m, part, (unsigned)shader, ARMOUR_BAKED_REFLECTION);\n                draw_ring_gain = 1.0f;", level)
        ring = level[level.index("static void draw_ring_part("):]
        ring = ring[:ring.index("\n}\n")]
        self.assertIn("draw_env_light[0] * draw_ring_gain > alpha_sub ? draw_env_light[0] * draw_ring_gain - alpha_sub : 0.0f", ring)

    def test_a_missing_base_pass_skips_the_glint_not_a_preset(self):
        level = read("src/level.c")
        self.assertIn("draw_env_base_missing = translucent && placement_drew && fade >= 1.0f && !drew;\n            if (draw_env_base_missing)\n                draw_env_on = 0;", level)

    def test_the_glint_costs_no_budget_counter(self):
        """It is not in any DYNDIST / FRAME FAR / vertex-list accounting: the mask pass is drawn from the translucent walk with draw_ring_part (no verts_left charge of its own beyond the part's list entry), and none of the controllers names it."""
        for name in ("src/dyndist.h", "src/framefar.h"):
            text = read(name)
            self.assertNotIn("cine_armour_mask", text)
            self.assertNotIn("glint", text.lower())
        level = read("src/level.c")
        for fn in ("static void dd_frame(", "static void frame_far_frame("):
            body = level[level.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertNotIn("cine_armour_mask_on", body)
            self.assertNotIn("draw_ring_part", body)


if __name__ == "__main__":
    unittest.main()
