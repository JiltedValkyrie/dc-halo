"""#453 sky cloud meshes: the cut on the mask grid keeps the mesh, its winding and its outline's cover (tools/assets/sky_cloud_mesh.py)."""
import math
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import sky_cloud_mesh as scm  # noqa: E402


def area(verts, tris):
    return sum(abs((verts[b][3] - verts[a][3]) * (verts[c][4] - verts[a][4]) - (verts[c][3] - verts[a][3]) * (verts[b][4] - verts[a][4])) / 2 for a, b, c in tris)


def signed(verts, t):
    a, b, c = t
    return (verts[b][3] - verts[a][3]) * (verts[c][4] - verts[a][4]) - (verts[c][3] - verts[a][3]) * (verts[b][4] - verts[a][4])


class CloudMesh(unittest.TestCase):
    # a convex quad (two triangles) over uv 0.1..0.9, positions on a plane z = 1
    V = [(0.0, 0.0, 1.0, 0.1, 0.1, 0.0), (1.0, 0.0, 1.0, 0.9, 0.1, 0.0), (1.0, 1.0, 1.0, 0.9, 0.9, 0.0), (0.0, 1.0, 1.0, 0.1, 0.9, 0.0)]
    T = [(0, 1, 2), (0, 2, 3)]

    def test_area_and_winding_survive(self):
        v2, t2 = scm.tessellate(self.V, self.T, 16)
        self.assertAlmostEqual(area(v2, t2), area(self.V, self.T), places=3)
        self.assertTrue(all(signed(v2, t) > 0 for t in t2))   # the originals are counter clockwise in (u, v)
        self.assertGreater(len(v2), len(self.V))

    def test_grid_nodes_carry_the_blended_attributes(self):
        v2, _ = scm.tessellate(self.V, self.T, 16)
        for v in v2[len(self.V):]:
            self.assertAlmostEqual(v[2], 1.0, places=6)   # the plane
            self.assertAlmostEqual(v[0], (v[3] - 0.1) / 0.8, places=5)   # position follows uv (linear map)

    def test_mask_sample_wraps_and_blends(self):
        mask = [[0.0, 1.0], [0.0, 1.0]]
        self.assertAlmostEqual(scm.mask_alpha(mask, 0.25, 0.25), 0.0, places=6)   # texel centre of column 0
        self.assertAlmostEqual(scm.mask_alpha(mask, 0.75, 0.25), 1.0, places=6)
        self.assertAlmostEqual(scm.mask_alpha(mask, 1.25, 0.25), 0.0, places=6)   # wrapped
        self.assertAlmostEqual(scm.mask_alpha(mask, 0.5, 0.25), 0.5, places=6)

    def test_open_boundary(self):
        self.assertEqual(scm.open_boundary(self.T), {0, 1, 2, 3})
        v2, t2 = scm.tessellate(self.V, self.T, 16)
        self.assertGreaterEqual(len(scm.open_boundary(t2)), 4)

    def test_counts_are_about_the_cells(self):
        v2, t2 = scm.tessellate(self.V, self.T, 16)
        cells = 0.64 * 256
        self.assertLess(len(t2), 3 * cells)
        self.assertGreater(len(t2), 0.8 * cells)


if __name__ == "__main__":
    unittest.main()
