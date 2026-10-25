"""OUTPOST female Mark VI (Halo: DCE DEPARTURE, not OpenCE; docs/plans/OUTPOST.md 3.7, Question F): tools/assets/outpost_mark_vi_f.py. feminize reshapes the Halo 2 armour's low tier on the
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
        self.assertLessEqual(stats["triangles"], 900)


class Wiring(unittest.TestCase):
    def test_body_row_is_hooked_into_the_row_builder(self):
        text = (ROOT / "tools/assets/outpost_bodies.py").read_text(encoding="utf-8")
        self.assertIn('("SPARTAN F MARK VI", "mark_vi_f", None)', text)
        self.assertIn("outpost_mark_vi_f.build_item(src, body)", text)


if __name__ == "__main__":
    unittest.main()
