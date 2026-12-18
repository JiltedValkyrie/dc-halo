"""far_recipe: a far mesh rebuilt from a recipe and the near part matches the mesh it was made from
exactly, a recipe for another near part is refused, and the carrier's far recipes stay as made."""
import hashlib
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import far_recipe as fr  # noqa: E402

NEAR = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("uv", "<i2", 2)])
CARRIER_MAPS = ("c20", "c40", "d20", "d40")
CARRIER_RECIPE = "characters/floodcarrier/floodcarrier_far.recipe.json"
CARRIER_COUNTS = (360, 365, 383, 716)   # vertices, UVs, corner normals, triangles
CARRIER_SHA1 = "64863cc50f7080e593ee9171a3727b10e408cc07"


def near_part():
    rng = np.random.default_rng(7)
    v = np.zeros(40, NEAR)
    v["p"] = rng.uniform(-1, 1, (40, 3))
    v["uv"] = rng.integers(-32000, 32000, (40, 2))
    v["n"] = rng.integers(-127, 128, (40, 3))
    tris = rng.integers(0, 40, 60).tolist()
    return v, tris


def far_of(v):
    """A small far mesh near the near part: moved vertices, one flattened onto z = 0, and vertex 2
    shared by two faces with two normals (a hard edge)."""
    pos = v["p"][:5].astype(np.float64) + 0.0123
    pos[0, 2] = 0.0
    uv = (fr.near_uvs(v, 1.0, 1.0)[:5] + 0.001).astype(np.float32)
    nrm = np.array([[0, 0, 1], [0, 0.6, 0.8], [1, 0, 0], [0, 1, 0], [0.6, 0.8, 0]], np.float32)
    faces = [[(0, uv[0], nrm[0]), (1, uv[1], nrm[1]), (2, uv[2], nrm[2])],
             [(2, uv[2], nrm[3]), (3, uv[3], nrm[3]), (4, uv[4], nrm[4])]]
    return pos.astype(np.float32), faces, uv


class FarRecipeTests(unittest.TestCase):
    def test_rebuild_exact(self):
        v, tris = near_part()
        pos, faces, uv = far_of(v)
        recipe = fr.make(v, tris, pos, faces)
        rv, rvt, rvn, groups = fr.rebuild(v, tris, recipe)
        self.assertTrue(np.array_equal(rv, pos))
        self.assertTrue(np.array_equal(rvt, uv))
        got = [rvn[c[2]] for f in groups[0]["faces"] for c in f]
        want = [c[2] for f in faces for c in f]
        self.assertTrue(np.array_equal(np.array(got), np.array(want)))
        self.assertEqual(len(groups[0]["faces"]), 2)

    def test_hard_edge_stays_split(self):
        v, tris = near_part()
        pos, faces, _ = far_of(v)
        _, _, _, groups = fr.rebuild(v, tris, fr.make(v, tris, pos, faces))
        first, second = groups[0]["faces"]
        self.assertEqual(first[2][0], second[0][0])
        self.assertNotEqual(first[2][2], second[0][2])

    def test_other_near_part_refused(self):
        v, tris = near_part()
        pos, faces, _ = far_of(v)
        recipe = fr.make(v, tris, pos, faces)
        v["p"][0, 0] += 1.0
        with self.assertRaises(fr.RecipeRefused):
            fr.rebuild(v, tris, recipe)

    def test_carrier_recipes_pinned(self):
        for map_id in CARRIER_MAPS:
            path = ROOT / "import" / "3d" / map_id / CARRIER_RECIPE
            text = path.read_bytes().replace(b"\r\n", b"\n")   # the same on a CRLF checkout
            self.assertEqual(hashlib.sha1(text).hexdigest(), CARRIER_SHA1, map_id)
            recipe = fr.load(path)
            counts = tuple(len(recipe[k]) for k in ("positions", "uvs", "normals", "faces"))
            self.assertEqual(counts, CARRIER_COUNTS, map_id)


if __name__ == "__main__":
    unittest.main()
