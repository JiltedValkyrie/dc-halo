"""#141 (her b12 report: the Covenant dropship's field "you can barely see anything on it"): OpenCE's transparent generic 'add' is ONE x ONE and unlit, and the
port drew a model's additive part SRCALPHA x ONE, lit. The shaders in ADD_GLOW_SHADERS (the dropship's field, the field generator's shield) take the add_full
header and a flat white tint; every other additive part keeps its draw. Source pins only (no assets)."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")


def function(name):
    start = re.search(r"\nstatic [^\n(]*\b" + name + r"\(", LEVEL).start()
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class AddGlowTests(unittest.TestCase):
    def test_the_shaders_by_name(self):
        names = re.search(r"static const char \*const ADD_GLOW_SHADERS\[\] = \{([^}]*)\};", LEVEL).group(1)
        self.assertEqual(re.findall(r'"([^"]*)"', names), [r"vehicles\\c_dropship\\shaders\\dropshield tractor beam",
                                                           r"scenery\\c_field_generator\\shaders\\generator shield",
                                                           r"levels\\a50\\devices\\prison door\\shaders\\prison energy door"])   # F-PRISONDOOR-LOOK: the a50 prison door joins
        self.assertIn("if (!strcmp(name, ADD_GLOW_SHADERS[k])) return 1;", function("shader_add_glow"))

    def test_set_at_load_for_additive_parts_only(self):
        self.assertIn("m->screen_glass = m->screen_open = m->add_glow = m->lock_light = 0;", LEVEL)
        self.assertIn("if (m->kind[i] == 2 && shader_add_glow(m, i)) m->add_glow |= 1u << i;", LEVEL)
        self.assertEqual(LEVEL.count("m->add_glow |= "), 1)

    def test_one_x_one_and_unlit_white(self):
        draw = function("draw_regions")
        self.assertIn("m->add_full || (kind == 2 && shader < 32 && (m->add_glow >> shader & 1u)) ? GPU_TEXTURE_HDR(t, add_full)", draw)
        self.assertIn("shader < 32 && (m->add_glow >> shader & 1u) ? (m == gen_glow_m ? gen_glow_tint : add_glow_white) :", draw)   # white, but a just-hit generator (F-GENSHIELD-RED)
        self.assertIn("static const float add_glow_white[3] = { 1.0f, 1.0f, 1.0f };", LEVEL)
        # the tint path is the unlit one: fr = brightness x the tint, never the object lighting
        self.assertIn("else if (draw_tint) { fr = brightness * draw_tint[0];", LEVEL)


class GeneratorRedTests(unittest.TestCase):
    """#141 F-GENSHIELD-RED: a hit generator shield shifts to red, the same baked texture under a flat tint (Gouache's verdict). OpenCE: stage 3 of `generator shield`
    mixes the change colour C to color1 red by A out = recent shield damage (1.0 on a shield hit, damage.c:994; minus 1/60 a tick, damage.c:2165-2183)."""

    def test_recent_damage_counter(self):
        self.assertIn("#define SHIELD_GEN_RECENT_TICKS 60u", LEVEL)                       # 1/60 a tick
        self.assertIn("static uint8_t shield_gen_recent[SHIELD_GEN_MAX];", LEVEL)         # a byte a generator, beside the 8 B rows
        self.assertIn("shield_gen_recent[g] = SHIELD_GEN_RECENT_TICKS;", function("shield_gen_damage"))   # any shield hit
        tick = function("shield_gens_tick")
        self.assertLess(tick.index("if (shield_gen_recent[g]) shield_gen_recent[g]--;"), tick.index("if (!r || s->shield >= 1.0f) continue;"))   # it decays on a whole shield too
        self.assertIn("static void shield_gens_bind(void) {\n    shield_gen_count = 0;\n    memset(shield_gen_recent, 0, sizeof(shield_gen_recent));", LEVEL)   # a BSP load: at rest
        self.assertIn("shield_gen_recent[g] = 0;", function("shield_gens_reset"))          # a checkpoint revert: at rest
        self.assertEqual(LEVEL.count("shield_gen_recent["), 7)                            # the array, set, decay (x2), reset, the draw's two reads: nothing in gameplay reads it

    def test_tint_is_white_to_red_and_only_the_generator(self):
        glow = function("shield_gen_glow")
        self.assertIn("if (!shield_gen_recent[g]) return;", glow)                         # at rest: white, nothing set
        self.assertIn("gen_glow_tint[0] = 1.0f;", glow)
        self.assertIn("gen_glow_tint[1] = gen_glow_tint[2] = 1.0f - p;", glow)            # lerp(white, (1, 0, 0), P): no hue of our own
        swap = function("shield_gen_swap")
        self.assertLess(swap.index("gen_glow_m = NULL;"), swap.index("if (!shield_gen_count"))   # every placement starts white, also with no generators
        self.assertIn("if (!depleted) { shield_gen_glow(m, g); return 0; }", swap)        # a standing generator only
        self.assertEqual(LEVEL.count("gen_glow_m = "), 2)                                 # NULL, and the generator's model: the dropship's field stays white


if __name__ == "__main__":
    unittest.main()
