"""convert_bsp.orient_groups / wind_bsp: one-sided chunks are wound by their shared edges across the whole BSP.

orient() decides each triangle alone from its corners' normals, so a triangle whose corners carry a neighbour's normal keeps the
source winding while its neighbours flip: the shared edges run both ways and the runtime's back-face cull drops the triangle from
the side the surface is seen (b30b: 327 such edges in the compiled data, 0 in the source). orient_groups must leave no such edge,
keep the surface's majority direction, keep the two-sided chunks on orient(), and double weak triangles as orient() does.
Synthetic meshes only (no map data).
"""
from pathlib import Path
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
import convert_bsp as cb  # noqa: E402

UP = np.array([0.0, 1.0, 0.0])


def floor(n, x0=0.0):
    """n x 2 quads of a flat floor at y=0 (normal +y), x from x0 to x0+n, z 0..1; every triangle wound anti-normal (-y), as a
    Halo surface is wound here. Returns (pos, idx, nrm) with one vertex per corner point and vertex normals +y."""
    xs = np.arange(n + 1, dtype=np.float32) + x0
    pos = np.array([(x, 0.0, z) for z in (0.0, 1.0) for x in xs], np.float32)
    idx = []
    for i in range(n):
        a, b, c, d = i, i + 1, i + n + 2, i + n + 1
        idx += [(a, b, c), (a, c, d)]
    idx = np.array(idx, np.int64)
    # wind every triangle so (b-a)x(c-a) points along -y
    for t in range(len(idx)):
        p = pos[idx[t]].astype(np.float64)
        if np.cross(p[1] - p[0], p[2] - p[0]) @ UP > 0:
            idx[t] = idx[t][[0, 2, 1]]
    nrm = np.tile(UP.astype(np.float32), (len(pos), 1))
    return pos, idx, nrm


def give_corner_normals(pos, idx, nrm, t, normal):
    """Give triangle t its own copies of its three corners carrying `normal` (a neighbour's normal bleeding in)."""
    pos = np.vstack([pos, pos[idx[t]]])
    nrm = np.vstack([nrm, np.tile(np.asarray(normal, np.float32), (3, 1))])
    idx = idx.copy()
    idx[t] = np.arange(len(pos) - 3, len(pos))
    return pos, idx, nrm


def inconsistent_edges(pairs):
    """pairs: [(pos, idx)] over the same welded world. Counts 2-face edges whose two triangles run the same way."""
    edges = {}
    for pos, idx in pairs:
        for tri in idx:
            p = [tuple(np.round(pos[k].astype(np.float64), 4)) for k in tri]
            for u, v in ((p[0], p[1]), (p[1], p[2]), (p[2], p[0])):
                key = (min(u, v), max(u, v))
                edges.setdefault(key, []).append((u, v))
    bad = 0
    for key, dirs in edges.items():
        if len(dirs) == 2 and dirs[0] == dirs[1]:
            bad += 1
    return bad


def normals_of(pos, idx):
    p = pos[idx].astype(np.float64)
    return np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])


class OrientGroupsTests(unittest.TestCase):
    def test_per_triangle_orient_leaves_a_fold(self):
        """The bug: orient() alone keeps the bad triangle's source winding while its neighbours flip."""
        pos, idx, nrm = floor(4)
        pos, idx, nrm = give_corner_normals(pos, idx, nrm, 2, -UP)
        out, _, _, _ = cb.orient(pos, idx, nrm, True)
        self.assertGreater(inconsistent_edges([(pos, out)]), 0)

    def test_orient_groups_leaves_no_fold_and_keeps_the_majority_side(self):
        pos, idx, nrm = floor(4)
        pos, idx, nrm = give_corner_normals(pos, idx, nrm, 2, -UP)
        (out, agree, flipped, weak), = cb.orient_groups([(pos, idx, nrm, True)])
        self.assertEqual(inconsistent_edges([(pos, out)]), 0)
        self.assertTrue((normals_of(pos, out) @ UP > 0).all())   # every triangle now faces the majority side (+y)
        self.assertEqual(weak, 0)
        self.assertEqual(agree + flipped, len(idx))

    def test_two_groups_sharing_an_edge_agree(self):
        """Two materials (chunks) meet along an edge: the bad triangle in the first must agree with the second across it."""
        pos, idx, nrm = floor(4)
        pos, idx, nrm = give_corner_normals(pos, idx, nrm, 1, -UP)   # bad triangle in the first group (quads 0 and 1)
        (oa, _, _, _), (ob, _, _, _) = cb.orient_groups([(pos, idx[:4], nrm, True), (pos, idx[4:], nrm, True)])
        self.assertEqual(inconsistent_edges([(pos, oa), (pos, ob)]), 0)
        self.assertTrue((normals_of(pos, oa) @ UP > 0).all())
        self.assertTrue((normals_of(pos, ob) @ UP > 0).all())

    def test_two_sided_group_keeps_orient(self):
        pos, idx, nrm = floor(4)
        pos, idx, nrm = give_corner_normals(pos, idx, nrm, 2, -UP)
        (out, agree, flipped, weak), = cb.orient_groups([(pos, idx, nrm, False)])
        ref = cb.orient(pos, idx, nrm, False)
        np.testing.assert_array_equal(out, ref[0])
        self.assertEqual((agree, flipped, weak), ref[1:])

    def test_weak_triangle_is_doubled_as_orient_does(self):
        """Corner normals perpendicular to the face: the triangle is weak and both windings are drawn (one copy added)."""
        pos, idx, nrm = floor(4)
        pos, idx, nrm = give_corner_normals(pos, idx, nrm, 3, (1.0, 0.0, 0.0))
        (out, agree, flipped, weak), = cb.orient_groups([(pos, idx, nrm, True)])
        self.assertEqual(weak, 1)
        self.assertEqual(len(out), len(idx) + 1)

    def test_wind_bsp_compacts_and_winds_each_chunk(self):
        pos, idx, nrm = floor(4)
        pos, idx, nrm = give_corner_normals(pos, idx, nrm, 2, -UP)
        v = np.zeros((len(pos), 10), np.float32)
        v[:, :3] = pos
        mats = [{"two_sided": False, "wind": [0, 0, 0]}]
        prep = [(0, {0: ("ss", v, idx, v, nrm)})]
        wound = cb.wind_bsp(prep, mats)
        ss, vv, widx, vn = wound[0][0]
        self.assertEqual(ss, "ss")
        self.assertEqual(inconsistent_edges([(vv[:, :3], widx)]), 0)
        self.assertEqual(sum(mats[0]["wind"][:2]), len(idx))

    def test_source_fold_does_not_flip_a_confident_floor(self):
        """d20_hangar regression: a small floor triangle (+y, confident) shares a same-direction (source fold) edge with a larger
        sheet (-y, confident). Walking across that edge let the sheet's area vote flip the floor against its own normals (the
        collision oracle put the flipped floor on the solid side). Edges the source winds as a fold are not crossed: both keep
        their orient() verdict. Synthetic, no map data."""
        pos = np.array([(0, 0, 0), (0, 0, 1), (1, 0, 1),     # floor triangle: winding +y, corner normals +y
                        (0, 0, 1), (1, 0, 1), (1, 0, 9)],    # sheet: winding -y, corner normals -y, edge 0->1 = the floor's 1->2
                       np.float32)
        idx = np.array([[0, 1, 2], [3, 4, 5]], np.int64)
        nrm = np.array([(0, 1, 0)] * 3 + [(0, -1, 0)] * 3, np.float32)
        ref = cb.orient(pos, idx, nrm, True)[0]
        (out, agree, flipped, weak), = cb.orient_groups([(pos, idx, nrm, True)])
        np.testing.assert_array_equal(out, ref)
        self.assertEqual((agree, flipped, weak), (2, 0, 0))


if __name__ == "__main__":
    unittest.main()
