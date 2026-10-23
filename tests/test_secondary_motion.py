"""CHEST MOTION: Cortana's chest spring (src/secondary_motion.h, level.c jig_prepare / part_vertices jig, tools/assets/jiggle_weights.py, the VIDEO OBJECTS row).
DEPARTURE, not OpenCE: the user's request 2026-10-22 ("Go full DOA2"), the lead approved a kill-switched spring on the Halo 2 Cortana only."""
import json
import re
import shutil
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
        # energy decays and stays bounded, a start and a turn push the right way, paused freezes, a cut / NaN / clock back reseed, scale and frame rate do not change it
        self.assertIn("secondary_motion_test: ok", build_and_run("secondary_motion_test.c", []))

    def test_the_look_is_named_constants_of_the_header_only(self):
        h = (ROOT / "src/secondary_motion.h").read_text(encoding="utf-8")
        for name in ("JIG_FREQ_HZ", "JIG_ZETA", "JIG_GAIN_MOVE", "JIG_GAIN_TURN", "JIG_CAP_X", "JIG_CAP_Y", "JIG_CAP_Z", "JIG_SPEED_MAX_H", "JIG_AXIS_GAIN_X"):
            self.assertRegex(h, rf"#define {name} [0-9.]+f", name)
        self.assertLessEqual(float(re.search(r"#define JIG_ZETA ([0-9.]+)f", h).group(1)), 0.2)   # springy: 3 to 5 visible bounces
        caps = [float(re.search(rf"#define JIG_CAP_{a} ([0-9.]+)f", h).group(1)) for a in "XYZ"]
        self.assertTrue(all(0.04 <= c <= 0.05 for c in caps), caps)   # 4 to 5 percent of her height (the lead's ruling)
        self.assertIn("#define CORTANA_JIGGLE 1", h)
        self.assertIn("shz_vec3_cross", h)   # SH4ZAM first; the spring itself is scalar (SH4ZAM has no spring)
        # no constant of the look is repeated outside the header
        level = LEVEL
        for name in ("JIG_FREQ_HZ", "JIG_ZETA", "JIG_GAIN_MOVE", "JIG_GAIN_TURN"):
            self.assertNotIn(f"#define {name}", level)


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
            self.assertEqual(len(before[CORTANA]), len(after[CORTANA]))   # no size change: floors and RAM are what they were
            a, b = before[CORTANA], after[CORTANA]
            vertices = cu.struct.unpack_from("<9I", a, 36)[7]
            self.assertTrue(all((i - vertices) % 24 == 15 for i in range(len(a)) if a[i] != b[i]), "only vertex pad bytes differ")
            self.assertTrue(self.pads(after[CORTANA]).any())
            info = next(m for m in json.loads((tmp / "models.json").read_text()) if m["tag"] == CORTANA)
            self.assertEqual([j["vertices"] > 0 for j in info["jiggle"]], [True, True, True])
            again = (tmp / "models.pak").read_bytes()
            apm.apply(tmp)
            self.assertEqual((tmp / "models.pak").read_bytes(), again)   # applying again changes nothing


class RuntimeWiring(unittest.TestCase):
    def test_prepare_only_for_cortana_and_only_with_a_pose_and_the_option(self):
        body = function("jig_prepare")
        self.assertIn("if (!m->cortana || !skin || m->nodes <= JIG_CHEST_NODE) return;", body)   # every other model: nothing, no state
        self.assertIn("if (!chest_motion) { jig_reset(st); return; }", body)                    # OFF clears the spring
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

    def test_only_the_flat_skinned_loop_moves_vertices(self):
        part = function("draw_part")
        self.assertIn("if (c->jig_on) part_vertices(m, src, vertex_count, 1, PV_FLAT, fr, fg, fb, 0, 0, 1);", part)
        calls = re.findall(r"part_vertices\(m, src, vertex_count, [01], PV_[A-Z_]+, [^;]*\);", part)
        self.assertEqual(len(calls), 11)
        self.assertEqual([c for c in calls if c.rstrip(");").endswith(", 1")], [c for c in calls if "PV_FLAT, fr, fg, fb, 0, 0, 1" in c])   # the one variant
        pv = re.search(r"static inline __attribute__\(\(always_inline\)\) void part_vertices\(.*?\n}\n", LEVEL, re.S).group(0)
        self.assertIn("const int jig) {", pv)
        self.assertIn("if (jig && vb[15]) p = shz_vec3_add(p, shz_vec3_scale(jigv, (float)vb[15]));", pv)
        self.assertEqual(pv.count("jigv"), 2)   # declared once, used once

    def test_pose_cull_grows_the_spheres_by_the_cap(self):
        cull = function("pose_cull_setup")
        self.assertIn("draw_ctx.jig_on", cull)
        self.assertIn("m->node_r[i] + draw_ctx.jig_pad", cull)

    def test_the_option_default_on_and_reaches_the_runtime(self):
        self.assertIn("static int chest_motion = 1;", LEVEL)
        self.assertIn("chest_motion = video ? video->chest_motion != 0 : 1;", function("video_apply_options"))
        self.assertIn("jig_prepare(m, pl, 0, gallery_posed ? gallery_skin : NULL);", function("gallery_model_pass"))   # the viewer feeds the spring the posed skin of the clip it plays (slice 1d: the animations, TURN MODEL); the bind pose has none (NULL), so nothing moves her
        self.assertIn("jig_prepare(m, pl, placement_order[k].i, posed ? skin : NULL);", function("draw_models"))
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("VROW_CHEST_MOTION", menu_h)
        gallery_h = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        self.assertIn("v.chest_motion = 1;", gallery_h)
        # not a QUALITY knob: no preset field
        self.assertNotIn("chest_motion", re.search(r"typedef struct \{ int res_index.*?video_preset_t;", menu_h, re.S).group(0))
        self.assertNotIn("chest_motion", (ROOT / "src/menu.c").read_text(encoding="utf-8").split("int video_preset_of")[1].split("void video_apply_preset")[0])

    def test_both_retail_cortanas_are_flagged_by_the_one_helper(self):
        # a10 / d40 cortana and b40 / c40 halo_enhanced: m->cortana (the flag jig_prepare reads) comes from is_cortana_model_name at both model loads
        self.assertEqual(LEVEL.count("is_cortana_model_name("), 4)   # the definition, load_slot, the BSP model load, cine_held_card_test
        self.assertIn("m->cortana = is_cortana_model_name(name);", LEVEL)
        self.assertIn("models[model_count].cortana = is_cortana_model_name(tn);", LEVEL)


class Docs(unittest.TestCase):
    def test_player_docs_say_what_the_row_does(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs" / "CONTROLS.md").read_text(encoding="utf-8")
        for text in (readme, controls):
            self.assertIn("CHEST MOTION", text)
        row = next(line for line in readme.splitlines() if line.startswith("| Chest motion (OBJECTS)"))
        self.assertIn("Cortana", row)
        self.assertIn("never reads CUSTOM", row)
        self.assertIn("| OBJECTS | Object detail, Object lighting, Object shadows, Armour detail, Chest motion |", readme)
        self.assertIn("| OBJECTS | Object detail, Object lighting, Object shadows, Armour detail, Chest motion |", controls)
        draw_c = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")   # video_row_text moved from main.c to menu_draw.c
        self.assertIn('*label = "CHEST MOTION"', draw_c)
        self.assertIn("HALOCFG is version 32", controls)


if __name__ == "__main__":
    unittest.main()
