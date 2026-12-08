"""CHEST MOTION: Cortana's chest springs driven by the AGE slider 0..99 (0 = OFF; src/secondary_motion.h, level.c jig_prepare / part_vertices jig, tools/assets/jiggle_weights.py,
the VIDEO OBJECTS row). DEPARTURE, not OpenCE: the user's request 2026-10-22 ("Go full DOA2", then "They BOUNCE and jiggle"), a kill-switched feature on the
Halo 2 Cortana only."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

from test_depth_cues import LEVEL, ROOT, build_and_run, function

sys.path.insert(0, str(ROOT / "tools" / "assets"))
import apply_preferred_models as apm  # noqa: E402
import custom_models as cu  # noqa: E402
import jiggle_weights as jw  # noqa: E402

ASSETS = ROOT / "assets_build" / "a10"
FILES = ("models.pak", "models.json", "bitmaps.pak", "bitmaps.json", "tagindex.bin")
HAVE_A10 = all((ASSETS / f).exists() for f in FILES)
CORTANA = 390


class HostTests(unittest.TestCase):
    def test_spring(self):
        # the design's scenarios: the HIGH snap stop bounces about 40% of chest width, NORMAL a fraction; L / R independent; 3-5 bounces; soft limit; paused freezes;
        # cut / NaN / clock back / gap reseed; scale and frame rate do not change it
        self.assertIn("secondary_motion_test: ok", build_and_run("secondary_motion_test.c", []))

    def test_the_look_is_named_constants_of_the_header_only(self):
        h = (ROOT / "src/secondary_motion.h").read_text(encoding="utf-8")
        names = ("JIG_FREQ_LZ", "JIG_FREQ_LY", "JIG_FREQ_LX", "JIG_FREQ_RZ", "JIG_FREQ_RY", "JIG_FREQ_RX", "JIG_ZETA_L", "JIG_ZETA_R", "JIG_AXIS_GAIN_X",
                 "JIG_AXIS_GAIN_Y", "JIG_AXIS_GAIN_Z", "JIG_G1", "JIG_T1", "JIG_L1", "JIG_G30", "JIG_T30", "JIG_L30", "JIG_G50", "JIG_T50", "JIG_L50", "JIG_VIEWER_SCALE", "JIG_G99", "JIG_T99", "JIG_L99", "JIG_CHEST_W")
        for name in names:
            self.assertRegex(h, rf"#define {name} [0-9.]+f", name)
        for side in "LR":   # underdamped: 3 to 5 visible bounces
            self.assertTrue(0.10 <= float(re.search(rf"#define JIG_ZETA_{side} ([0-9.]+)f", h).group(1)) <= 0.20)
        self.assertNotEqual(re.search(r"#define JIG_FREQ_LZ ([0-9.]+)f", h).group(1), re.search(r"#define JIG_FREQ_RZ ([0-9.]+)f", h).group(1))   # not in lockstep
        self.assertIn("#define CORTANA_JIGGLE 1", h)
        self.assertIn("shz_vec3_cross", h)   # SH4ZAM first; the spring itself is scalar (SH4ZAM has no spring)
        self.assertIn("frequency, Hz", h)    # the one table at the top
        # the four AGE anchors: 1 barely moves, 30 the v2 NORMAL (the default), 50 the v1 amount, 99 the v2 HIGH, nothing above it; the viewer's factor is 50 % (it was 10 %: the slider could not be seen there)
        # turn gains T50 6.75 and T30 2.0 (8.4 / 2.5 before SH4ZAM 60eda9e's atan2f: the same printed table, tests/secondary_motion_test.c)
        for k, want in (("G99", 2.2), ("T99", 10.0), ("L99", 0.45), ("G50", 1.1), ("T50", 6.75), ("L50", 0.25), ("G30", 1.0), ("T30", 2.0), ("L30", 0.18), ("VIEWER_SCALE", 0.50)):
            self.assertEqual(float(re.search(rf"#define JIG_{k} ([0-9.]+)f", h).group(1)), want, k)
        self.assertIn("#define JIG_AGE_ANCHORS 4", h)
        # her 2026-11-05 ramp: slider 30 shows the curve's 25, slider 99 its 50 (the behaviour is tests/secondary_motion_test.c; the constants and the one place that uses them here)
        self.assertEqual((int(re.search(r"#define JIG_AGE_DEFAULT_EQUIV (\d+)", h).group(1)), int(re.search(r"#define JIG_AGE_TOP_EQUIV (\d+)", h).group(1))), (25, 50))
        self.assertIn("#define JIG_L_TOP JIG_L50", h)
        self.assertIn("{ 1.0f, 30.0f, 50.0f, 99.0f }", h)
        self.assertIn("jig_age_params(age) maps AGE 1..99", h)
        for name in names:   # no constant of the look is repeated outside the header
            self.assertNotIn(f"#define {name}", LEVEL)


class Weights(unittest.TestCase):
    def test_only_the_front_of_the_torso_in_the_bust_band(self):
        rng = np.random.default_rng(3)
        pos = rng.uniform([-0.03, -0.05, 0.0], [0.03, 0.05, 0.19], (4000, 3))
        n0 = rng.choice([0, 3, 6, 7, 10, 12, 14, 16, 26], 4000)
        w = jw.chest_weights(pos, n0)
        self.assertEqual(w.dtype, np.uint8)
        owned = np.isin(n0, jw.TORSO_NODES)
        self.assertFalse(w[~owned].any(), "an arm, head or leg vertex has a weight")
        self.assertFalse(w[(pos[:, 2] <= jw.Z_LO) | (pos[:, 2] >= jw.Z_HI)].any(), "weight outside the height band")
        self.assertFalse(w[np.abs(pos[:, 1]) >= jw.Y_END].any(), "weight outside the width band")
        self.assertFalse(w[pos[:, 0] <= jw.X_BACK].any(), "the back moves")
        self.assertTrue((w > 0).any() and w.max() <= 255)

    def test_smooth_to_zero_at_the_edges(self):
        n = 400
        z = np.linspace(jw.Z_LO, jw.Z_HI, n)
        pos = np.c_[np.full(n, 0.006), np.full(n, 0.008), z]
        w = jw.chest_weights(pos, np.full(n, 6)).astype(int)
        self.assertEqual((w[0], w[-1]), (0, 0))
        self.assertLessEqual(np.abs(np.diff(w)).max(), 12, "a step in the weights shows as a crease")   # no cliff along the height
        y = np.linspace(0, jw.Y_END, n)
        pos = np.c_[np.full(n, 0.006), y, np.full(n, (jw.Z_LO + jw.Z_HI) / 2)]
        w = jw.chest_weights(pos, np.full(n, 6)).astype(int)
        self.assertEqual(w[-1], 0)
        self.assertLessEqual(np.abs(np.diff(w)).max(), 12)
        self.assertLess(w[0], w[n // 4], "the centre line is softer than the sides (two masses)")
        self.assertEqual(w.max(), 255)   # the peak is the full weight: the cap in secondary_motion.h is the whole offset there

    def test_the_package_counts(self):
        """Measured on the retargeted Halo 2 package (export/h2/cortana preview data) when it is there: the vertices per tier named in the plan."""
        npz = ROOT / "export" / "h2" / "cortana" / "preview.npz"
        if not npz.is_file():
            self.skipTest("no export/h2/cortana/preview.npz")
        d = np.load(npz)
        for tier, key in (("fidelity", "h2"), ("balanced", "balanced"), ("performance", "performance")):
            if f"{key}_pos" not in d:
                continue
            w = jw.chest_weights(d[f"{key}_pos"], d[f"{key}_n0"])
            s = jw.summary(w)
            self.assertTrue(40 <= s["vertices"] <= 160, (tier, s))
            self.assertEqual(s["max"], 255)


TRI = "v 0.004 0.006 0.13\nv 0.006 0.009 0.131\nv 0.005 0.007 0.128\nvt 0 0\nvt 1 0\nvt 0 1\nusemtl {mat}\nf 1/1 2/2 3/3\n"


@unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
class Build(unittest.TestCase):
    def donor(self):
        return dict(cu.read_models((ASSETS / "models.pak").read_bytes()))[CORTANA]

    def blob(self, kind, jiggle):
        donor = self.donor()
        groups = cu.parse_obj_materials(TRI.format(mat="m"))
        skin = np.array([[6, 6, 32767]] * 3)
        return cu.build_blob(donor, groups, {"m": {"kind": kind}}, {"m": 1}, skin=skin, jiggle=jiggle)

    def pads(self, blob):
        import struct
        nv, = struct.unpack_from("<I", blob, 20)
        off = struct.unpack_from("<9I", blob, 36)[7]
        return np.frombuffer(blob, cu.cm.VOUT, nv, off)["pad"]

    def test_pad_written_only_when_asked_and_only_on_additive_parts(self):
        on, stats = self.blob("additive", True)
        off, _ = self.blob("additive", False)
        self.assertTrue(self.pads(on).any() and not self.pads(off).any())
        self.assertEqual(stats["jiggle"][0]["vertices"], int((self.pads(on) > 0).sum()))
        self.assertEqual(len(on), len(off))   # no format change, no extra bytes: floors / RAM unchanged
        a, b = bytearray(on), bytearray(off)
        diff = [i for i in range(len(a)) if a[i] != b[i]]
        self.assertTrue(diff and all((i - cu.struct.unpack_from("<9I", bytes(a), 36)[7]) % 24 == 15 for i in diff), "only the pad bytes differ")
        with self.assertRaises(cu.CustomModelError):   # the pad byte of an opaque part is a mask elsewhere
            self.blob("opaque", True)
        self.assertFalse(self.pads(self.blob("opaque", False)[0]).any())

    def test_swap_writes_the_weights_for_both_cortanas_and_nothing_else_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            self.assertEqual(apm.JIGGLE_PREFERRED, {"characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced"})
            self.assertIn("+jig", apm.signature(ROOT / "tools/assets/apply_preferred_models.py", "explicit", True))
            self.assertNotIn("+jig", apm.signature(ROOT / "tools/assets/apply_preferred_models.py", "explicit", False))
            # a model that is not one of the two Cortanas is never built with weights: the call site passes `path in JIGGLE_PREFERRED`
            src = (ROOT / "tools/assets/apply_preferred_models.py").read_text(encoding="utf-8")
            self.assertEqual(src.count("path in JIGGLE_PREFERRED"), 5)   # signature x3, build x2
            self.assertNotIn("jiggle=True", src)
            # the real thing on a copy of a10's tables: every other model is byte for byte what it was, her blob differs in pad bytes only
            for f in FILES:
                shutil.copy(ASSETS / f, tmp / f)
            before = dict(cu.read_models((tmp / "models.pak").read_bytes()))
            bitmaps_before = (tmp / "bitmaps.pak").read_bytes()
            report = apm.apply(tmp)
            self.assertEqual(report["paths"], ["characters\\cortana\\cortana"])
            after = dict(cu.read_models((tmp / "models.pak").read_bytes()))
            self.assertEqual(set(before), set(after))
            self.assertEqual([t for t in before if before[t] != after[t]], [CORTANA] if before[CORTANA] != after[CORTANA] else [])
            self.assertEqual((tmp / "bitmaps.pak").read_bytes(), bitmaps_before)
            self.assertGreaterEqual(len(after[CORTANA]), len(before[CORTANA]))   # optional body channel adds or retains a few hundred bytes
            a, b = before[CORTANA], after[CORTANA]
            vertices = cu.struct.unpack_from("<9I", a, 36)[7]
            count = cu.struct.unpack_from("<I", a, 20)[0]
            after_vertices = cu.struct.unpack_from("<9I", b, 36)[7]
            self.assertEqual(a[vertices:vertices+count*24], b[after_vertices:after_vertices+count*24], "existing chest, colour and skin bytes unchanged")
            self.assertTrue(self.pads(after[CORTANA]).any())
            info = next(m for m in json.loads((tmp / "models.json").read_text()) if m["tag"] == CORTANA)
            self.assertEqual([j["vertices"] > 0 for j in info["jiggle"]], [True, True, True])
            again = (tmp / "models.pak").read_bytes()
            apm.apply(tmp)
            self.assertEqual((tmp / "models.pak").read_bytes(), again)   # applying again changes nothing


class RuntimeWiring(unittest.TestCase):
    def test_prepare_only_for_cortana_with_or_without_a_pose_and_the_option(self):
        body = function("jig_prepare")
        self.assertIn("if (!m->cortana || m->nodes <= JIG_CHEST_NODE) return;", body)   # every other model: nothing, no state
        self.assertIn("const float *S = skin ? skin[JIG_CHEST_NODE].elem : bind;", body)   # no skin (the viewer's bind pose): the placement still drives it
        self.assertIn("jig_params_t jp = jig_age_params(chest_age);", body)                 # the AGE reaches the spring ...
        self.assertIn("jp.gain *= jig_viewer_scale;", body)                                 # ... times the viewer's scale (1 in the game): gain and limit, not the turn gain
        self.assertIn("jp.limit *= jig_viewer_scale;", body)
        self.assertNotIn("jp.turn *=", body)
        self.assertIn("texanim_ms, &jp);", body)
        self.assertIn("if (chest_age <= 0) { jig_reset(st); return; }", body)                  # AGE 0 (OFF) clears the spring
        self.assertIn("texanim_ms", body)                                                       # the pause-excluded clock: paused, no time passes
        self.assertIn("pl->r[", body)                                                           # the world pose (placement matrix), never view_mat
        self.assertNotIn("view_mat", body)
        self.assertNotIn("cam[", body)
        self.assertIn("jig_pending = 1;", body)
        # the clock: no time while the pause menu is up
        clock = function("texanim_clock")
        self.assertIn("!pause_active", clock)

    def test_build_ctx_takes_the_pending_offset_once(self):
        ctx = function("build_ctx")
        self.assertIn("draw_ctx.jig_on = jig_pending;", ctx)
        self.assertIn("jig_pending = 0;", ctx)
        self.assertIn("base.elem", ctx.replace("const float *b = base.elem;", "base.elem"))

    def test_only_the_flat_loops_move_vertices_posed_and_bind_pose(self):
        part = function("draw_part")
        self.assertIn("if (c->jig_on) part_vertices(m, src, vertex_count, 1, PV_FLAT, fr, fg, fb, 0, 0, 1);", part)
        self.assertIn("if (c->jig_on) part_vertices(m, src, vertex_count, 0, PV_FLAT, fr, fg, fb, 0, 0, 1);", part)   # the bind pose (the viewer with no clip)
        calls = re.findall(r"part_vertices\(m, src, vertex_count, [01], PV_[A-Z_]+, [^;]*\);", part)
        self.assertEqual(len(calls), 12)
        self.assertEqual([c for c in calls if c.rstrip(");").endswith(", 1")], [c for c in calls if "PV_FLAT, fr, fg, fb, 0, 0, 1" in c])   # the flat variants only
        pv = re.search(r"static inline __attribute__\(\(always_inline\)\) void part_vertices\(.*?\n}\n", LEVEL, re.S).group(0)
        self.assertIn("const int jig) {", pv)
        self.assertIn("if (jig && vb[15]) {", pv)
        self.assertIn("shz_vec3_lerp(jigr, jigl, side * side * (3.0f - 2.0f * side))", pv)   # left / right by the bind y, a smoothstep across the middle (no tear at the cleavage)
        self.assertIn("vs[1] * 125.0f + 0.5f", pv)

    def test_pose_cull_grows_the_spheres_by_the_cap(self):
        cull = function("pose_cull_setup")
        self.assertIn("draw_ctx.jig_on", cull)
        self.assertIn("m->node_r[i] + draw_ctx.jig_pad", cull)

    def test_the_option_default_35_and_reaches_the_runtime(self):
        self.assertIn("static int chest_age = JIG_AGE_DEFAULT;", LEVEL)
        self.assertIn("jig_set_age(video ? video->age : JIG_AGE_DEFAULT);", function("video_apply_options"))
        self.assertIn("chest_age = age < 0 ? 0 : age > JIG_AGE_MAX ? JIG_AGE_MAX : age;", function("jig_set_age"))
        menu = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        header = (ROOT / "src/secondary_motion.h").read_text(encoding="utf-8")
        for a, b in (("VIDEO_AGE_OFF 0", None), ("VIDEO_AGE_DEFAULT 35", "JIG_AGE_DEFAULT 35"), ("VIDEO_AGE_MAX 99", "JIG_AGE_MAX 99")):
            self.assertIn(a, menu)
            if b:
                self.assertIn(b, header)
        self.assertIn("jig_prepare(m, pl, 0, gallery_posed ? gallery_skin : NULL, dist2);", function("gallery_model_pass"))   # the viewer: the clip's skin, or NULL in the bind pose (v2: still driven by the placement)
        self.assertIn("jig_prepare(m, pl, placement_order[k].i, posed ? skin : NULL, dist2);", function("draw_models"))
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("VROW_AGE", menu_h)
        gallery_h = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        self.assertIn("v.age = player ? player->age : VIDEO_AGE_DEFAULT;", gallery_h)   # the viewer's profile: the player's saved AGE
        gallery = function("level_gallery")
        self.assertIn("jig_set_viewer_scale(JIG_VIEWER_SCALE);", gallery)   # JIG_VIEWER_SCALE of the amplitude on entering the viewer ...
        self.assertIn("jig_set_viewer_scale(1.0f);", gallery)               # ... and the game's full amplitude again on leaving it
        self.assertLess(gallery.index("jig_set_viewer_scale(JIG_VIEWER_SCALE);"), gallery.index("jig_set_viewer_scale(1.0f);"))

        # not a QUALITY knob: no preset field
        self.assertNotIn("age", re.search(r"typedef struct \{ int res_index.*?video_preset_t;", menu_h, re.S).group(0).replace("anti_aliasing", ""))
        self.assertNotIn(".age", (ROOT / "src/menu.c").read_text(encoding="utf-8").split("int video_preset_of")[1].split("void video_apply_preset")[0])

    def test_both_retail_cortanas_are_flagged_by_the_one_helper(self):
        # a10 / d40 cortana and b40 / c40 halo_enhanced: m->cortana (the flag jig_prepare reads) comes from is_cortana_model_name at both model loads
        self.assertEqual(LEVEL.count("is_cortana_model_name("), 4)   # the definition, load_slot, the BSP model load, cine_held_card_test
        self.assertIn("m->cortana = is_cortana_model_name(name);", LEVEL)
        self.assertIn("nm->cortana = is_cortana_model_name(tn);", LEVEL)   # the BSP model load (F142: nm is the slot, a hole or the end)


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "body_motion.h"
shz_xmtrx__t *shz_xmtrx_state_(void) { static shz_xmtrx__t state; return &state; }
typedef struct { uint8_t cortana; unsigned nodes; uint8_t soft_groups, soft_node[BODY_SOFT_GROUPS]; float soft_size; uint8_t soft_random; uint32_t tag; } model_t;
typedef struct { float pos[3], r[9], scale; int corpse; int actor; } placement_t;
#define GP_MAX_ACTORS 4
static struct { struct { uint32_t id; } actors[GP_MAX_ACTORS]; } gameplay;
typedef struct { float elem[12]; } anim_mat_t;
static uint32_t texanim_ms;
static float jig_viewer_scale = 1.0f;
static int chest_age = JIG_AGE_MAX;
static int jig_pending, body_pending, body_soft_pending;
static shz_vec3_t body_hip_ms[2], body_soft_ms[BODY_SOFT_GROUPS];
static float body_hair_ms, body_soft_pad;
static float jig_ms[2][3];
@NAMES@
@CORTANA@
#define JIG_POOL 4
@REST@
@POOL@
@STATE_OF@
@PREPARE@
static void place(placement_t *pl, float yaw, float slide) {   /* gallery_place: a turn about the vertical axis and a slide */
    memset(pl->r, 0, sizeof(pl->r));
    pl->r[0] = cosf(yaw); pl->r[1] = -sinf(yaw); pl->r[3] = sinf(yaw); pl->r[4] = cosf(yaw); pl->r[8] = 1.0f;
    pl->pos[0] = slide; pl->pos[1] = 0.0f; pl->pos[2] = -0.09f; pl->scale = 1.0f; pl->corpse = 0;
}
static float run(model_t *m, int turn, int slide) {   /* the viewer with no clip: the D-Pad turn (240 deg/s, 50 ms snap stop) or a slide and stop */
    placement_t pl;
    float yaw = 0.0f, x = 0.0f, peak = 0.0f;
    texanim_ms = 1000;
    memset(jig_pool, 0, sizeof(jig_pool));
    memset(&jig_budget, 0, sizeof(jig_budget));
    for (int i = 0; i < 180; i++) {
        const float t = i / 60.0f;
        float w = 0.0f, v = 0.0f;
        if (t >= 0.2f && t < 1.2f) { w = 4.18879f; v = 0.3f; }
        else if (t >= 1.2f && t < 1.25f) { w = 4.18879f * (1.25f - t) / 0.05f; v = 0.3f * (1.25f - t) / 0.05f; }
        if (turn) yaw += w / 60.0f;
        if (slide) x += v / 60.0f;
        place(&pl, yaw, x);
        texanim_ms += 16;
        const int key = 1; jig_schedule(&key,1);
        jig_prepare(m, &pl, 0, NULL, 0.0f);
        if (chest_age <= 0 && body_pending) return 1000.0f;
        if (jig_pending)
            for (int k = 0; k < 2; k++)
                for (int a = 0; a < 3; a++) if (fabsf(jig_ms[k][a]) > peak) peak = fabsf(jig_ms[k][a]);
    }
    return peak;
}
int main(void) {
    model_t m = { (uint8_t)is_cortana_model_name("characters\\cortana\\cortana"), 41, 0, { 0 }, 0.0f, 0, 0 };   /* the viewer's Cortana entry (build_gallery.py PACKAGES) */
    if (!m.cortana) { printf("not cortana\n"); return 1; }
    const float turn = run(&m, 1, 0), slide = run(&m, 0, 1);
    printf("turn peak %.1f%% slide peak %.1f%% of chest width\n", 100.0f * turn / JIG_CHEST_W, 100.0f * slide / JIG_CHEST_W);
    if (!(turn > 0.04f * JIG_CHEST_W) || !(slide > 0.08f * JIG_CHEST_W)) return 2;   /* the bind pose moves now (v1: 0) */
    chest_age = 0;
    if (run(&m, 1, 0) != 0.0f) return 3;   /* OFF: nothing */
    chest_age = 1;
    if (!(run(&m, 1, 0) < 0.5f * turn)) return 4;   /* AGE 1 is the calmer one */
    chest_age = JIG_AGE_MAX;
    jig_viewer_scale = JIG_VIEWER_SCALE;   /* DREAMCAST MAGIC: JIG_VIEWER_SCALE of the same AGE */
    const float viewer = run(&m, 1, 0);
    printf("viewer turn peak %.2f%% (game %.1f%%)\n", 100.0f * viewer / JIG_CHEST_W, 100.0f * turn / JIG_CHEST_W);
    if (!(viewer > 0.0f) || !(viewer < (JIG_VIEWER_SCALE + 0.01f) * turn) || !(viewer > (JIG_VIEWER_SCALE - 0.01f) * turn)) return 6;
    jig_viewer_scale = 1.0f;
    model_t chief = { 0, 41, 0, { 0 }, 0.0f, 0, 0 };
    if (run(&chief, 1, 0) != 0.0f) return 5;   /* only the models with the weights */
    printf("viewer_path: ok\n");
    return 0;
}
"""


class ViewerPath(unittest.TestCase):
    def test_turn_and_slide_move_the_spring_without_a_clip(self):
        """level.c's own jig_state_of / jig_prepare / is_cortana_model_name (copied out by name) under the viewer's bind pose (skin NULL): the D-Pad turn with a snap
        stop and a slide move the springs; OFF, NORMAL and another model behave."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        names = "\n".join(re.findall(r"#define CORTANA_(?:ENHANCED_)?MODEL_NAME [^\n]*", LEVEL))
        rest = re.search(r"#define JIG_REST [^\n]*", LEVEL).group(0)
        pool = re.search(r"typedef struct \{ jig_state_t st, hip;[^\n]*\nstatic jig_slot_t jig_pool\[JIG_POOL\];\nstatic body_budget_t jig_budget;", LEVEL).group(0)
        src = HARNESS
        for key, text in (("NAMES", names), ("CORTANA", function("is_cortana_model_name")), ("REST", rest), ("POOL", pool),
                          ("STATE_OF", "\n".join(function(f) for f in ("soft_pick_of","jig_state_of","jig_schedule","body_anchor","body_prepare","soft_prepare"))), ("PREPARE", function("jig_prepare"))):
            src = src.replace("@" + key + "@", text)
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / "viewer_path.c"
            c.write_text(src, encoding="utf-8")
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)],
                           check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("viewer_path: ok", out.stdout)


SPIN = r"""
int main(void) {   /* the viewer's D-Pad turn (gallery_spin_step: ramp to 240 deg/s, snap stop) at its 30 fps, bind pose: the AGE 99 peak after the stop */
    model_t m = { 1, 41 };
    placement_t pl;
    gallery_spin_t sp;
    memset(&sp, 0, sizeof(sp));
    float yaw = 0.0f, peak = 0.0f;
    const float dt = 1.0f / 30.0f;
    texanim_ms = 1000;
    for (int i = 0; i < 150; i++) {
        const float t = i * dt;
        yaw += gallery_spin_step(&sp, t > 0.2f && t < 2.6f ? 1 : 0, dt);
        memset(pl.r, 0, sizeof(pl.r));
        pl.r[0] = cosf(yaw); pl.r[1] = -sinf(yaw); pl.r[3] = sinf(yaw); pl.r[4] = cosf(yaw); pl.r[8] = 1.0f;
        pl.pos[0] = pl.pos[1] = 0.0f; pl.pos[2] = -0.09f; pl.scale = 1.0f; pl.corpse = 0;
        texanim_ms += 33;
        const int key = 1; jig_schedule(&key,1);
        jig_prepare(&m, &pl, 0, NULL, 0.0f);
        if (jig_pending && t > 2.6f)
            for (int k = 0; k < 2; k++) if (fabsf(jig_ms[k][1]) > peak) peak = fabsf(jig_ms[k][1]);
    }
    printf("D-Pad snap stop AGE 99 side %.1f%% of chest width\n", 100.0f * peak / JIG_CHEST_W);
    return peak > 0.04f * JIG_CHEST_W && peak <= JIG_L99 * JIG_CHEST_W * 1.001f ? 0 : 1;
}
"""


class ViewerSpin(unittest.TestCase):
    def test_dpad_snap_stop_moves_the_chest(self):
        """40's gallery_spin_step (copied out of gallery.h by name) turning the placement as gallery_place does, at the viewer's 30 fps: on HIGH the snap stop
        peaks above 4% of chest width on the side axis (the NORMAL amplitude, AGE 99), inside the soft limit."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        gallery = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        head = HARNESS[:HARNESS.index("static void place(")]
        for key, text in (("NAMES", "\n".join(re.findall(r"#define CORTANA_(?:ENHANCED_)?MODEL_NAME [^\n]*", LEVEL))), ("CORTANA", function("is_cortana_model_name")),
                          ("REST", re.search(r"#define JIG_REST [^\n]*", LEVEL).group(0)),
                          ("POOL", re.search(r"typedef struct \{ jig_state_t st, hip;[^\n]*\nstatic jig_slot_t jig_pool\[JIG_POOL\];\nstatic body_budget_t jig_budget;", LEVEL).group(0)),
                          ("STATE_OF", "\n".join(function(f) for f in ("soft_pick_of","jig_state_of","jig_schedule","body_anchor","body_prepare","soft_prepare"))), ("PREPARE", function("jig_prepare"))):
            head = head.replace("@" + key + "@", text)
        m = re.search(r"\n(?:static )?[^\n;]*\bgallery_spin_step\([^;{]*\)\s*\{", gallery)
        depth, i = 0, gallery.index("{", m.end() - 1)
        for j in range(i, len(gallery)):
            depth += {"{": 1, "}": -1}.get(gallery[j], 0)
            if depth == 0:
                break
        spin = ("\n".join(re.findall(r"#define GALLERY_SPIN_[A-Z]+ [^\n]*", gallery)) + "\n" + re.search(r"typedef struct \{[^}]*\} gallery_spin_t;", gallery).group(0) +
                "\n" + gallery[m.start():j + 1])
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / "spin.c"
            c.write_text(head + spin + SPIN, encoding="utf-8")
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)


class Docs(unittest.TestCase):
    def test_public_docs_leave_the_row_out(self):
        """Owner ruling 2026-10-24 (final): this setting and its motion stay out of README files and docs/CONTROLS.md; engineering docs may describe it; the menu keeps its row and its one-line note."""
        docs = sorted(p for p in ROOT.rglob("README*") if p.is_file() and p.suffix in ("", ".md", ".txt")
                      and not any(part in ("third_party", "export", "import", "assets_build", "build", "out", ".git") for part in p.relative_to(ROOT).parts))
        docs.append(ROOT / "docs" / "CONTROLS.md")
        for path in docs:
            text = path.read_text(encoding="utf-8")
            self.assertNotIn("| AGE (OBJECTS)", text, path.name)
            self.assertNotIn("Armour detail, AGE", text, path.name)
        draw_c = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")   # video_row_text moved from main.c to menu_draw.c
        self.assertIn('*label = "AGE";', draw_c)
        self.assertIn('*note = "The \\"Tomonobu Itagaki would be proud\\" option.";', draw_c)   # no text about what it does
        self.assertNotIn("CHEST MOTION", draw_c)


if __name__ == "__main__":
    unittest.main()
