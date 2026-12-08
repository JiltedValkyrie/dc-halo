"""#259 F-BATON-GLOW (her words 2026-11-10: "I think there is a shader for a bright / hot strobe that we need to implement", and "the glow sticks also need a very
faint halo around the glow"): the glow sticks, scenery\\baton\\baton (a10's x10 hangar scene, c10).

Source pins: the tag's numbers in ONE block of src/level.c (the pulse's period, change colour A's lower bound, the light volume's tint, alpha, length, radius and its
4 / 6 wu fade), the pulse on the clock and phase the stick's own light runs on (objfunc_periodic at 57 x the placement's index: in every OBJECT LIGHTING mode, in a
baked scene too), the stick's lift a channel at a time to the change colour of the moment, the halo's level law and cap, the per-name scope (one model, one shader:
the Spark's glow path untouched) and that a match compiles none of it. The pulse's shape is checked on the real src/objfunc.c with the host compiler. The converter
half on a synthetic map: base + white x the multipurpose GREEN as it is (not the Spark's shaped mask)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
BS = chr(92)
MODEL = "scenery" + BS + "baton" + BS + "baton"
SHADER = "scenery" + BS + "baton" + BS + "shaders" + BS + "baton_cutscene"


def function(name):
    return re.search(rf"^static [^\n]*?\b{name}\([^\n]*\)\s*\{{[^\n]*\n.*?^\}}", LEVEL, re.S | re.M).group()


def define(name):
    return re.search(rf"^#define {name} [^/\n]*", LEVEL, re.M).group().strip()


PULSE_MAIN = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include "objfunc.h"
int main(void) {
    /* the stick's A out as level.c baton_pulse calls it: the cosine wave at (57 x index + ticks) / 30 s x 1 / 0.5 s */
    float lo = 2.0f, hi = -1.0f;
    for (uint32_t ticks = 0; ticks < 60; ticks++) {
        const float p = objfunc_periodic(OBJFUNC_WAVE_COSINE, (float)(57u * 3u + ticks) * (0.033333335f / 0.5f));
        assert(p >= 0.0f && p <= 1.0f);
        /* a smooth cosine, normalised to 0..1. Its cycle: OpenCE's table holds 7 cycles in 256 entries and is read at 25.6 entries a unit (objfunc.c build_periodic,
         * objfunc_periodic), so one cycle is the tag's period / 0.7 = 0.714 s (21.4 ticks), not 0.5 s */
        const float want = 0.5f * (1.0f + cosf(6.2831855f * 0.7f * (float)(57u * 3u + ticks) / 15.0f));
        assert(fabsf(p - want) < 0.04f);
        if (p < lo) lo = p;
        if (p > hi) hi = p;
    }
    assert(lo < 0.05f && hi > 0.95f);                       /* the whole swing: dark blue .. white */
    /* neighbours: 57 ticks apart = 2.66 of those cycles, so 0.66 of a cycle out of step */
    const float a = objfunc_periodic(OBJFUNC_WAVE_COSINE, (float)(57u * 0u) * (0.033333335f / 0.5f)), b = objfunc_periodic(OBJFUNC_WAVE_COSINE, (float)(57u * 1u) * (0.033333335f / 0.5f));
    assert(a > 0.95f && fabsf(b - 0.5f * (1.0f + cosf(6.2831855f * 0.66f))) < 0.04f);
    return 0;
}
'''


class BatonGlow(unittest.TestCase):
    def test_the_tags_numbers_in_one_block(self):
        self.assertEqual(define("BATON_MODEL"), '#define BATON_MODEL "scenery' + BS * 2 + "baton" + BS * 2 + 'baton"')
        self.assertEqual(define("BATON_PERIOD_S"), "#define BATON_PERIOD_S 0.5f")
        self.assertIn("static const float BATON_GLOW_LO[3] = { 0.035f, 0.0f, 0.682f };", LEVEL)     # change colour A's lower bound; the upper is white
        self.assertIn("static const float BATON_HALO_RGB[3] = { 0.0f, 0.0f, 0.984f };", LEVEL)      # the light volume's tint
        self.assertEqual(define("BATON_HALO_LEVEL"), "#define BATON_HALO_LEVEL 0.15f")              # one disc's alpha: her "very faint"
        self.assertEqual(define("BATON_HALO_LENGTH"), "#define BATON_HALO_LENGTH 0.12f")
        self.assertEqual(define("BATON_HALO_RADIUS"), "#define BATON_HALO_RADIUS 0.055f")
        self.assertEqual(define("BATON_HALO_SCALE"), "#define BATON_HALO_SCALE 1.0f")
        self.assertEqual(define("BATON_HALO_NEAR_WU"), "#define BATON_HALO_NEAR_WU 4.0f")
        self.assertEqual(define("BATON_HALO_FAR_WU"), "#define BATON_HALO_FAR_WU 6.0f")
        self.assertEqual(define("BATON_HALO_MAX"), "#define BATON_HALO_MAX 8")

    def test_one_pulse_for_stick_halo_and_light(self):
        pulse = function("baton_pulse")
        self.assertIn("const uint32_t ticks = device_functions_live() && !cinema_mode ? gameplay.tick : (uint32_t)(timer_ms_gettime64() * 30 / 1000);", pulse)
        self.assertIn("const uint32_t ticks = live && !cinema_mode ? gameplay.tick : (uint32_t)(timer_ms_gettime64() * 30 / 1000);", function("dyn_frame_update"))   # the lights' clock: the same rule
        self.assertIn("return objfunc_periodic(OBJFUNC_WAVE_COSINE, (float)(57u * index + ticks) * (0.033333335f / BATON_PERIOD_S));", pulse)
        self.assertNotIn("object_lighting_mode", pulse)                        # every lighting mode: ROOM too (dyn_frame_update returns early there)
        objfunc = (ROOT / "src" / "objfunc.c").read_text(encoding="utf-8")
        self.assertIn("const float huh = (float)(57u * abs_index + ticks) * 0.033333335f;", objfunc)   # the phase the stick's own light takes (dynlight_update_functions: the placement's index)
        self.assertIn("(uint32_t)(s->placement[i] < 0 ? 0 : s->placement[i]), ticks,", (ROOT / "src" / "dynlight.c").read_text(encoding="utf-8"))
        prep = function("baton_prepare")
        self.assertIn("if (!m->baton || pl < placements || pl >= placements + placement_count) return;", prep)
        self.assertIn("for (int k = 0; k < 3; k++) baton_rgb[k] = shz_lerpf(BATON_GLOW_LO[k], 1.0f, p);", prep)   # change colour A: deep blue .. white
        self.assertIn("h->p = p;", prep)                                       # the halo: the same value
        self.assertIn('if (!model_marker(m, "glow", pl->variant, &node, &local)) return;', prep)
        self.assertIn("    baton_prepare(m, pl);   /* #259 */\n", function("build_ctx"))

    def test_pulse_shape_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as folder:
            c, exe = Path(folder) / "pulse.c", Path(folder) / "pulse.exe"
            c.write_text(PULSE_MAIN)
            subprocess.run([cc, "-std=gnu17", "-O1", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), str(ROOT / "src" / "objfunc.c"),
                            "-o", str(exe), "-lm"], check=True)
            subprocess.run([str(exe)], check=True)

    def test_the_stick_lifts_to_the_colour_of_the_moment(self):
        part = function("baton_part_vertices")
        self.assertIn("o[5] = shz_lerpf(o[5], baton_rgb[0] * brightness, k); o[6] = shz_lerpf(o[6], baton_rgb[1] * brightness, k); o[7] = shz_lerpf(o[7], baton_rgb[2] * brightness, k);", part)   # TO the colour of the moment: deep blue survives a lit room
        self.assertIn("const float gain = BATON_GLOW_GAIN * (1.0f / 255.0f);", part)   # the mask share; the brightness setting rides on the target colour
        # the stick only, and before the Spark's line, which stays as it was
        self.assertIn("        if (m == baton_m && (part_flags & PART_PAD_GLOW) && mode != PV_FLAT) baton_part_vertices(src, vertex_count);", LEVEL)
        self.assertLess(LEVEL.index("baton_part_vertices(src, vertex_count);"), LEVEL.index("cc_part_vertices(src, vertex_count, draw_cc);"))   # Senior's review: before the change colour branch, or a cc record would take it
        self.assertIn("        else if ((part_flags & PART_PAD_GLOW) && mode != PV_FLAT) glow_part_vertices(src, vertex_count);   /* #102 the Spark's eye and bands */\n", LEVEL)
        self.assertLess(LEVEL.index("baton_part_vertices(src, vertex_count);"), LEVEL.index("glow_part_vertices(src, vertex_count);   /* #102"))
        self.assertIn("o[5] = shz_fmaxf(o[5], k); o[6] = shz_fmaxf(o[6], k); o[7] = shz_fmaxf(o[7], k);", function("glow_part_vertices"))   # the Spark: untouched

    def test_the_halo(self):
        halo = function("draw_baton_halos")
        self.assertIn("baton_halo_n = 0;", halo)                                # the list is this frame's
        self.assertIn("if (c[2] <= near_z || c[2] >= BATON_HALO_FAR_WU) continue;", halo)   # gone past the far fade, as the volume
        self.assertIn("const float level = BATON_HALO_LEVEL * shz_saturatef((c[2] - BATON_HALO_FAR_WU) * (1.0f / (BATON_HALO_NEAR_WU - BATON_HALO_FAR_WU))) * h->p * brightness;", halo)
        self.assertIn("if (!(level > 0.0f)) continue;", halo)                   # A out 0: skipped
        self.assertIn("const float r = BATON_HALO_SCALE * (0.5f * BATON_HALO_LENGTH + BATON_HALO_RADIUS) * focal * s.inv * rscale;", halo)   # the 8 discs' whole extent
        self.assertIn("beam_project(c, &s);", halo)                             # the shared projection (Senior's trim), no hand copy
        self.assertEqual(halo.count("emit_glow_quad("), 1)                      # ONE quad a stick (4 vertices)
        self.assertIn("emit_glow_quad(FX_SHEET_FLASH, 1, s.x, s.y, s.inv, r, pack_rgb(0xff000000u, BATON_HALO_RGB[0] * level, BATON_HALO_RGB[1] * level, BATON_HALO_RGB[2] * level));", halo)   # the resident sheet, additive: no texture of its own
        self.assertIn("if (verts_left <= 8) break;", halo)
        self.assertNotIn("cinema_mode", halo)                                   # the x10 scene's two sticks too
        prep = function("baton_prepare")
        self.assertIn("if (at == BATON_HALO_MAX) return;", prep)                # the cap
        self.assertIn("while (at < baton_halo_n && baton_halo[at].placement != index) at++;", prep)   # once a frame a stick (both passes come here)
        self.assertIn("        PROFILE_JOB(FP_FX, FX_TIMED(2, draw_baton_halos()));   /* #259 the glow sticks' faint halos: in play and in a baked scene */\n", LEVEL)

    def test_scope_one_model_and_never_in_a_match(self):
        self.assertEqual(LEVEL.count('baton = !DCE_MULTIPLAYER && '), 2)        # both model loaders, 0 in a match
        self.assertIn('m->baton = !DCE_MULTIPLAYER && name && !strcmp(name, "scenery' + BS * 2 + "baton" + BS * 2 + 'baton");', LEVEL)
        self.assertIn("#else\n#define baton_prepare(m, pl) ((void)0)\n#endif\n", LEVEL)
        for name in ("baton_part_vertices", "draw_baton_halos", "baton_prepare", "baton_pulse"):
            i = LEVEL.index("static " + ("__attribute__((noinline)) " if name == "baton_part_vertices" else "") + ("void " if name != "baton_pulse" else "float ") + name + "(")
            self.assertGreater(LEVEL.rfind("#if !DCE_MULTIPLAYER", 0, i), LEVEL.rfind("#endif", 0, i), name)   # inside a campaign-only block
        import convert_bitmaps as cbm
        import convert_models as cm
        self.assertEqual(cbm.GLOW_PLAIN, {SHADER: (1.0, 1.0, 1.0)})
        self.assertEqual(cbm.GLOW_SHADERS, ("characters" + BS + "monitor" + BS + "shaders" + BS + "monitor",))   # the Spark's table as it was
        self.assertEqual(cm.GLOW_VERTEX_MODELS, ("characters" + BS + "monitor" + BS + "monitor", MODEL))
        self.assertEqual(cm.GLOW_VERTEX_PLAIN, (MODEL,))

    def test_bake_base_plus_plain_green(self):
        import numpy as np
        from PIL import Image
        import convert_bitmaps as cbm
        base = np.zeros((8, 4, 4), np.uint8)
        base[..., :3] = (20, 30, 40)
        base[..., 3] = 255
        multi = np.zeros((8, 4, 4), np.uint8)
        multi[4:, :, 1] = 255                 # the glowing half: the lower one, where the Spark's shaping blurs and lowers its bands
        multi[..., 3] = 255
        saved = cbm.decode
        try:
            cbm.decode = lambda m, bd: Image.fromarray(multi, "RGBA")

            class Tag:
                node = {"bitmap data": [None]}
            out = np.asarray(cbm.apply_glow(None, Image.fromarray(base, "RGBA"), (Tag, [1.0, 1.0, 1.0], "plain"))).astype(int)
            shaped = np.asarray(cbm.apply_glow(None, Image.fromarray(base, "RGBA"), (Tag, [1.0, 1.0, 1.0]))).astype(int)
        finally:
            cbm.decode = saved
        self.assertTrue((out[7, :, :3] == 255).all())                        # masked: white (the pulse's top; the vertex colour brings it down to the blue)
        self.assertTrue((out[0, :, :3] == (20, 30, 40)).all())             # unmasked: the base map as it is
        self.assertTrue((out[..., 3] == 255).all())
        self.assertFalse((shaped == out).all())                              # the Spark's row shapes its mask (blurred bands): not the stick's path


if __name__ == "__main__":
    unittest.main()
