"""#408 (her b30 report: the searchlight beams cut out at prop distance and read as a flat tan solid with a hard bright edge line; her GO 2026-11-15: all of them
far, OpenCE's look). Pins: the beam part alone goes past OBJECT DISTANCE (the lamp body keeps the slider), the cone is ONE x ONE unlit white with the facing fade at any
VOLUMES and no added map 1 layer, and the bake squares the ramp only on the maps where the fixtures' shader is the bitmap's only user."""
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

VOL = "levels\\\\b30\\\\devices\\\\light fixtures\\\\shaders\\\\light fixture vol"


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


LEVEL = read("src/level.c")


def body(start, end):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index(end, i)]


class Shaders(unittest.TestCase):
    def test_the_named_shaders(self):
        self.assertIn('#define BEAM_VOL_SHADER "%s"' % VOL, LEVEL)
        self.assertIn('static const char *const BEAM_FAR_SHADERS[] = { BEAM_VOL_SHADER, "cinematics\\\\effects\\\\lights\\\\shaft open lens\\\\shaders\\\\shaft open lens" };', LEVEL)
        glow = body("static const char *const ADD_GLOW_SHADERS[] = {", "};")
        self.assertIn("BEAM_VOL_SHADER", glow)                                          # the cone: ONE x ONE, unlit (the add_full header)
        self.assertNotIn("shaft open lens", glow)                                       # the shaft: far only, its look is not this
        self.assertIn("        if (m->kind[i] == 2 && shader_beam_far(m, i)) m->beam_far |= 1u << i;   /* #408 */", LEVEL)
        self.assertIn("    m->beam_far = 0;\n", LEVEL)                                  # a reused model row starts clean

    def test_one_number_each_for_brightness_and_softness(self):
        self.assertIn("#define BEAM_VOL_SOFT 1.0f", LEVEL)                              # OpenCE's |N.V|
        self.assertIn("#define BEAM_VOL_GAIN 1.0f", LEVEL)                              # OpenCE's level (Gouache: 0.7 if the wall behind the core cannot be seen)


class Look(unittest.TestCase):
    def test_white_and_fading_with_the_far_reach(self):
        self.assertIn("            draw_beam = kind == 2 && shader < 32 && (m->beam_far >> shader & 1u) ? ((m->add_glow >> shader & 1u) ? 2 : 1) : 0;   /* #408 */\n"
                      "            if (draw_beam == 2) draw_tint = beam_vol_tint;", LEVEL)
        self.assertIn("            draw_tint = NULL;\n            draw_beam = 0;\n", LEVEL)   # the part's state ends with the part

    def test_fade_when_parallel_at_any_volumes(self):
        self.assertIn("        else if (draw_beam == 2 && draw_kind == 2) facing_fade_vertices(m, src, vertex_count, 1);   /* #408", LEVEL)
        fade = body("static __attribute__((noinline)) void facing_fade_vertices(", "\n}\n")
        self.assertIn("const float soft = draw_beam == 2 ? BEAM_VOL_SOFT : jet_knob(GH_PJ_SOFT), f = shz_saturatef(1.0f - soft * (1.0f - cosf_)) * (draw_beam == 2 ? 1.0f : jet_knob(GH_PJ_ALPHA));", fade)
        self.assertLess(LEVEL.index("static uint8_t draw_beam;"), LEVEL.index("static __attribute__((noinline)) void facing_fade_vertices("))

    def test_no_added_map_layer(self):
        self.assertIn("                    if (BEAM_SOFT(m)) break;   /* #194: OpenCE multiplies the beam's map1 into map0; added it was a white bar */\n"
                      "                    if (draw_beam == 2) break;   /* #408", LEVEL)


class Far(unittest.TestCase):
    def test_the_rule(self):
        self.assertIn("static float beam_body_reach(const placement_t *pl) { return !pl->portal_door ? object_reach() : MODEL_FAR; }", LEVEL)
        self.assertIn("    return m->beam_far && pl->kind >= 5 && pl->kind <= 7 && !pl->cinema_anim && !pl->cull && !pl->corpse && !placement_may_card(m, pl);", LEVEL)
        rule = body("static float object_reach_rule(const model_t *m, const placement_t *pl, int *fades) {", "\n}\n")
        self.assertIn("        if (pl->kind <= 4) return pickup_reach();\n"
                      "        if (beam_far_row(m, pl)) return shz_fmaxf(beam_body_reach(pl), xfar_reach());", rule)   # never shorter than the slider gives
        self.assertIn("        return !pl->portal_door ? object_reach() : MODEL_FAR;\n", rule)                          # every other row: as it was

    def test_the_body_keeps_the_slider(self):
        i = LEVEL.index("        beam_only_m = NULL;   /* #408: each placement decides again */")
        loop = LEVEL[i:LEVEL.index("        if (character_hidden(pl, translucent)) continue;", i)]
        self.assertIn("        beam_vol_tint[0] = beam_vol_tint[1] = beam_vol_tint[2] = BEAM_VOL_GAIN;\n", loop)
        self.assertIn("            if (beam_far_row(m, pl) && beam_body_reach(pl) < object_reach_wu) {", loop)
        self.assertIn("                beam_vol_tint[0] = beam_vol_tint[1] = beam_vol_tint[2] = BEAM_VOL_GAIN * fade;\n"
                      "                if (dist2 > body * body) beam_only_m = m;", loop)
        self.assertIn("                else fade = reach_fade(body, dist2);", loop)                                     # inside the slider's reach the body fades as before
        self.assertIn("        if (beam_only_m == m && !translucent) continue;   /* #408", loop)
        self.assertLess(loop.index("if (dist2 > object_reach_wu * object_reach_wu) continue;"), loop.index("if (beam_far_row(m, pl) && beam_body_reach(pl) < object_reach_wu) {"))

    def test_only_the_beam_parts_past_the_body(self):
        reg = body("static void draw_regions(const model_t *m, int lod, int translucent, int variant) {", "\n}\n")
        skip = "            if (m == beam_only_m && !cinema_mode && !(shader >= 0 && shader < 32 && (m->beam_far >> shader & 1u))) continue;   /* #408"
        self.assertIn(skip, reg)
        self.assertLess(reg.index(skip), reg.index("if (ws_cur || shmap_vcur) {"))                    # before every pass a part can take


class Bake(unittest.TestCase):
    def test_squared_only_where_the_fixtures_are_the_only_user(self):
        self.assertEqual(cbm.RAMP_SQUARED_BITMAPS, {"levels\\b30\\devices\\light fixtures\\light fixture ceiling1\\bitmaps\\light fixture vol": ("b30", "c10")})
        text = read("tools/assets/convert_bitmaps.py")
        self.assertIn("        if MAP_ID in RAMP_SQUARED_BITMAPS.get(tag.path.lower(), ()) and bi == 0 and not cc:   # #408\n            img = ramp_squared(img)\n", text)

    def test_the_product(self):
        src = np.zeros((2, 4, 4), np.uint8)
        src[..., 0] = src[..., 1] = src[..., 2] = np.array([0, 128, 204, 255], np.uint8)
        src[..., 3] = np.array([255, 255, 7, 255], np.uint8)
        out = np.asarray(cbm.ramp_squared(Image.fromarray(src, "RGBA")))
        self.assertEqual([int(v) for v in out[0, :, 0]], [0, 64, 163, 255])             # x * x / 255: black and white stay, the middle falls
        self.assertTrue(np.array_equal(out[..., 3], src[..., 3]))                        # alpha is not colour
        self.assertTrue(np.array_equal(out[..., 0], out[..., 2]))


if __name__ == "__main__":
    unittest.main()
