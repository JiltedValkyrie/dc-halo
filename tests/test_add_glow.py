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
    def test_the_two_shaders_by_name(self):
        names = re.search(r"static const char \*const ADD_GLOW_SHADERS\[\] = \{([^}]*)\};", LEVEL).group(1)
        self.assertEqual(re.findall(r'"([^"]*)"', names), [r"vehicles\\c_dropship\\shaders\\dropshield tractor beam",
                                                           r"scenery\\c_field_generator\\shaders\\generator shield"])
        self.assertIn("if (!strcmp(name, ADD_GLOW_SHADERS[k])) return 1;", function("shader_add_glow"))

    def test_set_at_load_for_additive_parts_only(self):
        self.assertIn("m->screen_glass = m->screen_open = m->add_glow = 0;", LEVEL)
        self.assertIn("if (m->kind[i] == 2 && shader_add_glow(m, i)) m->add_glow |= 1u << i;", LEVEL)
        self.assertEqual(LEVEL.count("m->add_glow |= "), 1)

    def test_one_x_one_and_unlit_white(self):
        draw = function("draw_regions")
        self.assertIn("m->add_full || (kind == 2 && shader < 32 && (m->add_glow >> shader & 1u)) ? GPU_TEXTURE_HDR(t, add_full)", draw)
        self.assertIn("shader < 32 && (m->add_glow >> shader & 1u) ? add_glow_white :", draw)
        self.assertIn("static const float add_glow_white[3] = { 1.0f, 1.0f, 1.0f };", LEVEL)
        # the tint path is the unlit one: fr = brightness x the tint, never the object lighting
        self.assertIn("else if (draw_tint) { fr = brightness * draw_tint[0];", LEVEL)


if __name__ == "__main__":
    unittest.main()
