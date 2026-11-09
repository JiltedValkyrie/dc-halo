"""Holo displays (b30 interior tech objects holo control / panel / state control, seen on a30, b30, b40, c10, c20, c40; her report 2026-10-30: "so dim you cannot see it").

Text pins of src/level.c: a screen whose shader tag path has "holo" is drawn at HOLO_SCREEN_GLOW (1.0, the texture's own level) instead of SCREEN_GLOW (0.58, the engine-glow ruling),
and its extra animated layers (the sliding band and readout, texanim layer rows) play whether or not the model is device driven.
OpenCE: the shader is shader_transparent_generic (sotr), framebuffer blend add, two stage combiners (readout x face alpha, then x constant colour 0 + face x band), maps 0 and 2 slide.
"""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class HoloDisplay(unittest.TestCase):
    def test_full_level_and_name_rule(self):
        self.assertRegex(LEVEL, r"#define HOLO_SCREEN_GLOW 1\.0f")
        self.assertRegex(LEVEL, r"#define SCREEN_GLOW 0\.58f")                       # the other screens keep their ruling
        self.assertIn("else if (draw_unlit) fr = fg = fb = brightness * (draw_holo_screen ? HOLO_SCREEN_GLOW * holo_knob(GH_HL_GLOW) * (holo_knob(GH_HL_BASE) > 0.5f ? 1.0f : 0.0f) : SCREEN_GLOW);", LEVEL)
        i = LEVEL.index("static int shader_is_holo(")
        fn = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn('strstr(name, "holo control")', fn)
        self.assertIn('!strstr(name, "ring")', fn)   # the rings and halos keep their levels

    def test_set_before_the_part_and_cleared_after(self):
        self.assertIn("draw_holo_screen = (draw_unlit && !cinema_mode && shader_is_holo(m, shader)) || viewer_holo;", LEVEL)   # gameplay only; the viewer's holo entry too
        self.assertIn("draw_unlit = 0; draw_holo_screen = 0; draw_sd_screen = 0;", LEVEL)
        self.assertLess(LEVEL.index("draw_holo_screen = (draw_unlit && !cinema_mode && shader_is_holo("), LEVEL.index("draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);"))

    def test_layers_play_without_a_device(self):
        self.assertIn("(texanim_device_driven(&m->ta_hdr) || draw_holo_screen || TA_LAYER_ALWAYS(&m->ta_layer[0])))", LEVEL)


if __name__ == "__main__":
    unittest.main()
