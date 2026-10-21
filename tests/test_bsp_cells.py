"""convert_bsp.cell_partition: one chunk per sbsp subcluster cell (OpenCE structure_visibility_traverse_subclusters culls
each subcluster's world_bounds against the rendered cluster's frustum), small cells merged into their neighbour."""
from pathlib import Path
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
import convert_bsp as cb  # noqa: E402


def grid(x0, x1, n):
    """n x n quads over [x0,x1] x [0,1] at z=0 -> (pos, idx)."""
    xs = np.linspace(x0, x1, n + 1)
    ys = np.linspace(0, 1, n + 1)
    pos = np.array([(x, y, 0.0) for y in ys for x in xs], np.float32)
    idx = []
    for j in range(n):
        for i in range(n):
            a = j * (n + 1) + i
            idx += [(a, a + 1, a + n + 2), (a, a + n + 2, a + n + 1)]
    return pos, np.array(idx, np.int64)


class CellPartitionTests(unittest.TestCase):
    def test_subcluster_bounds(self):
        cl = {"subclusters": [{"world bounds x": (0.0, 2.0), "world bounds y": (1.0, -1.0), "world bounds z": (0.5, 0.5)}]}
        b = cb.subcluster_bounds(cl)
        self.assertEqual(b.shape, (1, 6))
        np.testing.assert_allclose(b[0], [0, -1, 0.5, 2, 1, 0.5])

    def test_two_cells_split_by_bounds(self):
        pos, idx = grid(0, 2, 8)                       # 128 triangles, x in [0,2]
        bounds = np.array([[0, 0, -1, 1, 1, 1], [1, 0, -1, 2, 1, 1]], np.float32)
        cells = cb.cell_partition(bounds, pos, idx)
        self.assertEqual(len(cells), 2)
        self.assertEqual(sorted(len(c) for c in cells), [64, 64])
        cen = pos[idx].mean(1)
        for c in cells:
            xs = cen[c, 0]
            self.assertTrue((xs < 1).all() or (xs > 1).all())
        self.assertEqual(sorted(np.concatenate(cells).tolist()), list(range(len(idx))))   # every triangle once

    def test_small_cell_merges_into_nearest(self):
        pos, idx = grid(0, 2, 8)
        # three cells: a thin sliver x in [1.0, 1.25] holds 8 triangles (< CELL_MIN_TRIS) and merges into a neighbour
        bounds = np.array([[0, 0, -1, 1, 1, 1], [1, 0, -1, 1.25, 1, 1], [1.25, 0, -1, 2, 1, 1]], np.float32)
        cells = cb.cell_partition(bounds, pos, idx)
        self.assertEqual(len(cells), 2)
        self.assertEqual(sum(len(c) for c in cells), len(idx))

    def test_outside_centroid_goes_to_nearest_bounds(self):
        pos, idx = grid(0, 2, 8)
        bounds = np.array([[0, 0, -1, 0.5, 1, 1], [1.5, 0, -1, 2, 1, 1]], np.float32)   # a gap in the middle
        cells = cb.cell_partition(bounds, pos, idx)
        self.assertEqual(len(cells), 2)
        self.assertEqual(sum(len(c) for c in cells), len(idx))

    def test_one_or_no_subcluster_keeps_the_chunk_whole(self):
        pos, idx = grid(0, 2, 4)
        self.assertEqual(len(cb.cell_partition(np.zeros((1, 6), np.float32), pos, idx)), 1)
        self.assertEqual(len(cb.cell_partition(np.zeros((0, 6), np.float32), pos, idx)), 1)
        self.assertEqual(len(cb.cell_partition(np.zeros((3, 6), np.float32), pos, idx[:0])[0]), 0)


class SplitLargeCellTests(unittest.TestCase):
    def test_long_cell_cuts_until_it_fits(self):
        pos, idx = grid(0, 1, 16)                      # 512 triangles
        pos[:, 0] *= 128.0                             # 128 wu long, 1 wu wide
        cells = cb.split_large_cells(pos, idx, [np.arange(len(idx))])
        self.assertEqual(len(cells), 4)
        self.assertEqual(sorted(np.concatenate(cells).tolist()), list(range(len(idx))))   # every triangle once
        for c in cells:
            xs = pos[idx[c]][:, :, 0]
            self.assertLessEqual(xs.max() - xs.min(), cb.CELL_MAX_EXTENT + 1e-3)

    def test_small_or_short_cells_stay(self):
        pos, idx = grid(0, 1, 16)
        pos[:, 0] *= 20.0                              # fits
        self.assertEqual(len(cb.split_large_cells(pos, idx, [np.arange(len(idx))])), 1)
        pos[:, 0] *= 10.0                              # 200 wu, but under 2 x CELL_MIN_TRIS triangles
        few = np.arange(2 * cb.CELL_MIN_TRIS - 1)
        self.assertEqual(len(cb.split_large_cells(pos, idx, [few])), 1)

    def test_one_huge_triangle_set_cannot_cut(self):
        pos = np.array([(0, 0, 0), (2400, 0, 0), (0, 2400, 0)], np.float32)
        idx = np.zeros((2 * cb.CELL_MIN_TRIS, 3), np.int64) + np.array([0, 1, 2])   # same centroid everywhere
        self.assertEqual(len(cb.split_large_cells(pos, idx, [np.arange(len(idx))])), 1)


if __name__ == '__main__':
    unittest.main()
