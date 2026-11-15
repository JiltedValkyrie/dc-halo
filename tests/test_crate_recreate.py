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


def far_path(m):
    return path(m).with_name("c_storage_far.obj")


LARGE_FAR = ROOT / "import" / "3d" / "c10" / "scenery" / "c_storage_large" / "c_storage_large_far.obj"


class CrateFarCut(unittest.TestCase):
    """The far cuts (2026-11-08, PROP_REDUCTIONS.md "Far cuts of 2026-11-08"): c_storage_far.obj in the six maps (12 triangles, a closed box, the near's
    UVs) and c10's c_storage_large_far.obj (24, open bottom like its near); convert_models.py PROP_FAR_CUTS reads them as the far geometry."""
    @classmethod
    def setUpClass(cls):
        if not all(far_path(m).exists() for m in MAPS) or not LARGE_FAR.exists():
            raise unittest.SkipTest("import/3d has no c_storage far cut")

    def test_one_object_few_triangles(self):
        for f, most in [(far_path(m), 12) for m in MAPS] + [(LARGE_FAR, 24)]:
            v, vt, faces, objs = parse(f)
            self.assertEqual(objs, ["G0_P0"], f.name)
            self.assertLessEqual(sum(len(x) - 2 for x in faces), most, f.name)

    def test_six_copies_identical_and_watertight(self):
        ref = far_path("a50").read_bytes()
        for m in MAPS:
            self.assertEqual(far_path(m).read_bytes(), ref, m)
        self.assertIn(b"mtllib c_storage.mtl", ref)
        v, _, faces, _ = parse(far_path("a50"))
        key = {}
        vid = [key.setdefault(tuple(round(c, 4) for c in p), len(key)) for p in v]
        edges = {}
        for f in faces:
            ids = [vid[i[0]] for i in f]
            for k in range(len(ids)):
                e = tuple(sorted((ids[k], ids[(k + 1) % len(ids)])))
                edges[e] = edges.get(e, 0) + 1
        self.assertEqual([e for e, n in edges.items() if n != 2], [])

    def test_small_far_is_mirrored(self):
        """Her Blender note (2026-11-08): the small far cut is a box with the same slight taper on both sides, mirrored left-right and front-back."""
        v, _, _, _ = parse(far_path("a50"))
        pts = {tuple(round(c, 4) + 0.0 for c in p) for p in v}
        for x, y, z in pts:
            self.assertIn((round(-x, 4) + 0.0, y, z), pts)
            self.assertIn((x, round(-y, 4) + 0.0, z), pts)

    def test_inside_the_near(self):
        """Never larger than the near (no pop outward at the switch), never off the near's UV box."""
        for f, near, uv_box in ((far_path("a50"), path("a50"), UV_BOX), (LARGE_FAR, LARGE_FAR.with_name("c_storage_large.obj"), None)):
            v, vt, faces, _ = parse(f)
            nv, nvt, nfaces, _ = parse(near)
            for ax in range(3):
                self.assertGreaterEqual(min(p[ax] for p in v), min(p[ax] for p in nv) - 1e-3, (f.name, ax))
                self.assertLessEqual(max(p[ax] for p in v), max(p[ax] for p in nv) + 1e-3, (f.name, ax))
            used = [vt[i[1]] for x in faces for i in x]
            nused = [nvt[i[1]] for x in nfaces for i in x]
            box = uv_box or (min(u for u, _ in nused), max(u for u, _ in nused), min(w for _, w in nused), max(w for _, w in nused))
            self.assertGreaterEqual(min(u for u, _ in used), box[0] - 1e-3, f.name)
            self.assertLessEqual(max(u for u, _ in used), box[1] + 1e-3, f.name)
            self.assertGreaterEqual(min(w for _, w in used), box[2] - 1e-3, f.name)
            self.assertLessEqual(max(w for _, w in used), box[3] + 1e-3, f.name)

    def test_the_converter_reads_them(self):
        import convert_models as cm
        self.assertEqual(cm.PROP_FAR_CUTS, {"scenery\\c_storage\\c_storage", "scenery\\c_storage_large\\c_storage_large", "powerups\\rocket launcher ammo\\rocket launcher ammo"})   # + the ammo crate box (#389, tests/test_ammo_far_389.py)
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("if t.path in VEHICLE_FAR_CUTS or t.path in PROP_FAR_CUTS or t.path in CHARACTER_FAR_CUTS:", text)
        self.assertIn("c_storage 12 triangles / 24 game vertices (near 112 / 222), c_storage_large 24 / 48 (near 122 / 230)", text)

    def test_never_far_inside_six_wu(self):
        """Lead call 2026-11-08 (Gouache: at 4 wu the fins and the large crate's relief read): the far cut swaps in no closer than 6 wu, even when the
        DRAW DISTANCE line is 0 (60 % and below, DYNAMIC at its floor) or the pixel rule picks far; held 1 wu inside once far, as the scenery line."""
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("#define PROP_FAR_MIN_WU 6.0f", src)
        self.assertIn('m->far_min = name && (!strcmp(name, "scenery\\\\c_storage\\\\c_storage") || !strcmp(name, "scenery\\\\c_storage_large\\\\c_storage_large"));', src)
        rule = src.index("if (mode == IMPOSTOR_DRAW_FAR && m->far_min) {")
        self.assertLess(src.index("if (line <= 0.0f || dist2 >= line * line) mode = IMPOSTOR_DRAW_FAR;"), rule)   # after the scenery line and OpenCE's pixel switch
        self.assertLess(rule, src.index("if (mode == IMPOSTOR_DRAW_NEAR && ff_lowest_tier(pl))"))                # before OUTPOST / FIREFIGHT's lowest tier and the editor's LOW
        self.assertIn("const float near_line = PROP_FAR_MIN_WU - (kept && (*kept & KEPT_LOW) ? SCENERY_LOW_HOLD : 0.0f);", src)
        self.assertIn("if (dist2 < near_line * near_line) mode = IMPOSTOR_DRAW_NEAR;", src)


if __name__ == "__main__":
    unittest.main()
