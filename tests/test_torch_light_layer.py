"""#498 (The Library's floors, her report 2026-12-03): the torch-light layer. The base adds the beam per BSP vertex (xform_chunk XF_BEAM) and c20 has no
lightmap, so the middle of a big floor triangle stays dark and the normal map's DESTCOLOR passes multiply a dark frame. Each cut piece of a normal map
layer (the a50 / b40 cutter, TORCH_CELL_WU) within NM_RANGE_WU gets one untextured DESTCOLOR x ONE triangle whose grey c = (F(p) - lerp F) / V puts the
missing beam back: frame x (1 + c) = texel x (V + D). It is sent one full TORCH_C_Z_STEP under pass 0 (Cortana's rule) so the auto sorted TR list lights the
frame before the passes multiply it.

level.c's torch_l_cell is compiled on the host with a stub beam (any F works: the layer's maths is the same); the TA is recorded. The rest are pins.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def block(start):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index("\n}\n", i) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#define LEVEL_HOT
#define XF_STRIDE 8
#define OUT_NEAR 1
#define OUT_GUARD 2
#define TORCH_C_MIN_W 0.004f
#define TORCH_C_Z_STEP 1.5e-7f
#define TORCH_L_V_MIN (1.0f / 64.0f)
typedef struct { int dummy; } pvr_poly_hdr_t;
static pvr_poly_hdr_t torch_l_hdr;
static float emit_z_scale = 1.0f, near_z = 0.05f;
static uint32_t bump_parameters = 7u;
static uint16_t torch_l_pieces;
static int sent, hdr_sent;
static float sent_c[3], sent_z;
static void pvr_prim(const void *h, size_t n) { (void)n; if (h == &torch_l_hdr) hdr_sent++; }
static void emit(const float *a, const float *b, const float *c) { const float *v[3] = { a, b, c }; for (int i = 0; i < 3; i++) sent_c[i] = v[i][5]; sent_z = emit_z_scale; sent++; }
static void clip_emit(const float *a, const float *b, const float *c) { emit(a, b, c); }
/* the stub beam: quadratic in the point, as sh4der_torch_near_at is in d^2 */
static float torch_l_f(float x, float y, float z) { const float d2 = x * x + y * y + z * z; return d2 < 4.0f ? 0.5f * (1.0f - 0.25f * d2) : 0.0f; }
/*CELL*/
int main(void) {
    int bad = 0;
    /* a floor triangle's three BSP vertices: V = 0.3 + F at each, F at [6] */
    float v[3][XF_STRIDE] = { { -0.6f, -0.6f, 0.4f }, { 0.6f, -0.6f, 0.4f }, { 0.0f, -0.6f, 1.6f } };
    for (int i = 0; i < 3; i++) { const float f = torch_l_f(v[i][0], v[i][1], v[i][2]); v[i][5] = 0.3f + f; v[i][6] = f; }
    /* a piece in its middle: corners lerped as the cut does ([0..6]) */
    float p[3][XF_STRIDE] = { { 0 } };
    const float w[3][3] = { { 0.4f, 0.3f, 0.3f }, { 0.3f, 0.4f, 0.3f }, { 0.3f, 0.3f, 0.4f } };   /* barycentric: what the cut's midpoints lerp to */
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 7; k++) p[i][k] = w[i][0] * v[0][k] + w[i][1] * v[1][k] + w[i][2] * v[2][k];
    float r[3][XF_STRIDE];
    for (int i = 0; i < 3; i++) { memcpy(r[i], p[i], sizeof r[i]); r[i][5] = r[i][6] = r[i][7] = 0.25f; }   /* the normal map's strengths */
    const float *src[3] = { p[0], p[1], p[2] };
    emit_z_scale = 2.0f;
    torch_l_cell(r, 0, src);
    if (sent != 1 || hdr_sent != 1) { printf("not sent %d %d\n", sent, hdr_sent); bad++; }
    for (int i = 0; i < 3; i++) {
        const float d = torch_l_f(p[i][0], p[i][1], p[i][2]) - p[i][6];
        if (d < -1e-6f) { printf("D negative %f\n", d); bad++; }
        if (fabsf(sent_c[i] * p[i][5] - d) > 1e-5f) { printf("corner %d: c V %f != D %f\n", i, sent_c[i] * p[i][5], d); bad++; }
        if (r[i][5] != 0.25f || r[i][6] != 0.25f || r[i][7] != 0.25f) { printf("strengths not put back\n"); bad++; }
    }
    if (fabsf(sent_z - 2.0f * (1.0f - TORCH_C_Z_STEP)) > 1e-9f || emit_z_scale != 2.0f) { printf("z %g / restore %g\n", sent_z, emit_z_scale); bad++; }
    if (bump_parameters != 0u || torch_l_pieces != 1u) { printf("state\n"); bad++; }
    /* a piece on the BSP vertices themselves: D = 0, nothing sent */
    sent = 0;
    const float *vs[3] = { v[0], v[1], v[2] };
    for (int i = 0; i < 3; i++) memcpy(r[i], v[i], sizeof r[i]);
    torch_l_cell(r, 0, vs);
    if (sent) { printf("a piece on the vertices was sent\n"); bad++; }
    /* past the beam: nothing */
    float far[3][XF_STRIDE] = { { 0, -0.6f, 3.0f }, { 0.5f, -0.6f, 3.0f }, { 0, -0.6f, 3.5f } };
    const float *fs[3] = { far[0], far[1], far[2] };
    for (int i = 0; i < 3; i++) memcpy(r[i], far[i], sizeof r[i]);
    torch_l_cell(r, 0, fs);
    if (sent) { printf("past the beam was sent\n"); bad++; }
    printf(bad ? "FAIL\n" : "OK\n");
    return bad;
}
"""


@unittest.skipUnless(shutil.which(os.environ.get("CC", "gcc")), "needs a host C compiler")
class TorchLightLayerRun(unittest.TestCase):
    def test_layer_puts_back_the_missing_beam(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        cell = block("static void __attribute__((noinline)) torch_l_cell(")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "tl.c", Path(tmp) / "tl.exe"
            c.write_text(HARNESS.replace("/*CELL*/", cell), encoding="utf-8")
            incs = ["-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]
            b = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", *incs, str(c), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(b.returncode, 0, b.stdout + b.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class TorchLightLayerPins(unittest.TestCase):
    def test_header_is_destcolor_one_tr_no_depth_write(self):
        h = block("static void __attribute__((noinline, cold)) torch_l_hdr_make(")
        for part in ("col_cxt(&c, PVR_LIST_TR_POLY, 3u);", "PVR_DEPTHCMP_GEQUAL", "c.blend.src = PVR_BLEND_DESTCOLOR;", "c.blend.dst = PVR_BLEND_ONE;"):
            self.assertIn(part, h)
        cxt = block("static void __attribute__((noinline)) col_cxt(")   # how 1: no depth write, 2: no fog; culling none
        for part in ("pvr_poly_cxt_col(c, list);", "PVR_CULLING_NONE", "PVR_DEPTHWRITE_DISABLE", "PVR_FOG_DISABLE"):
            self.assertIn(part, cxt)
        self.assertIn("torch_l_hdr_make();", block("static int torch_c_bake(const pak_texture *e, const torch_c_list_t *lst, int idx) {"))

    def test_gate_opaque_vertex_lit_not_water(self):
        g = block("static void __attribute__((noinline, cold)) torch_l_gate(")
        for part in ("torch_c_cur", "detail_spread_on", "use_lighting", "materials[c->material].kind == 0", "flash.power > 0.0f", "!(lm_any && hero_tier >= MODEL_TIER_FIDELITY && lm_texture[c->material] >= 0)"):
            self.assertIn(part, g)
        self.assertIn("if (torch_c_cur) torch_l_gate(c);", LEVEL)
        self.assertIn("torch_c_cur = NULL; torch_l_ok = 0;", LEVEL)

    def test_pieces_reach_and_order(self):
        leaf = block("static void __attribute__((noinline)) torch_cell_leaf(")
        self.assertIn("torch_l_ok && verts_left > 9 && shz_mag_sqr3f(ctr.x, ctr.y, ctr.z) <= 9.0f * NM_RANGE_WU * NM_RANGE_WU) torch_l_cell(r, out, src);", leaf)
        self.assertLess(leaf.index("torch_l_cell(r, out, src)"), leaf.index("torch_c_cell(r, out,"))   # before pass 0
        self.assertIn("for (int k = 0; k < 7; k++) mid[k] = 0.5f * (e0[k] + e1[k]);", LEVEL)   # the cut lerps V and F
        self.assertIn("#define TORCH_CELL_WU 0.5f", LEVEL)                                       # the a50 / b40 piece size
        self.assertIn("emit_z_scale = rung * (1.0f - TORCH_C_Z_STEP);", block("static void __attribute__((noinline)) torch_l_cell("))
        self.assertIn("if (torch_l_ok) torch_l_fill(c, src);", LEVEL)
        for body in (block("static void __attribute__((noinline)) torch_l_cell("), block("static void __attribute__((noinline)) torch_l_fill(")):
            self.assertNotIn("printf", body)

    def test_row_counts_layered_pieces(self):
        frame = block("static int torch_muzzle_frame(void) {") if "static int torch_muzzle_frame(void) {" in LEVEL else block("static void torch_muzzle_frame(void) {")
        self.assertIn('printf("TORCH CELLS: peak %u of %u cells, %u nodes, %u layered\\n"', frame)
        self.assertIn("torch_l_pieces = 0;", frame)
        self.assertIn("torch_l_peak = torch_l_pieces = 0;", LEVEL)   # a fresh count at the load


if __name__ == "__main__":
    unittest.main()
