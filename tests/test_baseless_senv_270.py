"""#270 (her x10 bridge shot vs PC 003117: a bright teal strip along the rail, ours a hole): a10 / d40 `monitor glow` and d40 `burnt flourescent off` are senv
with no base map. draw_list skipped them; now they draw untextured (white x the vertex light, OpenCE's default bitmap for a null map) and a base-less senv with a
self-illumination row takes the #103 ONE / ONE glow pass (light + mask x colour). Source pins: level.c cannot be built on the host."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(head):
    i = LEVEL.index(head)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class BaselessSenv(unittest.TestCase):
    def test_base_pass_draws_untextured(self):
        dl = body("static void draw_list(int translucent) {")
        self.assertIn("const int baseless = !translucent && kind == 0 && materials[c->material].base == 0xFFFFFFFFu;", dl)
        self.assertIn("if (!t && kind != 4 && !baseless) continue;", dl)
        self.assertIn("const pvr_poly_hdr_t *header = baseless ? &flat_model_header : !t ? &glass_header :", dl)
        self.assertNotIn("if (!t && kind != 4) continue;", dl)

    def test_vertex_light_not_the_layer(self):
        self.assertIn("if (!lm_layer_on() || lm_texture[c->material] < 0 || material_texture[c->material] < 0) return 0;", body("static int lm_take(const bsp_chunk *c) {"))

    def test_glow_pass_takes_baseless(self):
        take = body("static void space_glow_take(void) {")
        self.assertIn("if (!material_si || !material_si_tex) return;", take)   # every BSP, not only a10_space
        self.assertIn("(materials[i].base != 0xFFFFFFFFu && (!space_exterior || !shader || strncmp(shader, ", take)
        self.assertIn("material_si[i] = -1;", take)   # not the F82 multiply as well
        glow = body("static void draw_space_glow(void) {")
        self.assertIn("(material_texture[c->material] >= 0 && !texture_land(material_texture[c->material]))", glow)
        self.assertIn("campaign_mode && !cinema_mode ? gameplay.tick :", glow)   # the clock of draw_self_illum
        self.assertIn("cx.blend.src = PVR_BLEND_ONE;", glow)
        self.assertIn("cx.blend.dst = PVR_BLEND_ONE;", glow)


if __name__ == "__main__":
    unittest.main()
