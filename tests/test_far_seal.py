"""convert_models.seal_far_holes: a far geometry's hole loops are closed over their own
vertices; seams and openings the near geometry shares stay open."""
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
import convert_models as cm  # noqa: E402

VERT = np.dtype([("p", "<f4", 3), ("n0", "u1")])
CUBE = [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0), (0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)]
# an open box: the top face (4, 5, 6, 7) is missing
OPEN_BOX = [0, 2, 1, 0, 3, 2, 0, 1, 5, 0, 5, 4, 1, 2, 6,
            1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7]


def box_piece(node=12):
    v = np.zeros(len(CUBE), VERT)
    v["p"] = CUBE
    v["n0"] = node
    return [({"name": "box"}, v, list(OPEN_BOX))]


class FarSealTests(unittest.TestCase):
    def test_hole_closed_with_own_vertices(self):
        pieces, tris, verts = cm.seal_far_holes(box_piece(), set(), set())
        self.assertEqual((tris, verts), (2, 0))
        self.assertEqual(cm.boundary_keys(pieces), set())

    def test_fill_wound_against_rim(self):
        pieces, _, _ = cm.seal_far_holes(box_piece(), set(), set())
        t = pieces[0][2]
        sides = ((0, 1), (1, 2), (2, 0))
        edges = [(t[i + a], t[i + b]) for i in range(0, len(t), 3) for a, b in sides]
        self.assertEqual(len(edges), len(set(edges)), "a face points inward")

    def test_seam_left_open(self):
        seam = cm.boundary_keys(box_piece())
        _, tris, _ = cm.seal_far_holes(box_piece(), set(), seam)
        self.assertEqual(tris, 0)

    def test_near_opening_left_open(self):
        near = cm.loop_nodes(box_piece())
        _, tris, _ = cm.seal_far_holes(box_piece(), near, set())
        self.assertEqual(tris, 0)


if __name__ == "__main__":
    unittest.main()
