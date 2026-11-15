"""Rocket launcher ammo crate far box (#389, her b2 boot: the far crates had huge holes; Gouache KEEP 2026-11-15, docs/archive/graphics/PROP_REDUCTIONS.md).

Halo ships the crate with one geometry in every LOD slot, so the far version was a machine cut of it (a quarter of its triangles: holes). The far geometry is now
import/3d/<map>/powerups/rocket_launcher_ammo/rocket_launcher_ammo_far.obj on every map that has the crate: a closed box (6 quads, 12 triangles, 24 vertices) of the
body's bounds, one object G0_P1 on the rl_ammo_body material, the near's own UV rectangles; rocket_launcher_ammo_far.cut.json drops the decal and the tubes
(G0_P0, G0_P2). convert_models.py PROP_FAR_CUTS reads it. Data pins; skipped without import/3d."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

MAPS = ("b30", "b40", "beavercreek", "bloodgulch", "boardingaction", "c10", "c20", "c40", "carousel", "chillout",
        "d20", "d40", "damnation", "hangemhigh", "longest", "prisoner", "putput", "ratrace", "sidewinder", "wizard")
TAG = "powerups\\rocket launcher ammo\\rocket launcher ammo"


def far(m):
    return ROOT / "import" / "3d" / m / "powerups" / "rocket_launcher_ammo" / "rocket_launcher_ammo_far.obj"


def parse(p):
    v, vt, faces, objs, mats = [], [], [], [], []
    for line in p.read_text().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "v":
            v.append(tuple(float(x) for x in w[1:4]))
        elif w[0] == "vt":
            vt.append(tuple(float(x) for x in w[1:3]))
        elif w[0] == "o":
            objs.append(w[1])
        elif w[0] == "usemtl":
            mats.append(w[1])
        elif w[0] == "f":
            faces.append([tuple(int(i) - 1 for i in c.split("/")) for c in w[1:]])
    return v, vt, faces, objs, mats


class AmmoFar(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(far(m).exists() for m in MAPS):
            raise unittest.SkipTest("import/3d has no ammo far box")

    def test_one_box(self):
        v, vt, faces, objs, mats = parse(far("b30"))
        self.assertEqual((objs, mats), (["G0_P1"], ["rl_ammo_body"]))
        self.assertEqual((len(v), len(faces)), (24, 12))   # 6 quads: 24 corners, 12 triangle lines
        self.assertEqual(sum(len(f) - 2 for f in faces), 12)
        xs, ys, zs = zip(*v)
        ext = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))
        for got, want in zip(ext, (0.478, 0.165, 0.089)):   # the crate body's bounds (x, y, z), not the 0.49 latch tips
            self.assertAlmostEqual(got, want, delta=0.01)

    def test_no_degenerate_and_faces_all_six_sides(self):
        v, vt, faces, _, _ = parse(far("b30"))
        sides = set()
        for f in faces:
            a, b, c = (v[f[k][0]] for k in range(3))
            n = [(b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]),
                 (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                 (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])]
            self.assertGreater(max(abs(x) for x in n), 1e-6)
            axis = max(range(3), key=lambda k: abs(n[k]))
            sides.add((axis, n[axis] > 0))
        self.assertEqual(len(sides), 6)

    def test_uv_inside_the_texture_and_off_the_dark_edges(self):
        _, vt, _, _, _ = parse(far("b30"))
        for u, w in vt:
            self.assertTrue(0.05 <= u <= 0.95 and 0.25 <= w <= 0.67, (u, w))   # the near body's lid / wall / end rectangles; no black border texel, no strap on the ends

    def test_every_map_the_same_and_drops_the_other_parts(self):
        ref = far("b30").read_bytes()
        for m in MAPS:
            self.assertEqual(far(m).read_bytes(), ref, m)
            self.assertEqual(json.loads(far(m).with_name("rocket_launcher_ammo_far.cut.json").read_text()), {"drop": ["G0_P0", "G0_P2"]}, m)

    def test_the_converter_reads_it(self):
        import convert_models as cm
        self.assertIn(TAG, cm.PROP_FAR_CUTS)


if __name__ == "__main__":
    unittest.main()
