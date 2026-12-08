"""F-TORCH-BUMP-CELLS (#463, her order 2026-11-21: the live normal map works EXACTLY like the torchwalk demo, demo/torchwalk.c :808-885): a torch layer's triangles are cut into cells of at most
TORCH_CELL_WU, each cell with its own light direction (from the eye through its centre) and its own strength at its corners. A chunk-wide light lit a big floor flat under the player's feet.
level.c's torch_cell_cut / torch_cell_leaf / torch_cell_light / torch_bump_strength / outcode are compiled on the host (the way tests/test_pvr_bump.py runs bump_setup), bsp_xform.h's outcode_k and the
SH4DER-PVR's sh4der_tri_area_ok are the real ones, the TA is stubbed out."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def function(name):
    match = re.search(r"^(?:static )?[\w\s\*]+\b" + re.escape(name) + r"\(.*?^\}", LEVEL, re.M | re.S)
    assert match, name
    return match.group()


def block(start):
    """From a signature's first characters to its closing brace (for the functions a name pattern cannot match: an attribute with parentheses in the signature)."""
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index("\n}\n", i) + 3]


FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "bsp_xform.h"
#include <sh4der_guard.h>
#define LEVEL_HOT
%(defines)s
typedef struct { float power; } flash_t;
static flash_t flash;
static float torch_mz[3], torch_mz_w, torch_mz_inv_r2;
static float near_z = 0.05f;
static float frustum_x = 1.0f, frustum_y = 1.0f;   /* a 90 degree view */
static float frame_far_z = 1000.0f;
static uint32_t verts_left = 30000;
static uint32_t bump_parameters;
static float torch_bump_reach = TORCH_BUMP_RANGE_WU;
%(statics)s
%(outcode)s
/* the TA: what a piece sends, recorded */
#define MAXP 4096
static int pieces, clipped, winding_bad, long_edge, stray, zero_area;
static double area_sum;
static uint32_t lights[MAXP];
static float ref_n[3], cz[MAXP], smax_seen;
static float edge2(const float *p, const float *q) { return shz_mag_sqr3f(q[0] - p[0], q[1] - p[1], q[2] - p[2]); }
static void note(const float *a, const float *b, const float *c, int clip) {
    const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    const float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
    if (n[0] * ref_n[0] + n[1] * ref_n[1] + n[2] * ref_n[2] < 0.0f) winding_bad++;
    area_sum += 0.5 * sqrt((double)n[0] * n[0] + (double)n[1] * n[1] + (double)n[2] * n[2]);
    if (!sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)) zero_area++;   /* what the PVR would draw as a line (the black slash class) */
    const float lim = TORCH_CELL_WU * TORCH_CELL_WU * 1.0001f;
    if (edge2(a, b) > lim || edge2(b, c) > lim || edge2(c, a) > lim) long_edge++;
    for (int i = 0; i < 3; i++) { const float *v = i == 0 ? a : i == 1 ? b : c; if (v[5] < 0.0f || v[5] > 1.0f || v[5] != v[6] || v[6] != v[7]) stray++; if (v[5] > smax_seen) smax_seen = v[5]; }
    if (pieces < MAXP) { lights[pieces] = bump_parameters; cz[pieces] = (a[2] + b[2] + c[2]) / 3.0f; }
    pieces++; clipped += clip;
}
static void emit(const float *a, const float *b, const float *c) { note(a, b, c, 0); verts_left = verts_left > 3 ? verts_left - 3 : 0; }
static void clip_emit(const float *a, const float *b, const float *c) { note(a, b, c, 1); verts_left = verts_left > 3 ? verts_left - 3 : 0; }
%(functions)s
static void clear(void) { pieces = clipped = winding_bad = long_edge = stray = zero_area = 0; area_sum = 0; smax_seen = 0; torch_cells_used = torch_nodes_used = 0; verts_left = 30000; bump_parameters = 0; }
static int frame_reuse, frame_have;   /* the MUTATION: the old chunk frame (the first triangle's) for every triangle */
static shz_vec3_t ft, fb, fn;
static void cut_tri(const float *a, const float *b, const float *c) {
    tc_src[0] = a; tc_src[1] = b; tc_src[2] = c; tc_have = 0;   /* torch_cells_chunk: the first piece sent makes the triangle's frame */
    if (frame_reuse) {   /* the old chunk frame: the first triangle's, for every triangle */
        if (!frame_have) { if (!torch_tri_frame(a, b, c)) return; ft = tc_tan; fb = tc_bit; fn = tc_nrm; frame_have = 1; }
        tc_tan = ft; tc_bit = fb; tc_nrm = fn; tc_have = 1;
    }
    torch_cell_cut(a, b, c, 0);
}
static void tri(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2) {
    const float a[XF_STRIDE] = { x0, y0, z0, 0, 0, 0, 0, 0 }, b[XF_STRIDE] = { x1, y1, z1, 1, 0, 0, 0, 0 }, c[XF_STRIDE] = { x2, y2, z2, 0, 1, 0, 0, 0 };
    const float e1[3] = { x1 - x0, y1 - y0, z1 - z0 }, e2[3] = { x2 - x0, y2 - y0, z2 - z0 };
    ref_n[0] = e1[1] * e2[2] - e1[2] * e2[1]; ref_n[1] = e1[2] * e2[0] - e1[0] * e2[2]; ref_n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    cut_tri(a, b, c);
    assert(torch_nodes_used <= TORCH_NODES_MAX + 1);   /* the node budget bounds the cut, a dropped node counts */
    assert(long_edge == 0 && zero_area == 0 && winding_bad == 0);   /* no oversize piece, no piece with no area, the winding kept: in every case */
}
static unsigned k2_of(uint32_t p) { return (p >> 16) & 255u; }
int main(void) {
    flash.power = 1.0f;

    /* 1. the floor under the player: pieces of at most the cell, each with its own light: the nearer the piece, the more the light stands on the surface (#463) */
    clear();
    tri(-1.4f, -0.6f, 0.3f, 1.4f, -0.6f, 0.3f, -1.4f, -0.6f, 1.6f);
    tri(1.4f, -0.6f, 0.3f, 1.4f, -0.6f, 1.6f, -1.4f, -0.6f, 1.6f);
    assert(pieces >= 8 && pieces <= TORCH_CELLS_MAX);
    assert(torch_cells_used == (uint32_t)pieces);
    assert(stray == 0);
    unsigned kmin = 255, kmax = 0;
    for (int i = 0; i < pieces; i++) {
        assert(((lights[i] >> 24) & 255u) + k2_of(lights[i]) == 255u);   /* flat texel stays at unity */
        if (k2_of(lights[i]) < kmin) kmin = k2_of(lights[i]);
        if (k2_of(lights[i]) > kmax) kmax = k2_of(lights[i]);
    }
    assert(kmax > kmin + 20);   /* a chunk light would give every piece the same */
    int nearest = 0, farthest = 0;
    for (int i = 1; i < pieces; i++) { if (cz[i] < cz[nearest]) nearest = i; if (cz[i] > cz[farthest]) farthest = i; }
    assert(k2_of(lights[nearest]) >= k2_of(lights[farthest]));   /* h / |centre|: the near cell is the one lit from above */

    /* 2. no pruning: a triangle in the cone and the reach is covered whole by its pieces */
    clear();
    tri(-0.4f, -0.1f, 0.5f, 0.4f, -0.1f, 0.5f, -0.4f, -0.1f, 1.2f);
    assert(pieces >= 4 && clipped == 0);
    assert(fabs(area_sum - 0.5 * 0.8 * 0.7) < 1e-3);

    /* 3. past the reach: nothing */
    clear(); tri(-0.3f, -0.1f, 50.0f, 0.3f, -0.1f, 50.0f, -0.3f, -0.1f, 50.5f);
    assert(pieces == 0);

    /* 4. a corner of the view, past the cone: no strength, no piece; with the muzzle light (omni) beside it: cells */
    clear(); tri(0.85f, 0.85f, 1.0f, 0.95f, 0.85f, 1.0f, 0.85f, 0.95f, 1.0f);   /* 50 degrees off the axis, 1.5 wu out: in the reach, past the cone */
    assert(pieces == 0);
    torch_mz[0] = 0.9f; torch_mz[1] = 0.9f; torch_mz[2] = 1.0f; torch_mz_inv_r2 = 1.0f / (3.0f * 3.0f); torch_mz_w = 1.0f;
    clear(); tri(0.85f, 0.85f, 1.0f, 0.95f, 0.85f, 1.0f, 0.85f, 0.95f, 1.0f);
    assert(pieces >= 1 && stray == 0);

    /* 5. the cap, and the detail pass's share: a huge triangle under the muzzle light is cut to TORCH_CELLS_MAX pieces and no more, 3 list units each of the 8,006 the pass may spend (DETAIL_VERTEX_BUDGET + 6) */
    torch_bump_reach = 100.0f; torch_mz_inv_r2 = 1.0f / (10.0f * 10.0f);
    clear(); verts_left = 8006; tri(-30.0f, -0.3f, 0.5f, 30.0f, -0.3f, 0.5f, -30.0f, -0.3f, 60.0f);
    assert(torch_cells_used == TORCH_CELLS_MAX && pieces == TORCH_CELLS_MAX);
    assert(verts_left == 8006 - 3 * TORCH_CELLS_MAX);
    torch_mz_w = 0.0f; torch_bump_reach = TORCH_BUMP_RANGE_WU;

    /* 6. the list is nearly full: nothing is sent */
    clear(); verts_left = 6;
    tri(-0.3f, -0.1f, 1.0f, 0.3f, -0.1f, 1.0f, -0.3f, -0.1f, 1.5f);
    assert(pieces == 0);

    /* 7. across the near plane: the piece that crosses it takes the clipper, nothing is behind the eye */
    clear(); torch_bump_reach = 100.0f;
    tri(-0.2f, -0.1f, -1.0f, 0.2f, -0.1f, 1.0f, -0.2f, -0.1f, 1.0f);
    assert(pieces >= 1 && clipped >= 1);
    clear(); tri(-0.2f, -0.1f, -3.0f, 0.2f, -0.1f, -1.0f, -0.2f, -0.1f, -1.0f);
    assert(pieces == 0);
    torch_bump_reach = TORCH_BUMP_RANGE_WU;

    /* 8. the torch off: no strength, no piece */
    clear(); flash.power = 0.0f; torch_mz_w = 0.0f;
    tri(-0.3f, -0.1f, 1.0f, 0.3f, -0.1f, 1.0f, -0.3f, -0.1f, 1.5f);
    assert(pieces == 0);
    flash.power = 1.0f;

    /* 9. a triangle with no area (three points on a line, in the guard band, no clipping): its pieces would be lines of pixels on the PVR; none is sent */
    clear(); torch_bump_reach = 100.0f;
    tri(0.0f, -0.1f, 0.5f, 0.2f, -0.1f, 0.7f, 0.4f, -0.1f, 0.9f);
    assert(pieces == 0 && zero_area == 0);
    clear(); tri(0.0f, -0.1f, 0.5f, 0.0f, -0.1f, 0.5f, 0.4f, -0.1f, 0.9f);   /* two corners the same */
    assert(pieces == 0 && zero_area == 0);
    torch_bump_reach = TORCH_BUMP_RANGE_WU;

    /* 10. the longest baked edges (155 wu, d40h) and a cut that never ends: no oversize piece, the nodes stay inside the budget, the near part is lit */
    clear(); torch_mz_w = 1.0f; torch_mz[0] = 0.0f; torch_mz[1] = 0.0f; torch_mz[2] = 0.5f; torch_mz_inv_r2 = 1.0f / (3.0f * 3.0f); torch_bump_reach = 3.5f;
    tri(-80.0f, -0.5f, 0.5f, 80.0f, -0.5f, 0.5f, 0.0f, -0.5f, 160.0f);
    assert(pieces >= 1);
    clear(); tri(-400.0f, -0.5f, 0.5f, 400.0f, -0.5f, 0.5f, 0.0f, -0.5f, 800.0f);   /* past the depth limit near the eye: dropped, never fat */
    assert(torch_nodes_used <= TORCH_NODES_MAX + 1);
    torch_mz_w = 0.0f; torch_bump_reach = TORCH_BUMP_RANGE_WU;

    /* 11. #464: each triangle in its OWN UV frame. One chunk holds a floor and a wall: the floor's light stands lower on it, the wall facing the eye takes it nearly straight on. Reusing the first
     * triangle's frame (the old chunk frame, the MUTATION) puts the wall in the floor's frame and its K2 collapses: the test must see that, or it proves nothing. */
    for (int mut = 0; mut < 2; mut++) {
        frame_reuse = mut; frame_have = 0;
        clear(); tri(-0.5f, -0.6f, 0.5f, 0.5f, -0.6f, 0.5f, -0.5f, -0.6f, 1.5f);   /* the floor (first: its frame is the chunk's) */
        const int floor_pieces = pieces;
        unsigned fmax = 0;
        for (int i = 0; i < floor_pieces; i++) if (k2_of(lights[i]) > fmax) fmax = k2_of(lights[i]);
        assert(fmax > 40 && fmax < 140);
        torch_cells_used = 0; torch_nodes_used = 0; verts_left = 30000; pieces = 0;
        tri(-0.4f, -0.5f, 1.5f, 0.4f, -0.5f, 1.5f, -0.4f, 0.3f, 1.5f);   /* a wall across the view, facing the eye (wound away from it: torch_tri_frame turns the normal) */
        assert(pieces >= 1);
        unsigned wmin = 255;
        for (int i = 0; i < pieces; i++) if (k2_of(lights[i]) < wmin) wmin = k2_of(lights[i]);
        if (!mut) assert(wmin > 140);   /* its own frame: the light is nearly along the wall's normal, K2 = 0.65 x 255 x 0.98 */
        else assert(wmin < 60);         /* the floor's frame: the old, wrong answer (K2 about 25) */
    }
    frame_reuse = 0;

    /* 12. the light's azimuth follows where the cell is: a floor cell to the right of the eye is lit from the left of it, one to the left from the right (Q is the low byte); it is the eye that is the light */
    clear(); tri(0.5f, -0.3f, 0.8f, 0.9f, -0.3f, 0.8f, 0.5f, -0.3f, 1.2f);
    assert(pieces >= 1); const unsigned q_right = lights[0] & 255u;
    clear(); tri(-0.9f, -0.3f, 0.8f, -0.5f, -0.3f, 0.8f, -0.9f, -0.3f, 1.2f);
    assert(pieces >= 1); const unsigned q_left = lights[0] & 255u;
#if TORCH_DOT3_AZIMUTH_FLIP
    assert(q_left + 40u < q_right);   /* #497 (her "azimuth up, not down"): the dot3 path's azimuth is turned round (torch_cell_light, TORCH_DOT3_AZIMUTH_FLIP 1), so the sides swap: 191..255 against 128..191; the boot check on b40 is owed */
#else
    assert(q_right + 40u < q_left);   /* 128..191 against 191..255 */
#endif
    return 0;
}
'''


class TorchCellsHost(unittest.TestCase):
    def test_cells_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        defines = "\n".join(re.findall(r"^#define (?:TORCH_(?:BUMP|CELL|NODES|DOT3)\w+|FAR_Z) [^\n]*", LEVEL, re.M))
        defines += "\n#define NM_RANGE_WU TORCH_BUMP_RANGE_WU\n#define NM_COS2_OUTER 0.473832f\n#define NM_COS2_INNER 0.634460f\n#define NM_CELLS_MAX TORCH_CELLS_MAX\n#define NM_NODES_MAX TORCH_NODES_MAX"   # F-NM-DEBUG-ROWS names the release constants through these; the host build takes them as a release image does (dev rows off); the fixture's cone is the wide 46.5 / 37.2 degrees it was cut for (the release cone is AREA 75 % / FADE 50 %, TORCH_BUMP_COS2_*): the cutting geometry is what it checks
        statics = "\n".join(re.findall(r"^static (?:uint32_t torch_cells_used[^\n]*;|shz_vec3_t tc_tan[^\n]*;|const float \*tc_src[^\n]*;|int tc_have[^\n]*;)", LEVEL, re.M))
        self.assertIn("torch_cells_used", statics)
        self.assertIn("tc_tan", statics)
        self.assertIn("FAR_Z", defines)
        outcode = block("static inline __attribute__((always_inline)) uint8_t outcode(")
        functions = "\n".join([function("torch_bump_strength"), function("torch_cell_light"), block("static int torch_tri_frame("), block("static void __attribute__((noinline)) torch_cell_leaf("), function("torch_cell_cut")])
        src = FIXTURE % {"defines": defines, "statics": statics, "outcode": outcode, "functions": functions}
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "cells.c", Path(tmp) / "cells.exe"
            c.write_text(src, encoding="utf-8")
            incs = ["-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"), "-DSH4DOW_COLUMN_MAX=16"]
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", *incs, str(c), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


class TorchCellsPins(unittest.TestCase):
    def test_hook_is_the_torch_layers_only(self):
        draw = function("draw_chunk")
        # the one flag draw_detail sets for a torch layer; the a10 screen never sets it. NM final (5db13719) times the chunk on a TORCH_C image (the NM row's ms); the other builds keep the plain call
        self.assertIn("#if TORCH_BUMP\n#if TORCH_C\n    if (torch_bump_vertex) { const uint64_t tc_t0 = timer_us_gettime64(); torch_cells_chunk(c, idx, cull); torch_c_us += (uint32_t)(timer_us_gettime64() - tc_t0); return; }", draw)
        self.assertIn("#else\n    if (torch_bump_vertex) { torch_cells_chunk(c, idx, cull); return; }", draw)
        self.assertIn("if (torch_bump_vertex) o[5] = o[6] = o[7] = 0.0f; else", draw)   # the transform does no strength: the pieces grade their own corners
        self.assertIn("if (torch_layer) { torch_bump_vertex = 1; detail_xf_chunk = NULL; }", function("draw_detail"))
        self.assertNotIn("torch_bump_vertex", function("draw_lm_layer"))

    def test_level_hot_stays_on_the_hot_functions(self):
        """LEVEL_HOT (O3) is a tag on the next function: it sits right above draw_chunk and the cut's functions, never above a #if."""
        self.assertNotIn("LEVEL_HOT\n#if", LEVEL)
        self.assertIn("#endif\n/* Transform one chunk into view space and submit its triangles; vertex colour = baked lighting. */\nLEVEL_HOT\nstatic void draw_chunk(const bsp_chunk *c) {", LEVEL)
        for sig in ("static void __attribute__((noinline)) torch_cell_leaf(", "static void torch_cell_cut(", "static void torch_cells_chunk("):
            self.assertIn("LEVEL_HOT\n" + sig, LEVEL)

    def test_budgets_and_no_per_frame_print(self):
        self.assertIn("#define TORCH_CELLS_MAX 384", LEVEL)
        self.assertIn("#define TORCH_NODES_MAX 3072", LEVEL)
        self.assertIn("#define TORCH_CELL_WU 0.5f", LEVEL)
        for body in (function("torch_cell_cut"), function("torch_cells_chunk"), function("torch_cell_light"), block("static void __attribute__((noinline)) torch_cell_leaf(")):
            self.assertNotIn("printf", body)   # serial 115200 baud: no per-frame print
        frame = function("torch_muzzle_frame")
        self.assertIn("torch_cells_used = 0;", frame)                         # once a frame
        self.assertIn("torch_nodes_used = 0;", frame)
        self.assertIn("!(torch_cells_logged & 4)", frame)                     # the cell cap row: once a level
        self.assertIn("!(torch_cells_logged & 8)", frame)                     # the node budget row: once a level
        self.assertIn("if (serial_verbose) {", frame)                         # the peak rows: FULL serial only
        self.assertIn("const uint8_t pk = torch_cells_peak >= 256 ? 3 : torch_cells_peak >= 128 ? 1 : 0;", frame)   # #498 one row: a jump past 256 marks both bits, so no 128 row after it
        self.assertIn("if (pk & ~torch_cells_logged & 3) { torch_cells_logged |= pk;", frame)
        self.assertIn("torch_cells_peak = torch_cells_used = torch_nodes_peak = torch_nodes_used = 0; torch_cells_logged = 0;", LEVEL)   # a fresh count at the load

    def test_frame_is_per_triangle(self):
        """#464: one UV frame a triangle, never the chunk's first triangle's."""
        chunk = function("torch_cells_chunk")
        self.assertIn("tc_src[0] = a; tc_src[1] = b; tc_src[2] = cc; tc_have = 0;", chunk)
        self.assertLess(chunk.index("tc_have = 0;"), chunk.index("torch_cell_cut(a, b, cc, 0);"))
        leaf = block("static void __attribute__((noinline)) torch_cell_leaf(")
        self.assertIn("if (tc_have == 0) tc_have = torch_tri_frame(tc_src[0], tc_src[1], tc_src[2]) ? 1 : -1;", leaf)
        self.assertLess(leaf.index("tc_have == 0"), leaf.index("bump_parameters = torch_cell_light("))   # made before the first light
        self.assertLess(leaf.index("if (smax < 0.004f) return;"), leaf.index("tc_have == 0"))             # and only for a piece that is sent
        self.assertNotIn("bump_basis", chunk)   # no chunk frame
        self.assertNotIn("tc_tan =", chunk)
        frame = block("static int torch_tri_frame(")
        self.assertIn("if (shz_vec3_dot(n, shz_vec3_init(a[0] + b[0] + c[0], a[1] + b[1] + c[1], a[2] + b[2] + c[2])) > 0.0f) n = shz_vec3_neg(n);", frame)   # faces the eye
        self.assertIn("LEVEL_HOT\nstatic int torch_tri_frame(", LEVEL)

    def test_cut_keeps_winding_and_light_is_per_piece(self):
        cut = function("torch_cell_cut")
        self.assertIn("torch_cell_cut(e0, mid, o, depth + 1);", cut)
        self.assertIn("torch_cell_cut(mid, e1, o, depth + 1);", cut)
        self.assertIn("if (depth >= TORCH_CELL_DEPTH) return;", cut)      # a node still too long at the limit is dropped, never sent fat
        leaf = block("static void __attribute__((noinline)) torch_cell_leaf(")
        self.assertIn("shz_vec3_normalize_safe(shz_vec3_neg(ctr))", leaf)   # the piece's own light: from its centre toward the eye
        self.assertIn("torch_bump_strength(", leaf)                         # the piece's own corners
        self.assertIn("if (!sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)) return;", leaf)   # emit() has no area test of its own
        self.assertIn("if (out & (OUT_NEAR | OUT_GUARD)) clip_emit(r[0], r[1], r[2]); else emit(r[0], r[1], r[2]);", leaf)

    def test_muzzle_reach_follows_the_light(self):
        frame = function("torch_muzzle_frame")
        self.assertIn("rad + shz_sqrtf(best)", frame)   # a muzzle that is not at the eye (a vehicle's gun) reaches its radius past where it is
        self.assertIn("shz_fminf(want, TORCH_BUMP_MUZZLE_MAX)", frame)           # the keep pool holds no more than that
        self.assertIn("!(torch_cells_logged & 16)", frame)                       # said once when it bites


if __name__ == "__main__":
    unittest.main()
