"""tools/assets/h2_chief_hands.py and h2_chief.play_tiers: the Halo 2 Chief's gripped hands and the geometry of playing as him (her review 2026-10-24).
Synthetic parts always run; the parts on real data skip without the user's Halo 2 maps (as test_h2_chief)."""
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2_chief as hc  # noqa: E402
import h2_chief_hands as hh  # noqa: E402
import h2map  # noqa: E402

HAVE_MAPS = all(h2map.find_map(n) for n in hc.NEEDED)


def stretch(P0, P1, T):
    """Per triangle the worst edge length ratio (longer or shorter), posed against bind."""
    out = []
    for t in T:
        r = [np.linalg.norm(P1[t[i]] - P1[t[(i + 1) % 3]]) / max(np.linalg.norm(P0[t[i]] - P0[t[(i + 1) % 3]]), 1e-9) for i in range(3)]
        out.append(max(max(r), 1.0 / max(min(r), 1e-9)))
    return np.array(out)


class Synthetic(unittest.TestCase):
    def test_axis_slerp_scales_the_angle(self):
        R = hc.quat_matrix((0.0, 0.0, np.sin(0.5), np.cos(0.5)))   # 1 radian about z
        half = hh.axis_slerp(R, 0.5)
        self.assertAlmostEqual(float(np.arccos((np.trace(half) - 1) / 2)), 0.5, places=6)
        self.assertTrue(np.allclose(hh.axis_slerp(R, 0.0), np.eye(3)))
        self.assertTrue(np.allclose(hh.axis_slerp(np.eye(3), 0.7), np.eye(3)))

    def test_align_takes_a_onto_b(self):
        a = np.array([1.0, 0, 0]); b = np.array([0.6, 0.8, 0])
        self.assertTrue(np.allclose(hh.align(a, b) @ a, b))
        self.assertTrue(np.allclose(hh.align(a, a), np.eye(3)))

    def test_transplant_swaps_only_whole_hand_triangles(self):
        names = ["pelvis", "l_hand", "r_hand"] + ["%s%s" % (s, f) for s in "lr" for f in hh.FINGERS]

        def level(n_hand, z):
            P = np.array([[0, 0, z], [1, 0, z], [0, 1, z], [1, 1, z]] + [[2 + i, 0, z] for i in range(n_hand)], float)
            B = np.zeros((len(P), 3), int); W = np.zeros((len(P), 3)); W[:, 0] = 1
            B[4:, 0] = 1                                                        # the hand vertices: l_hand
            B[1, 0] = 1; W[1, 0] = 0.4; W[1, 1] = 0.6                          # a wrist vertex: half hand
            T = [[0, 1, 2], [1, 3, 2]] + [[1, 4 + i, 4 + (i + 1) % n_hand] for i in range(n_hand)] + [[4, 5, 6]]
            return dict(positions=P, normals=np.tile([0, 0, 1.0], (len(P), 1)), uvs=np.zeros((len(P), 2)), bones=B, weights=W,
                        triangles=np.array(T), materials=np.zeros(len(T), int))
        dst, src = level(3, 0.0), level(5, 1.0)
        out = hh.transplant_hands(dst, src, names)
        self.assertEqual(len(out["triangles"]), 2 + 3 + 1)   # dst keeps its body and wrist triangles, the src hand's one all-hand triangle comes in
        self.assertTrue((out["triangles"] < len(out["positions"])).all())
        self.assertEqual(len(out["positions"]), len(dst["positions"]) + 3)


class Cuts(unittest.TestCase):
    def test_her_blender_geometry(self):
        cuts = hc.load_cuts()
        bal, back = cuts["balanced"], cuts["visor_backing"]
        self.assertEqual(len(bal["triangles"]), 1500)
        self.assertEqual(bal["materials"].count(2), 66)           # the visor whole
        self.assertEqual(len(back["triangles"]), 27)              # the backing after the 25 degree dissolve
        for c in (bal, back):
            self.assertEqual(len(c["uvs"]), len(c["triangles"]))
            self.assertEqual(len(c["normals"]), len(c["triangles"]))
            self.assertLess(max(max(t) for t in c["triangles"]), len(c["positions"]))


@unittest.skipUnless(HAVE_MAPS, "needs single_player_shared.map and mainmenu.map from the user's Halo 2 disc")
class Real(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mp = hc.open_maps()
        cls.poses = hc.load_poses()
        cls.chief = hc.model_levels(cls.mp, hc.CHIEF)
        cls.names = [n["name"] for n in cls.chief["nodes"]]
        cls.W = hc.bind_worlds(cls.chief["nodes"])
        cls.A = hc.pose_frames(next(p for p in cls.poses["poses"] if p["name"] == hc.GRIP_POSE))
        cls.tiers = hc.play_tiers(cls.mp, cls.poses)

    def finger_ids(self):
        return [self.names.index(s + f) for s in "lr" for f in hh.FINGERS]

    def test_the_pinky_no_longer_tears(self):
        """Her report: the pinky mangled on every tier. Halo's own chain posed (the old way) stretched finger triangles up to 8.3x; the bake stays under 2.3x."""
        for level in (self.chief["levels"][-1], self.chief["levels"][hc.MEDIUM_CHIEF]):
            g = hh.grip(level, self.names, self.W, self.A)
            fing = np.isin(level["bones"], self.finger_ids()) & (level["weights"] > 0.05)
            T = [t for t in level["triangles"] if fing[t].any()]
            s = stretch(level["positions"], g["positions"], T)
            self.assertLess(s.max(), 2.3)
            self.assertFalse(np.isin(g["bones"], self.finger_ids()).any())   # every finger bone folded into its hand
            self.assertTrue(np.allclose(np.linalg.norm(g["normals"], axis=1), 1.0, atol=1e-5))

    def test_tier_triangles(self):
        self.assertEqual({k: len(v["triangles"]) for k, v in self.tiers.items()}, dict(performance=819, balanced=1680, fidelity=2124, far=378))
        perf = self.tiers["performance"]
        self.assertEqual(int((perf["materials"] == 2).sum()), 66)                    # the top level's visor on the low
        self.assertEqual(int((perf["materials"] == hc.BACKING_MATERIAL).sum()), 27)  # and its black backing
        for v in self.tiers.values():
            self.assertFalse(np.isin(v["bones"], self.finger_ids()).any())
            self.assertFalse((v["materials"] == hc.EMBLEM_MATERIAL).any())
            self.assertTrue((v["triangles"] < len(v["positions"])).all())

    def test_a30_seated_gate(self):
        """test_vehicle_draw's own sum with the H2 rider (models.json "triangles" = near low + far): Warthog 588 + 819 + 378 + 2 x 588 <= 3000."""
        self.assertLessEqual(588 + len(self.tiers["performance"]["triangles"]) + len(self.tiers["far"]["triangles"]) + 2 * 588, 3000)

    def test_viewer_geometries_are_gripped(self):
        items = hc.build_items(self.mp, self.poses)
        self.assertEqual(items[0][0]["label"], "MASTER CHIEF (HALO 2)")


if __name__ == "__main__":
    unittest.main()
