"""convert_bsp.subdivide_long_edges: swat water triangles (b30's ocean has edges to 918 wu) are cut to a longest edge, midpoint vertices
interpolate every attribute, and a shared edge splits identically in every chunk (no T-junction crack)."""
from pathlib import Path
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
import convert_bsp as cb  # noqa: E402

LIMIT = 64.0


def sea():
    """Two big triangles of one 800 x 600 wu quad; rows x y z u v lu lv r g b, uv = position / 100, alpha-ish colour = x."""
    p = np.array([(0, 0, 5), (800, 0, 5), (800, 600, 5), (0, 600, 5)], np.float32)
    v = np.zeros((4, 10), np.float32)
    v[:, :3] = p
    v[:, 3] = p[:, 0] / 100.0
    v[:, 4] = p[:, 1] / 100.0
    v[:, 7] = p[:, 0] / 800.0
    n = np.tile(np.array([0, 0, 1], np.float32), (4, 1))
    return v, np.array([(0, 1, 2), (0, 2, 3)], np.int64), n


def longest(v, idx):
    p = v[:, :3][idx]
    return max(np.linalg.norm(p[:, a] - p[:, b], axis=1).max() for a, b in ((0, 1), (1, 2), (2, 0)))


def area(v, idx):
    p = v[:, :3][idx]
    return float(np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum() / 2)


class WaterSubdivideTests(unittest.TestCase):
    def test_no_edge_over_the_limit_and_area_kept(self):
        v, idx, n = sea()
        v2, idx2, n2 = cb.subdivide_long_edges(v, idx, n, LIMIT)
        self.assertLessEqual(longest(v2, idx2), LIMIT * 1.0001)
        self.assertAlmostEqual(area(v2, idx2), 800 * 600, delta=1.0)
        self.assertEqual(len(v2), len(n2))

    def test_attributes_interpolate(self):
        v, idx, n = sea()
        v2, idx2, n2 = cb.subdivide_long_edges(v, idx, n, LIMIT)
        np.testing.assert_allclose(v2[:, 3], v2[:, 0] / 100.0, atol=1e-4)   # uv stays the plane's mapping
        np.testing.assert_allclose(v2[:, 4], v2[:, 1] / 100.0, atol=1e-4)
        np.testing.assert_allclose(v2[:, 7], v2[:, 0] / 800.0, atol=1e-5)   # per vertex colour / alpha
        np.testing.assert_allclose(np.linalg.norm(n2, axis=1), 1.0, atol=1e-4)

    def test_short_triangles_untouched(self):
        v, idx, n = sea()
        v[:, :3] *= 0.05
        v2, idx2, n2 = cb.subdivide_long_edges(v, idx, n, LIMIT)
        self.assertEqual(len(v2), 4)
        self.assertEqual(idx2.tolist(), idx.tolist())

    def test_shared_edge_splits_the_same_in_separate_chunks(self):
        """The two triangles sit in different chunks (called apart): the points they put on the shared diagonal must agree."""
        v, idx, n = sea()
        pts = []
        for tri in idx:
            used, inv = np.unique(tri, return_inverse=True)
            v2, idx2, _ = cb.subdivide_long_edges(v[used], inv.reshape(-1, 3), n[used], LIMIT)
            on = [tuple(np.round(r[:3], 3)) for r in v2 if abs(r[1] - r[0] * 0.75) < 1e-3]   # the diagonal 0 -> 2
            pts.append(sorted(on))
        self.assertEqual(pts[0], pts[1])
        self.assertGreater(len(pts[0]), 2)

    def test_is_water_reads_the_low_flag_byte(self):
        water = {"env": (0, 0, 0, 0, 0, 0, 0, 0, 0, cb.WATER_FLAG | 200 << 8 | 90 << 16)}
        flow = {"env": (0, 0, 0, 0, 0, 0, 0, 0, 0, cb.FLOW_ROW)}
        glass = {"env": (0, 0, 0, 0, 0, 0, 0, 0, 0, cb.GLASS_ROW | 1)}
        self.assertTrue(cb.is_water(water))
        self.assertFalse(cb.is_water(flow))
        self.assertFalse(cb.is_water(glass))


if __name__ == "__main__":
    unittest.main()
