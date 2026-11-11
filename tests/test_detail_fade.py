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
                            "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"), str(ROOT / "tests/detail_fade_test.c"),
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
        self.assertIn("const int world = detail_far > 0.0f || bump_far > 0.0f || flow_materials;", body)   # and flowing water (FLOW_ROW), out to FLOW_REACH whatever the sliders say
        self.assertIn("material_detail_texture && world && k < chunk_order_count", body)
        self.assertNotIn("DETAIL_FAR", body)                           # the sliders, not the old constant
        self.assertIn("detail_fade_for(detail_far)", body)
        self.assertIn("int is_bump = (layer->func & DETAIL_LAYER_BUMP) != 0;", body)
        self.assertIn("float layer_far = is_bump ? bump_far : wrow && l == 0 ? flow_far : detail_far;", body)   # flowing water draws to flow_far (FLOW_REACH)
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
        self.assertLess(scaled, regions.index("draw_part(m, part, 0, m->cull[shader], NULL);", scaled))
        self.assertLess(regions.index("draw_part(m, part, 0, m->cull[shader], NULL);", scaled), regions.index("emit_z_scale = 1.0f;", scaled))
        self.assertEqual(text.count("emit_z_scale = OBJECT_DETAIL_Z_BIAS;"), 1)
        self.assertRegex((ROOT / "src/env_reflect.h").read_text(encoding="utf-8"), r"#define OBJECT_DETAIL_Z_BIAS 1\.0003f")   # the ladder (test_model_depth_ladder_has_no_ties)

    def test_translucent_decal_parts_outrank_detail_and_reflection(self):
        # a50 brig doors flickered: the small door's lock / floor symbols (translucent parts 0.0012 / 0.0046 wu proud of the panel) were overtaken by the panel's
        # detail rung (3e-4 x distance) from ~4 wu. OpenCE draws the detail inside the base pass and gives an alpha blended decal ZBIAS 8
        # (rasterizer_xbox_models.c rasterizer_model_draw), so the decal parts take MODEL_DECAL_Z_BIAS, above the detail and reflection rungs.
        header = (ROOT / "src/env_reflect.h").read_text(encoding="utf-8")
        rung = {n: float(re.search(r"#define %s ([0-9.]+)f" % n, header).group(1)) for n in ("OBJECT_DETAIL_Z_BIAS", "ENV_Z_BIAS", "MODEL_DECAL_Z_BIAS")}
        self.assertLess(rung["ENV_Z_BIAS"], rung["MODEL_DECAL_Z_BIAS"])
        self.assertGreaterEqual(rung["MODEL_DECAL_Z_BIAS"] / rung["ENV_Z_BIAS"] - 1.0, 2.9e-4)
        text = self.level()
        self.assertNotIn("#define MODEL_DECAL_Z_BIAS", text)
        regions = self.body(text, "static void draw_regions(")
        setz = regions.index("part_z_scale = translucent")
        cond = regions[setz:regions.index(";", setz) + 1]
        # Dreamcast departure widened to kinds 1, 2, 5 (the port draws detail / reflection as separate passes); never glass, the sword, a fading
        # model, a character or Cortana, and only over a model that has a detail or reflection pass at all
        for piece in ("translucent", "draw_fade <= 0.0f", "!glass", "!sh4", "!m->character", "!m->cortana", "(m->detail || m->has_env || screen)",
                      "(kind == 1 || kind == 2 || kind == KIND_MULTIPLY) ? MODEL_DECAL_Z_BIAS : 1.0f;"):
            self.assertIn(piece, cond)
        draw = regions.index("draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);", setz)
        self.assertLess(setz, draw)
        # the device-driven texanim layers (bridge decks) are the same part again: they keep the rung, the reset comes after their loop
        layers = regions.index("texanim_device_driven", draw)
        reset = regions.index("part_z_scale = 1.0f;", setz)
        self.assertLess(layers, reset)
        self.assertLess(regions.index("ta_layer_rec = NULL;", layers), reset)
        self.assertLess(reset, regions.index("cortana_shade.solid_pass = 1;", setz))
        part = self.body(text, "static __attribute__((noinline)) void draw_part(")
        guard = part.index("else if (part_z_scale != 1.0f && !detail_mode) {")
        self.assertIn("if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) xf_scr[i * 4 + 2] *= part_z_scale;", part[guard:guard + 400])   # projected vertices only
        self.assertIn("emit_z_scale = part_z_scale;", part[guard:guard + 400])

    def test_model_depth_ladder_has_no_ties(self):
        # user: "the Chief's reflection layer sits at the same level as the detail and flickers". Detail, reflection and shield flare are GEQUAL no-z-write layers over the same base
        # pass; two with one factor tie. The ladder lives in env_reflect.h; the Chief's armour carries all of it.
        header = (ROOT / "src/env_reflect.h").read_text(encoding="utf-8")
        rung = {n: float(re.search(r"#define %s ([0-9.]+)f" % n, header).group(1)) for n in ("OBJECT_DETAIL_Z_BIAS", "ENV_Z_BIAS", "ENV_SHIELD_Z_BIAS", "GALLERY_BUMP_Z_BIAS")}
        self.assertLess(1.0, rung["OBJECT_DETAIL_Z_BIAS"])
        self.assertLess(rung["OBJECT_DETAIL_Z_BIAS"], rung["ENV_Z_BIAS"])
        self.assertLess(rung["ENV_Z_BIAS"], rung["ENV_SHIELD_Z_BIAS"])
        self.assertLess(rung["ENV_SHIELD_Z_BIAS"], rung["GALLERY_BUMP_Z_BIAS"])   # DREAMCAST MAGIC's per triangle bump layer over the Halo 2 Chief: the last rung
        # every step is at least the 3e-4 the reflection pass has run with, and survives float32 rounding of 1/w at any distance (the Chief at 0.1 to 40 wu, fsrra's 2^-21 error on top)
        import numpy as np
        steps = [1.0, rung["OBJECT_DETAIL_Z_BIAS"], rung["ENV_Z_BIAS"], rung["ENV_SHIELD_Z_BIAS"], rung["GALLERY_BUMP_Z_BIAS"]]
        for lo, hi in zip(steps, steps[1:]):
            self.assertGreaterEqual(hi / lo - 1.0, 2.9e-4)
        for d in np.linspace(0.1, 40.0, 400):
            inv = np.float32(1.0) / np.float32(d)
            err = 1.0 + 2.0 ** -21
            z = [np.float32(inv * np.float32(s)) for s in steps]
            for a, b in zip(z, z[1:]):
                self.assertGreater(float(b) / err, float(a) * err, f"rungs tie at {d:.2f} wu")
        text = self.level()
        # MODEL_DECAL_Z_BIAS shares the shield flare's rung only because characters are excluded from it (the flare is drawn on the Chief's arms,
        # draw_shield_arms); a decal rung on a character would tie with the flare
        decal = float(re.search(r"#define MODEL_DECAL_Z_BIAS ([0-9.]+)f", header).group(1))
        self.assertEqual(decal, rung["ENV_SHIELD_Z_BIAS"])
        self.assertIn("!m->character", self.body(text, "static void draw_regions(").split("part_z_scale = translucent", 1)[1].split(";", 1)[0])
        self.assertNotIn("#define OBJECT_DETAIL_Z_BIAS", text)           # one definition, in the ladder
        self.assertNotIn("#define ENV_Z_BIAS", text)
        self.assertIn("xf_scr[i * 4 + 2] *= ENV_SHIELD_Z_BIAS;", self.body(text, "static __attribute__((noinline)) void shield_vertices("))
        self.assertNotIn("ENV_Z_BIAS", self.body(text, "static __attribute__((noinline)) void shield_vertices("))
        for fn in ("env_vertices", "ring_vertices", "matcap_vertices", "glass_vertices"):
            self.assertIn("xf_scr[i * 4 + 2] *= ENV_Z_BIAS;", self.body(text, f"static __attribute__((noinline)) void {fn}("))
        # the triangles a layer sends through clip_emit -> emit take the same rung: set around the triangle loop of draw_part for env_mode, restored after
        part = self.body(text, "static __attribute__((noinline)) void draw_part(")
        self.assertIn("if (env_mode) emit_z_scale = env_mode == 6 ? ENV_SHIELD_Z_BIAS : ENV_Z_BIAS;", part)
        self.assertLess(part.index("const float outer_z_scale = emit_z_scale;"), part.index("if (env_mode) emit_z_scale"))
        self.assertLess(part.index("if (env_mode) emit_z_scale"), part.index("clip_emit(&xf[a * XF_STRIDE]"))
        self.assertLess(part.index("clip_emit(&xf[a * XF_STRIDE]"), part.index("emit_z_scale = outer_z_scale;"))

    def test_specular_only_on_detail_headers(self):
        body = self.body(self.level(), "static void make_headers_work(texhdr_work_t *t, const pak_texture *e) {")   # F-BITMAP-HDR-LAZY: the header code, make_headers its slot wrapper
        spec = body.rindex("c.gen.specular = PVR_SPECULAR_ENABLE")
        self.assertEqual(body.count("c.gen.specular"), 2)
        self.assertLess(body.index("pvr_poly_compile(&t->add_full"), spec)
        self.assertGreater(body.index("pvr_poly_compile(&t->detail_mul2"), spec)
        self.assertTrue(re.search(r"#include \"detail_fade.h\"", self.level()))


if __name__ == "__main__":
    unittest.main()
