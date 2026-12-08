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
        self.assertIn("const float rung = detail_mode && !cinema_mode ? ms * (nm_layer ? BSP_TORCH_Z_BIAS : detail_rung) : ms;", wrapper)   # a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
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


class NormalMapRung(unittest.TestCase):
    """#497: the NORMAL MAP layer's own rung and spread: wider than the detail layer's (26 % over the plane error), still under one rank step with the passes' step on top."""

    def test_numbers(self):
        spread, rung, noise = const("BSP_TORCH_SPREAD"), const("BSP_TORCH_Z_BIAS") - 1.0, 2.0 ** -21
        self.assertAlmostEqual(spread, rung, places=9)   # rung and spread equal, as the detail layer's
        self.assertGreater(spread, 3.0 * noise)   # over two vertices' plane error (2 x 2^-21) with 60 % to spare
        self.assertGreater(spread, const("BSP_DETAIL_SPREAD") * 2.0)
        step = float(re.search(r"#define TORCH_C_Z_STEP ([0-9.e-]+)f", LEVEL).group(1))
        self.assertLess(spread + 7 * step, const("BSP_RANK_STEP"))   # a higher coplanar material's base still beats it
        self.assertLess(spread, const("BSP_DETAIL_SPREAD_MAX"))
        cap = const("BSP_TORCH_SPREAD_MAX")   # Parity 1.3: the layer's far-vertex clamp is under ONE rank step with the rung and the passes' step, at any distance
        self.assertLess(rung + cap + step, const("BSP_RANK_STEP"))   # TORCH_C_CAP 2u: the second pass is one step on top
        self.assertGreater(cap, 3.0 * noise)   # still over the rasteriser noise
        self.assertLess(cap, const("BSP_DETAIL_SPREAD_MAX"))

    def test_wiring(self):
        self.assertIn("if (nm_layer) { detail_spread = BSP_TORCH_SPREAD; detail_cap = BSP_TORCH_SPREAD_MAX; }", LEVEL)
        self.assertIn("    detail_spread = BSP_DETAIL_SPREAD; detail_cap = BSP_DETAIL_SPREAD_MAX; detail_rung = BSP_LAYER_Z_BIAS;" + chr(10) + "}", LEVEL)   # restored after the draw: every other layer keeps 1.2e-6 (#460: and its rung)
        self.assertIn("const int nm_layer = torch_bump_vertex;", LEVEL)   # dot3 and multi-pass alike
        self.assertIn("const float want = detail_spread * (detail_imax - inv);", LEVEL)

    def test_azimuth_both_paths(self):   # her "azimuth up, not down": the multi-pass sign and the dot3 (palette, b40) sign turn together
        self.assertIn("#define TORCH_C_AZIMUTH_DOWN 0 ", LEVEL)
        self.assertIn("#define TORCH_DOT3_AZIMUTH_FLIP 1 ", LEVEL)
        self.assertIn("y = (TORCH_DOT3_AZIMUTH_FLIP ? -1.0f : 1.0f) * shz_vec3_dot(light, bitangent);", LEVEL)


class DetailSpread(unittest.TestCase):
    """#460: the detail / bump world layer's additive 1/w offset (one a chunk), the clamp's number, and the scope (water, cinema, every other pass untouched)."""

    def test_constants(self):
        spread, cap, step = const("BSP_DETAIL_SPREAD"), const("BSP_DETAIL_SPREAD_MAX"), const("BSP_RANK_STEP")
        self.assertAlmostEqual(spread, const("BSP_LAYER_Z_BIAS") - 1.0, places=9)   # the nearest vertex keeps the rung it has had
        self.assertGreater(cap, 50 * 2.0 ** -21)
        self.assertAlmostEqual(cap * 24.0, 0.00096, places=9)   # under the proud decal (a50, 0.0012 wu) at the 24 wu top of DETAIL DISTANCE
        self.assertLess(cap * 24.0, 0.0012 - 0.0002)   # Parity: a margin, a LESSEQUAL tie must not hang on draw order
        self.assertAlmostEqual(cap / step, 8.0, places=6)   # eight rank steps
        self.assertLess(cap, const("MODEL_DECAL_Z_BIAS") - 1.0)   # a model decal (9e-4) still beats it

    def test_far_pixel_of_a_long_triangle_clears_the_noise(self):
        spread, cap = const("BSP_DETAIL_SPREAD"), const("BSP_DETAIL_SPREAD_MAX")
        noise = 2.0 ** -21
        imax = 1.0 / 2.0   # the nearest vertex 2 wu away
        rung = const("BSP_LAYER_Z_BIAS") - 1.0
        for far in (4.0, 8.0, 24.0):   # the pixel 4 .. 24 wu away, the triangle's nearest vertex 2 wu: the bias is SPREAD x imax at every one, over the near vertex's plane error
            inv = 1.0 / far
            bias = rung * inv + min(spread * (imax - inv), cap * inv)
            self.assertAlmostEqual(bias, spread * imax, places=12)
            self.assertGreater(bias, 2.0 * noise * imax)
        inv = 1.0 / 400.0   # far past it the clamp bites: never more than rung + cap of the pixel's own 1/w
        self.assertLessEqual(rung * inv + min(spread * (imax - inv), cap * inv), (rung + cap) * inv + 1e-15)

    def test_the_wiring(self):
        i = LEVEL.index("static inline __attribute__((always_inline)) float detail_zextra(")
        helper = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("detail_spread * (detail_imax - inv)", helper)   # #497: the spread of the layer being drawn (BSP_DETAIL_SPREAD, the NORMAL MAP layer BSP_TORCH_SPREAD)
        self.assertIn("detail_cap * inv", helper)
        self.assertIn("if (detail_imax > 0.0f) out->z += detail_zextra(inv);", LEVEL)   # clipped triangles (emit)
        self.assertIn("if (mode == SM_GENERIC && s->imax > 0.0f) out->z += detail_zextra(inv);", LEVEL)   # strips: the base mode compiles without it
        self.assertIn("detail_mode ? detail_imax : 0.0f, 0 }, verts_left, 0, -1 };", LEVEL)   # the strip context ends with the store queue address (F-WORLD-SQSEND)
        self.assertIn("detail_spread_on = !wrow && !cinema_mode;", LEVEL)   # water keeps its nudge, a baked scene its ladder
        j = LEVEL.index("static void draw_detail(void) {")
        body = LEVEL[j:LEVEL.index(chr(10) + "}" + chr(10), j)]
        self.assertIn("detail_spread_on = 0;", body)   # cleared after the world loop: the lightmap, self-illumination and every other detail_mode pass see 0
        self.assertIn("detail_imax = 0.0f;", body)
        k = LEVEL.index("static void draw_chunk_ranked(")
        wrapper = LEVEL[k:LEVEL.index(chr(10) + "}" + chr(10), k)]
        self.assertNotIn("detail_imax", wrapper)   # the wrapper stays two multiplies (LadderCost)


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
        self.assertEqual(body.count("draw_chunk(c);"), 3)   # one call a build, each pinned below
        self.assertIn("const int base = !detail_mode && !world_env_mode && surf_xf_chunk != c;" + chr(10) + "        draw_chunk(c);", body)   # DEV_OVERLAYS, the ASSETS view: counted
        self.assertIn("    } else draw_chunk(c);" + chr(10) + "#else", body)   # DEV_OVERLAYS, any other view
        self.assertIn("#else" + chr(10) + "    draw_chunk(c);" + chr(10) + "#endif", body)   # a release build


if __name__ == "__main__":
    unittest.main()
