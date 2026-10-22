"""Detail fade: host test of src/detail_fade.h and the level.c wiring of the VIDEO MORE detail distance; no assets needed."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class DetailFadeTests(unittest.TestCase):
    def test_detail_fade(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/detail_fade_test.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True, cwd=ROOT).stdout
        self.assertIn("detail_fade_test: ok", out)
        self.assertNotIn("FAIL", out)

    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf8")

    def body(self, text, signature):
        start = text.index(signature)
        depth, i = 0, text.index("{", start)
        while True:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
            if depth == 0:
                return text[start:i]

    def test_draw_detail_uses_slider(self):
        text = self.level()
        body = self.body(text, "static void draw_detail(void)")
        # both overlay types off: no world or scenery layer (the Chief's ARMOUR DETAIL layer does not follow the sliders)
        self.assertIn("const int world = detail_far > 0.0f || bump_far > 0.0f;", body)
        self.assertIn("material_detail_texture && world && k < chunk_order_count", body)
        self.assertNotIn("DETAIL_FAR", body)                           # the sliders, not the old constant
        self.assertIn("detail_fade_init(detail_far)", body)
        self.assertIn("int is_bump = (layer->func & DETAIL_LAYER_BUMP) != 0;", body)
        self.assertIn("float layer_far = is_bump ? bump_far : detail_far;", body)
        self.assertRegex(body, r"detail_offset_n = is_bump \? 0.0f : func == DETAIL_FUNC_MUL \? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2")
        self.assertIn("detail_offset_n = 0.0f;", body)            # nothing else drawn after it gets an offset

    def test_offset_written_by_both_emitters(self):
        text = self.level()
        self.assertIn("detail_fade_offset(v[i][5], detail_offset_n)", self.body(text, "static void emit("))
        self.assertIn("detail_fade_offset(v[5], detail_offset_n)", self.body(text, "static inline uint32_t chunk_oargb("))   # strip_put takes it as an argument
        self.assertIn("chunk_oargb(i, v)", self.body(text, "static inline __attribute__((always_inline)) void strip_send("))   # chunk_strips sends the strips (generic mode = the detail passes)
        self.assertIn("detail_fade_colour(detail_fade_at(detail_fade_p,", self.body(text, "static void draw_chunk("))

    def test_object_detail_layer_is_nudged_nearer_than_its_base_pass(self):
        # user, a30 boulders: stripes that shimmer. The layer is a GEQUAL no-z-write pass at the base pass's depth, but the base pass sends strips and the layer
        # separate triangles, so equal depth lost half the pixels to the rasteriser's rounding. Only the object layer is scaled (the BSP's and the reflection pass's own bias are unchanged).
        text = self.level()
        self.assertIn("out->z = inv * emit_z_scale;", self.body(text, "static void emit("))
        regions = self.body(text, "static void draw_regions(")
        layer = regions.index("detail_mode) {   /* object detail")
        scaled = regions.index("emit_z_scale = OBJECT_DETAIL_Z_BIAS;", layer)
        self.assertLess(scaled, regions.index("draw_part(m, part, 0, m->cull[shader]);", scaled))
        self.assertLess(regions.index("draw_part(m, part, 0, m->cull[shader]);", scaled), regions.index("emit_z_scale = 1.0f;", scaled))
        self.assertEqual(text.count("emit_z_scale = OBJECT_DETAIL_Z_BIAS;"), 1)
        self.assertRegex(text, r"#define OBJECT_DETAIL_Z_BIAS 1\.0003f")

    def test_specular_only_on_detail_headers(self):
        body = self.body(self.level(), "static void make_headers(")
        spec = body.rindex("c.gen.specular = PVR_SPECULAR_ENABLE")
        self.assertEqual(body.count("c.gen.specular"), 2)
        self.assertLess(body.index("pvr_poly_compile(&t->add_full"), spec)
        self.assertGreater(body.index("pvr_poly_compile(&t->detail_mul2"), spec)
        self.assertTrue(re.search(r"#include \"detail_fade.h\"", self.level()))


if __name__ == "__main__":
    unittest.main()
