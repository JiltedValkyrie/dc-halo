"""The WORLD depth ladder (src/env_reflect.h BSP_*; her priority 2026-10-29: z-fighting of coplanar metal, water and glass on every map).

One material rank scale for every pass of a BSP chunk (draw_chunk), reflection rungs UNDER one rank step, all above the rasteriser noise, at the distances of the far clips.
"""
import re
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
HEADER = (ROOT / "src/env_reflect.h").read_text(encoding="utf-8")
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def const(name):
    return float(re.search(r"#define %s ([0-9.eE+-]+)f?\b" % name, HEADER).group(1))


class WorldLadder(unittest.TestCase):
    def test_constants_and_order(self):
        step, refl, glass = const("BSP_RANK_STEP"), const("BSP_REFLECT_Z_BIAS") - 1.0, const("BSP_GLASS_Z_BIAS") - 1.0
        noise = 2.0 ** -21   # fsrra's relative error on 1/w
        self.assertGreater(refl, 4 * noise)                      # the reflection rung clears the noise
        self.assertGreater(glass, refl)                          # glass over its own reflection pass: distinct rungs
        self.assertLess(glass, step)                             # and both stay under one rank step: a lower material's reflection never beats a higher coplanar base
        self.assertGreater(step, 8 * noise)                      # a rank step is many noise units
        rungs = {"rank": step, "reflect": refl, "glass": glass}
        self.assertEqual(len(set(rungs.values())), 3)            # no two passes share a scale
        self.assertEqual(int(const("BSP_RANK_MAX")), 200)

    def test_layer_rung_over_its_base_under_the_reflection(self):
        layer, refl = const("BSP_LAYER_Z_BIAS"), const("BSP_REFLECT_Z_BIAS")
        self.assertGreater(layer - 1.0, 4.8e-7)
        self.assertLess(layer - 1.0, const("BSP_RANK_STEP"))
        self.assertLess(layer, refl)
        err = 1.0 + 2.0 ** -21
        for d in (1.0, 10.0, 50.0, 90.0, 120.0, 200.0, 260.0, 400.0):
            for rank in (0, 1, 10, 200):
                base = np.float32(np.float32(1.0) / np.float32(d) * np.float32(1.0 + rank * const("BSP_RANK_STEP")))
                lay = np.float32(base * np.float32(layer))
                r_ = np.float32(base * np.float32(refl))
                self.assertGreater(float(lay) / err, float(base) * err, f"the layer ties its base at {d} wu")
                self.assertGreater(float(r_) / err, float(lay) * err, f"the reflection ties the layer at {d} wu")

    def test_float32_separation_at_the_far_clips(self):
        step, refl, glass = const("BSP_RANK_STEP"), const("BSP_REFLECT_Z_BIAS") - 1.0, const("BSP_GLASS_Z_BIAS") - 1.0
        err = 1.0 + 2.0 ** -21
        for d in (1.0, 10.0, 50.0, 90.0, 120.0, 200.0, 260.0, 400.0):   # a50 / b30 / c10 / d20 90, c40 120, b40 200, d40 260 and 400 wu
            inv = np.float32(1.0) / np.float32(d)
            base = [np.float32(inv * np.float32(1.0 + r * step)) for r in range(0, 201)]
            for a, b in zip(base, base[1:]):
                self.assertGreater(float(b) / err, float(a) * err, f"rank steps tie at {d} wu")
            lo = np.float32(inv * np.float32(1.0 + 10 * step))
            r_ = np.float32(inv * np.float32((1.0 + 10 * step) * (1.0 + refl)))
            g_ = np.float32(inv * np.float32((1.0 + 10 * step) * (1.0 + glass)))
            nxt = np.float32(inv * np.float32(1.0 + 11 * step))
            self.assertGreater(float(r_) / err, float(lo) * err, f"reflection ties its base at {d} wu")
            self.assertGreater(float(g_) / err, float(r_) * err, f"glass ties its reflection at {d} wu")
            self.assertLess(float(g_) * err, float(nxt) / err, f"glass reaches the next rank at {d} wu")

    def test_the_wiring(self):
        self.assertIn("static float *mat_zs;", LEVEL)
        self.assertIn("mat_zs[i] = 1.0f + (float)(rank < BSP_RANK_MAX ? rank : BSP_RANK_MAX) * BSP_RANK_STEP;", LEVEL)
        i = LEVEL.index("static void draw_chunk_ranked(const bsp_chunk *c) {")
        wrapper = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("strip_z_scale = sz * rung; emit_z_scale = ez * rung;", wrapper)
        self.assertIn("const float rung = detail_mode && !cinema_mode ? ms * BSP_LAYER_Z_BIAS : ms;", wrapper)   # a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        self.assertIn("draw_chunk(c);", wrapper)
        self.assertNotIn("draw_chunk(c);", LEVEL.replace(wrapper, ""))   # every pass goes through the ranked wrapper
        self.assertIn("strip_z_scale = sz; emit_z_scale = ez;", wrapper)
        self.assertIn("strip_z_scale = emit_z_scale = cinema_mode ? ENV_Z_BIAS : BSP_REFLECT_Z_BIAS;", LEVEL)
        self.assertIn("strip_z_scale = emit_z_scale = cinema_mode ? ENV_Z_BIAS : BSP_GLASS_Z_BIAS;", LEVEL)
        self.assertNotIn("strip_z_scale = emit_z_scale = ENV_Z_BIAS;", LEVEL)   # the models keep ENV_Z_BIAS; the world has its own small rungs
        self.assertIn("free(mat_zs); mat_zs = NULL;", LEVEL)

    def test_class_order(self):
        i = LEVEL.index("mat_zs = malloc(")
        block = LEVEL[i:i + 900]
        # opaque 0 < alpha tested 1 < alpha blend 2 (water, glass) < additive 3 < multiply 4
        self.assertIn("materials[i].kind == 3 ? 1u : materials[i].kind == 1 ? 2u : materials[i].kind == 2 ? 3u : materials[i].kind == KIND_MULTIPLY ? 4u : 0u", block)


class LadderCost(unittest.TestCase):
    """Per frame cost pin (b11 cutscenes ran worse than b10; the ladder was checked and is not the cause): the ranking is built ONCE at load, the per chunk work is two multiplies."""

    def test_rank_table_is_built_at_load_only(self):
        i = LEVEL.index("mat_zs = malloc(")
        self.assertIn("static int load_assets(", LEVEL[:i][LEVEL[:i].rindex("static int load_assets("):])   # inside load_assets
        for fn in ("static void draw_chunk_ranked(", "static void draw_list(", "static void draw_models("):
            j = LEVEL.index(fn)
            body = LEVEL[j:LEVEL.index(chr(10) + "}" + chr(10), j)]
            self.assertNotIn("rank +=", body)
            self.assertNotIn("mat_zs = malloc", body)

    def test_ranked_wrapper_is_two_multiplies(self):
        j = LEVEL.index("static void draw_chunk_ranked(")
        body = LEVEL[j:LEVEL.index(chr(10) + "}" + chr(10), j)]
        self.assertNotIn("for (", body)
        self.assertNotIn("while (", body)
        self.assertEqual(body.count("draw_chunk(c);"), 1)


if __name__ == "__main__":
    unittest.main()
