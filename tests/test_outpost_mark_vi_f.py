"""OUTPOST female Mark VI (Halo: DCE DEPARTURE, not OpenCE; docs/archive/outpost/OUTPOST.md 3.7, Question F): tools/assets/outpost_mark_vi_f.py. feminize reshapes the Halo 2 armour's low tier on the
Chief's rig (waist in, hips and rear out, limbs slimmer, head and hands left alone); the row builder keeps the male's visor as its own part with the baked 4x / 16x alternatives
(needs her Halo 2 disc maps and the staged assets: skipped without them)."""
import os
import struct
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import outpost_bodies as ob  # noqa: E402
import outpost_mark_vi_f as mf  # noqa: E402


def skeleton():
    """A cyborg-shaped bind: x forward, y left, z up; the real node names and parents, world positions of a standing body."""
    pos = {"bip01 pelvis": (0, 0, 0.33), "bip01 spine": (0, 0, 0.36), "bip01 spine1": (0, 0, 0.45), "bip01 l thigh": (0, 0.05, 0.33), "bip01 r thigh": (0, -0.05, 0.33),
           "bip01 l calf": (0, 0.05, 0.18), "bip01 r calf": (0, -0.05, 0.18), "bip01 l foot": (0, 0.05, 0.03), "bip01 r foot": (0, -0.05, 0.03), "bip01 neck": (0, 0, 0.62),
           "bip01 head": (0, 0, 0.64), "bip01 l clavicle": (0, 0.03, 0.58), "bip01 r clavicle": (0, -0.03, 0.58), "bip01 l upperarm": (0, 0.1, 0.58), "bip01 r upperarm": (0, -0.1, 0.58),
           "bip01 l forearm": (0, 0.12, 0.45), "bip01 r forearm": (0, -0.12, 0.45), "bip01 l hand": (0, 0.12, 0.34), "bip01 r hand": (0, -0.12, 0.34)}
    W = np.array([np.block([[np.eye(3), np.array(pos[n])[:, None]], [np.zeros((1, 3)), np.ones((1, 1))]]) for n in ob.CYB_NAMES])
    return W


class Feminize(unittest.TestCase):
    def setUp(self):
        self.W = skeleton()
        self.names = ob.CYB_NAMES

    def run_one(self, bone, points):
        P = np.array(points, float)
        B = np.full((len(P), 3), self.names.index(bone), int)
        Wt = np.zeros((len(P), 3))
        Wt[:, 0] = 1.0
        return P, mf.feminize(P, B, Wt, self.W, ob.CYB_PARENTS, self.names, ob.SPARTAN_V4)

    def test_the_waist_narrows_and_the_chest_goes_forward(self):
        P, Q = self.run_one("bip01 spine", [(0.0, 0.10, 0.455), (0.05, 0.0, 0.56)])
        self.assertLess(abs(Q[0, 1]), abs(P[0, 1]) * 0.9)   # waist height: narrower
        self.assertGreater(Q[1, 0], P[1, 0])                # chest plate: forward

    def test_the_hips_widen_and_the_rear_goes_back(self):
        P, Q = self.run_one("bip01 pelvis", [(0.0, 0.10, 0.33), (-0.06, 0.0, 0.31)])
        self.assertGreater(abs(Q[0, 1]), abs(P[0, 1]))      # wider at the hip line
        self.assertLess(Q[1, 0], P[1, 0])                   # the rear pushed back

    def test_the_head_and_hands_are_left_alone(self):
        for bone, pt in (("bip01 head", (0.02, 0.0, 0.66)), ("bip01 neck", (0.0, 0.02, 0.62))):
            P, Q = self.run_one(bone, [pt])
            np.testing.assert_allclose(Q, P, atol=1e-9)

    def test_limbs_slim_about_their_bone(self):
        P, Q = self.run_one("bip01 l thigh", [(0.03, 0.05, 0.20), (-0.03, 0.05, 0.20)])
        self.assertLess(abs(Q[0, 0]), abs(P[0, 0]))
        self.assertAlmostEqual(Q[0, 1], P[0, 1], places=3)  # along the bone line (y) hardly moves

    def test_unassigned_weight_stays_put(self):
        P = np.array([[0.0, 0.1, 0.4]])
        Q = mf.feminize(P, np.zeros((1, 3), int), np.zeros((1, 3)), self.W, ob.CYB_PARENTS, self.names, ob.SPARTAN_V4)
        np.testing.assert_allclose(Q, P)

    def test_her_approved_numbers(self):
        self.assertEqual(mf.TUNE, dict(limb=1.5, torso=1.35, chest=1.6, hip_w=0.12, butt=0.022))
        self.assertEqual(mf.ROW, 7)
        self.assertEqual(ob.BODIES[mf.ROW][0], "SPARTAN F MARK VI")


class Colour(unittest.TestCase):
    """Her request 2026-10-25: darker, a little more foresty green; the key light's bump relief baked in; the player's swatch as copy rows of the same map set."""

    def test_swatches_are_the_headers(self):
        import re
        h = (ROOT / "src/outpost_bodies.h").read_text(encoding="utf-8")
        m = re.search(r"ob_player_swatch\[OB_PLAYER_SWATCHES\] = \{ ([0-9, ]+) \}", h)
        self.assertEqual(tuple(int(x) for x in m.group(1).split(",")), mf.PLAYER_SWATCH)
        import convert_bitmaps as cbm
        for idx in mf.PLAYER_SWATCH:   # never the companions' blue, red or white
            self.assertNotIn(cbm.RECRUIT_ARGB[idx], (0xff4f8cff, 0xffe05050, 0xfff0f0f0))
        self.assertEqual(cbm.RECRUIT_ROW0, 30)

    def test_the_default_is_darker_and_greener_than_the_olive(self):
        import h2_chief as hc
        lum = lambda c: float(0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2])
        self.assertLess(lum(mf.FOREST), lum(hc.OLIVE))
        self.assertGreater(mf.FOREST[1] - mf.FOREST[0], hc.OLIVE[1] - hc.OLIVE[0])   # green over red by more than the olive

    def test_swatch_colours_stay_armour(self):
        for argb in (0xff2a2a2a, 0xffd8c040, 0xff7a4aa8):
            p, s = mf.swatch_colours(argb)
            self.assertTrue((p > 0.1).all() and (p < 0.7).all())   # lifted off black, scaled under the x1.5 gain
            self.assertTrue((s < p).all())                         # the secondary is darker
        light, dark = mf.swatch_colours(0xffe0e0e0)[0], mf.swatch_colours(0xff303030)[0]
        self.assertTrue((light > dark).all())

    def test_the_relief_map(self):
        self.assertTrue(mf.RELIEF.exists())
        g = mf.relief_gain(512)
        self.assertEqual(g.shape, (512, 512))
        self.assertGreater(float(g.min()), 0.4)
        self.assertLess(float(g.max()), 1.6)
        self.assertLess(float(g.mean()), 1.0)      # a relief mostly darkens (her split gains: 1.25 dark, 0.5 light)
        self.assertGreater(float(g.mean()), 0.85)
        self.assertEqual(mf.relief_gain(256).shape, (256, 256))

    def test_shader_flag(self):
        import convert_models as cm
        blob = bytearray(256)
        struct.pack_into("<9I", blob, 36, 96, 96, 96, 96, 128, 160, 160, 160, 160)   # shaders at 128
        out = mf.mark_shader_flags(bytes(blob))
        self.assertEqual(struct.unpack_from("<I", out, 128 + 12)[0], cm.SHADER_CC_MAP)
        self.assertEqual(struct.unpack_from("<I", out, 128 + 16 + 12)[0], 0)   # the visor's shader is untouched

    def test_the_male_row_gets_the_same_look_and_copies(self):
        text = (ROOT / "tools/assets/h2_chief.py").read_text(encoding="utf-8")
        self.assertIn("mk6.armour_diffuse(mp, None, None, visor_uvs)", text)
        self.assertIn("mk6.mark_shader_flags(model.blob(geoms,", text)
        self.assertIn("copies=mk6.swatch_copies(mp, ID_DIFFUSE, visor_uvs, ALT_SIDE)", text)


class Row(unittest.TestCase):
    def test_visor_is_its_own_part_with_baked_alternatives(self):
        try:
            src = ob.Sources()
            _entry, _m, _t, blob, stats, maps, _ = mf.build_item(src)
        except (SystemExit, Exception) as e:   # no disc maps / no staged assets here
            self.skipTest(f"needs the Halo 2 maps and assets_build: {str(e)[:60]}")
        h = struct.unpack_from("<8H", blob, 4)
        shaders, parts = h[4], h[6]
        offs = struct.unpack_from("<9I", blob, 36)
        recs = [struct.unpack_from("<hHIIII3fHH", blob, offs[6] + k * 40) for k in range(parts)]
        self.assertEqual(shaders, 3)                         # armour, visor, backing
        self.assertEqual(parts, 5)                           # + the visor's 4x and 16x
        visor = [r for r in recs if r[-2] or r[-1]]
        self.assertEqual(len(visor), 1)
        self.assertEqual(visor[0][0], 1)                     # the visor shader, not the armour's
        self.assertEqual(stats["triangles"], 819)
        self.assertEqual(sorted(r for _, r in stats["copies"]), sorted(30 + i for i in mf.PLAYER_SWATCH))   # the 8 swatches as copy rows
        self.assertEqual(struct.unpack_from("<I", blob, struct.unpack_from("<9I", blob, 36)[4] + 12)[0], 16)   # the armour shader carries copies (SHADER_CC_MAP)
        self.assertLessEqual(stats["triangles"], 900)


class Wiring(unittest.TestCase):
    def test_body_row_is_hooked_into_the_row_builder(self):
        text = (ROOT / "tools/assets/outpost_bodies.py").read_text(encoding="utf-8")
        self.assertIn('("SPARTAN F MARK VI", "mark_vi_f", None)', text)
        self.assertIn("outpost_mark_vi_f.build_item(src, body)", text)


if __name__ == "__main__":
    unittest.main()
