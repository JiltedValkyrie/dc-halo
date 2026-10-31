"""Covenant storage crate (scenery\\c_storage\\c_storage): a sealed cut of Halo's own mesh, fins whole (2026-10-29, her approval; docs/archive/graphics/PROP_REDUCTIONS.md "Covenant storage crate").

Data pins on import/3d/<map>/scenery/c_storage/c_storage.obj (a50 b30 b40 c10 c40 d20): one object G0_P0 with one material, at most 112 triangles, no degenerate
triangle in 3D or in UV, watertight (no open edge: the fins are welded to the body), every UV inside the box Halo's own mesh uses, the bounding box Halo's
(0.481 x 0.840 x 0.840 wu, within 0.02), the six copies identical, the MTL without a drive letter, and the model listed as a hand cut in tests/test_prop_models.py.
Skipped without import/3d."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))

MAPS = ("a50", "b30", "b40", "c10", "c40", "d20")
MAX_TRIS = 112
UV_BOX = (0.007, 0.990, 0.009, 0.987)    # Halo's own mesh (u min, u max, v min, v max); the recreated corners must not leave it
BBOX = (0.481, 0.840, 0.840)             # the original's extents (x, y, z)


def path(m):
    return ROOT / "import" / "3d" / m / "scenery" / "c_storage" / "c_storage.obj"


def parse(p):
    v, vt, faces, objs = [], [], [], []
    for line in p.read_text().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "v":
            v.append(tuple(float(x) for x in w[1:4]))
        elif w[0] == "vt":
            vt.append(tuple(float(x) for x in w[1:3]))
        elif w[0] in ("o", "g"):
            objs.append(w[1])
        elif w[0] == "f":
            faces.append([tuple(int(i) - 1 if i else -1 for i in (c.split("/") + ["", ""])[:2]) for c in w[1:]])
    return v, vt, faces, objs


class CrateRecreate(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(path(m).exists() for m in MAPS):
            raise unittest.SkipTest("import/3d has no c_storage")

    def test_one_object_few_triangles(self):
        for m in MAPS:
            v, vt, faces, objs = parse(path(m))
            self.assertEqual(objs, ["G0_P0"], m)
            tris = sum(len(f) - 2 for f in faces)
            self.assertLessEqual(tris, MAX_TRIS, m)
            self.assertGreater(tris, 60, m)

    def test_no_degenerate_triangle(self):
        v, vt, faces, _ = parse(path("a50"))
        for f in faces:
            for k in range(1, len(f) - 1):
                a, b, c = f[0], f[k], f[k + 1]
                p = [v[i[0]] for i in (a, b, c)]
                u = [vt[i[1]] for i in (a, b, c)]
                e1 = [p[1][i] - p[0][i] for i in range(3)]
                e2 = [p[2][i] - p[0][i] for i in range(3)]
                cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
                self.assertGreater(sum(x * x for x in cr) ** 0.5 * 0.5, 1e-8)
                au = abs((u[1][0] - u[0][0]) * (u[2][1] - u[0][1]) - (u[2][0] - u[0][0]) * (u[1][1] - u[0][1])) * 0.5
                self.assertGreater(au, 1e-9)

    def test_watertight(self):
        v, _, faces, _ = parse(path("a50"))
        key = {}
        vid = [key.setdefault(tuple(round(c, 4) for c in p), len(key)) for p in v]
        edges = {}
        for f in faces:
            ids = [vid[i[0]] for i in f]
            for k in range(len(ids)):
                e = tuple(sorted((ids[k], ids[(k + 1) % len(ids)])))
                edges[e] = edges.get(e, 0) + 1
        self.assertEqual([e for e, n in edges.items() if n != 2], [])

    def test_uv_inside_the_original_box(self):
        v, vt, faces, _ = parse(path("a50"))
        used = {i[1] for f in faces for i in f}
        us = [vt[i][0] for i in used]
        vs = [vt[i][1] for i in used]
        self.assertGreaterEqual(min(us), UV_BOX[0] - 1e-3)
        self.assertLessEqual(max(us), UV_BOX[1] + 1e-3)
        self.assertGreaterEqual(min(vs), UV_BOX[2] - 1e-3)
        self.assertLessEqual(max(vs), UV_BOX[3] + 1e-3)

    def test_bounding_box_is_the_originals(self):
        v, _, _, _ = parse(path("a50"))
        for ax in range(3):
            ext = max(p[ax] for p in v) - min(p[ax] for p in v)
            self.assertAlmostEqual(ext, BBOX[ax], delta=0.02)

    def test_six_copies_identical(self):
        ref = path("a50").read_bytes()
        mref = path("a50").with_suffix(".mtl").read_bytes()
        for m in MAPS:
            self.assertEqual(path(m).read_bytes(), ref, m)
            self.assertEqual(path(m).with_suffix(".mtl").read_bytes(), mref, m)

    def test_mtl_has_no_local_path(self):
        txt = path("a50").with_suffix(".mtl").read_text()
        self.assertIsNone(re.search(r"[A-Za-z]:[\/]", txt))
        self.assertIn("map_Kd ../../textures/c_storage_2641.png", txt)

    def test_listed_as_hand_cut(self):
        import test_prop_models as tpm
        self.assertIn("scenery\\c_storage\\c_storage", tpm.HAND_CUT_PROPS)


if __name__ == "__main__":
    unittest.main()
