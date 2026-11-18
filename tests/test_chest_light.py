"""F-CORTANA-CHEST-LIGHT (src/chest_light.h, src/level.c chest_wants / chest_chunk): Cortana's chest light, a soft violet omni light in the world around her.
The pure part runs on the host (tests/chest_light_test.c); the world loop the lamps and the chest light share (dyn_shade_chunk) is cut out of level.c and run
against the loop it replaced; the carrier in level.c is pinned by source: its own budget, no self-illuminated chunk (the a10 nav wall screens of F82 stay as
they are), not in the dyn_frame list (the objects, the F78 command display model among them, never see it), no gate but "she was drawn", the colour floats
written for a chunk it takes (the lazy exact colour path of xform_chunk writes none), state zeroed on unload, nothing in a match."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from test_depth_cues import build_and_run, function, LEVEL

ROOT = Path(__file__).resolve().parents[1]
HEADER = (ROOT / "src/chest_light.h").read_text(encoding="utf-8")
GAPS = (ROOT / "docs/plans/FEATURE_GAPS.md").read_text(encoding="utf-8")

# the vertex loop of dyn_chunk before the chest light (level.c at 6fc72f27), `d` being the draw list: dyn_shade_chunk must do exactly this
OLD_LOOP = """
static void old_loop(const bsp_chunk *c, const bsp_vertex *src, dynlight_draw_t *d) {
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        const shz_vec3_t n = world_oct_normal(src[i].lu, src[i].lv);
        float rgb[3] = { 0.0f, 0.0f, 0.0f };
        dynlight_shade(d, src[i].x, src[i].y, src[i].z, n.x, n.y, n.z, rgb);
        if (rgb[0] + rgb[1] + rgb[2] <= 0.0f) continue;
        float *o = &xf[i * XF_STRIDE];
        o[5] += rgb[0]; o[6] += rgb[1]; o[7] += rgb[2];
        xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
    }
}
"""

HARNESS = r"""
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "bsp_xform.h"
#include "chest_light.h"
#include "dynlight.h"

typedef struct { uint32_t vertex_count; } bsp_chunk;   /* the loop reads nothing else of level.c's bsp_chunk */
static float *xf;
static uint32_t *xf_argb;
static uint8_t draw_alpha = 255;
static dynlight_draw_t dyn_draw;

@WORLD_OCT_NORMAL@
@SHADE_CHUNK@
@OLD_LOOP@

static uint32_t rng = 12345u;
static float frand(float lo, float hi) { rng = rng * 1664525u + 1013904223u; return lo + (hi - lo) * (float)(rng >> 8) * (1.0f / 16777216.0f); }

int main(void) {
    enum { N = 96 };
    bsp_vertex src[N];
    float xa[N * XF_STRIDE], xb[N * XF_STRIDE];
    uint32_t aa[N], ab[N];
    for (int round = 0; round < 40; round++) {
        for (int i = 0; i < N; i++) {
            src[i] = (bsp_vertex){ frand(-2.0f, 2.0f), frand(-2.0f, 2.0f), frand(-2.0f, 2.0f), 0.0f, 0.0f, frand(-1.0f, 1.0f), frand(-1.0f, 1.0f), 0 };
            for (int k = 0; k < XF_STRIDE; k++) xa[i * XF_STRIDE + k] = xb[i * XF_STRIDE + k] = frand(0.0f, 1.5f);
            aa[i] = ab[i] = 0x01020304u;
        }
        dynlight_set_t none;
        memset(&none, 0, sizeof(none));
        dyn_draw.count = 0;
        for (int l = 0; l < 1 + round % 3; l++) {
            const float at[3] = { frand(-1.5f, 1.5f), frand(-1.5f, 1.5f), frand(-1.5f, 1.5f) };
            dynlight_frame_light_t fl;
            chest_light_make(&fl, at, frand(0.0f, 1.0f));
            dynlight_draw_world(&none, &fl, 1.6f, &dyn_draw.l[dyn_draw.count++]);
        }
        draw_alpha = (uint8_t)(round % 2 ? 255 : 200);
        const bsp_chunk c = { N - (uint32_t)(round % 5) };
        xf = xa; xf_argb = aa;
        dyn_shade_chunk(&c, src);
        xf = xb; xf_argb = ab;
        old_loop(&c, src, &dyn_draw);
        assert(!memcmp(xa, xb, sizeof(xa)));
        assert(!memcmp(aa, ab, sizeof(aa)));
        if (round == 0) {   /* the test would pass for any no-op: the light did reach some vertices */
            int changed = 0;
            for (int i = 0; i < N; i++) changed += aa[i] != 0x01020304u;
            assert(changed > 0);
        }
    }
    printf("dyn_shade_chunk: ok\n");
    return 0;
}
"""


class ChestLightHost(unittest.TestCase):
    def test_pure_part(self):
        self.assertIn("chest_light_test: ok", build_and_run("chest_light_test.c", ["dynlight.c", "objfunc.c"]))

    def test_shared_world_loop_is_the_old_loop(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        shade = function("dyn_shade_chunk")
        shade = "static " + shade[shade.index("void dyn_shade_chunk"):]
        src = (HARNESS.replace("@WORLD_OCT_NORMAL@", function("world_oct_normal"))
               .replace("@SHADE_CHUNK@", shade).replace("@OLD_LOOP@", OLD_LOOP))
        with tempfile.TemporaryDirectory() as tmp:
            c_file, exe = Path(tmp) / "h.c", Path(tmp) / "h.exe"
            c_file.write_text(src, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"), str(c_file), str(ROOT / "src/dynlight.c"), str(ROOT / "src/objfunc.c"), "-lm", "-o", str(exe)],
                           check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("dyn_shade_chunk: ok", result.stdout)


class ChestLightHeader(unittest.TestCase):
    def test_constants(self):
        self.assertIn("#define CHEST_LIGHT_RADIUS 1.25f", HEADER)       # OpenCE ligh `he light` 488
        self.assertIn("#define CHEST_WORLD_BUDGET 800u", HEADER)
        self.assertIn("chest_light_tint[3] = { 0.35f, 0.15f, 1.00f }", HEADER)   # her pick B
        self.assertIn("#define CHEST_LIGHT_LEVEL 0.5f", HEADER)
        self.assertNotIn("LIGHTS_FULL", HEADER)     # the budget has no ALL LAMPS exception

    def test_math_is_sh4zam(self):
        self.assertIn("shz_fmaf", HEADER)
        self.assertNotIn("sqrtf(", HEADER.replace("shz_", ""))


class ChestLightCarrier(unittest.TestCase):
    def test_own_pass_and_budget(self):
        wants, chunk = function("chest_wants"), function("chest_chunk")
        self.assertIn("chest_light_wants(chest_light.left, c->vertex_count,", wants)
        self.assertIn("chest_light.left -= c->vertex_count", chunk)
        self.assertNotIn("dyn_world_left", wants + chunk)

    def test_skips_self_illuminated_chunks(self):
        body = function("chest_wants")
        self.assertIn("material_si ? material_si[c->material] >= 0 : dyn_set.si_count != 0", body)   # fail CLOSED when the table is missing
        self.assertNotIn("material_si &&", body)

    def test_not_in_the_frame_list(self):
        for name in ("chest_wants", "chest_chunk", "chest_light_capture", "chest_light_update"):
            body = function(name)
            self.assertNotIn("dynlight_frame_push", body)
            self.assertNotIn("dyn_frame", body)

    def test_no_gate_but_drawn(self):
        body = function("chest_light_update")
        self.assertIn("chest_light.on = chest_light.seen;", body)
        self.assertNotIn("object_lighting_mode", body)
        self.assertNotIn("CPERF_OFF", body)
        self.assertIn("chest_light.left = CHEST_WORLD_BUDGET;", body)

    def test_call_sites(self):
        draw = function("draw_chunk")
        # prepare first (before any xform_chunk of the lit branch), the pass right after dyn_chunk
        self.assertRegex(draw, r"else \{\n\s*CHEST_PREPARE\(c\);[^\n]*\n\s*const int near_sample")
        self.assertRegex(draw, r"if \(dyn_lights_on \|\| weapon_world_on\) dyn_chunk\(c, src\);[^\n]*\n\s*CHEST_CHUNK\(c, src\);")
        self.assertLess(draw.index("CHEST_PREPARE(c);"), draw.index("xform_chunk(c, src, XF_LIT, floor_on, 1)"))
        self.assertIn("CHEST_CAPTURE(pl, posed ? skin : NULL, m->nodes);", LEVEL)
        self.assertRegex(function("dyn_frame_update"), r"\{\n\s*CHEST_UPDATE\(\);")

    def test_lazy_exact_colour_path_writes_the_floats(self):
        # xform_chunk's lazy exact path writes no float r g b; chest_chunk adds to them (dyn_shade_chunk), so a chunk the light takes must not go lazy
        body = function("xform_chunk")
        self.assertIn("mode == XF_LIT && !sample && !dyn_lights_on && !weapon_world_on && !CHEST_NEEDED", body)
        self.assertIn("#define CHEST_NEEDED (chest_light.need)", LEVEL)
        self.assertIn("#define CHEST_NEEDED 0", LEVEL)
        self.assertIn("chest_light.need = chest_light.on && chest_wants(c);", LEVEL)
        self.assertIn("if (chest_light.need) { chest_chunk(c, src); chest_light.need = 0; }", LEVEL)   # cleared after the pass: other branches keep the fast path

    def test_state_zeroed_on_unload(self):
        self.assertIn("CHEST_RESET();", function("unload_bsp"))
        self.assertIn("#define CHEST_RESET() memset(&chest_light, 0, sizeof(chest_light))", LEVEL)

    def test_nothing_in_a_match(self):
        self.assertIn("#define CHEST_LIGHT_ON (!DCE_MULTIPLAYER)", LEVEL)   # -DCHEST_LIGHT_ON=0 = every hook out
        self.assertRegex(LEVEL, r"#if CHEST_LIGHT_ON\n[^\n]*\n[^\n]*\nstatic struct \{ float pos\[3\], breath; uint32_t left; uint8_t seen, on, need; \} chest_light;")
        for macro in ("CHEST_PREPARE(c)", "CHEST_CHUNK(c, src)", "CHEST_CAPTURE(pl, skin, nodes)", "CHEST_UPDATE()", "CHEST_RESET()"):
            self.assertIn("#define %s ((void)0)" % macro, LEVEL)
        # the shared loop stays inside dyn_chunk in a match
        self.assertRegex(LEVEL, r"#if !CHEST_LIGHT_ON\nstatic inline __attribute__\(\(always_inline\)\)[^\n]*\n#else\nstatic __attribute__\(\(noinline\)\)\n#endif\nvoid dyn_shade_chunk")

    def test_one_world_loop_shared(self):
        self.assertIn("dyn_shade_chunk(c, src);", function("dyn_chunk"))
        self.assertIn("dyn_shade_chunk(c, src);", function("chest_chunk"))
        self.assertEqual(LEVEL.count("dynlight_shade(&dyn_draw,"), 1)
        self.assertIn("dyn_draw.count = 1;", function("chest_chunk"))

    def test_the_chest_point(self):
        body = function("chest_light_capture")
        self.assertIn("CORTANA2_SPINE1_NODE", body)
        self.assertIn("chest_light.seen = 1;", body)

    def test_breath_kept(self):
        self.assertIn("cortana2_breath = b;", function("cortana2_prepare"))
        # a match keeps no copy of it: both the variable and the store are outside CHEST_LIGHT_ON
        self.assertIn("#if CHEST_LIGHT_ON\nstatic float cortana2_breath;", LEVEL)
        self.assertIn("#if CHEST_LIGHT_ON\n    cortana2_breath = b;\n#endif", LEVEL)

    def test_no_player_text(self):
        # her word: no menu note, no OBJECT LIGHTING wording, no guide line
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md", "src/menu.c"):
            self.assertNotIn("chest light", (ROOT / doc).read_text(encoding="utf-8").lower())

    def test_tracker_row(self):
        row = next(l for l in GAPS.splitlines() if l.startswith("| F-CORTANA-CHEST-LIGHT |"))
        for needle in ("DEPARTURE", "chest_chunk", "tests/test_chest_light.py", "material_si", "lm_take", "object_lights.c"):
            self.assertIn(needle, row)


if __name__ == "__main__":
    unittest.main()
