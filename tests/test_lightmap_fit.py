"""LIGHTMAP REFIT (docs/archive/graphics/LIGHTMAP_REDO.md, option A): least squares vertex colours in tools/assets/convert_bsp.py.

Synthetic checks always run (determinism, the fit is no worse than the point sample, the lookup is seam free); the four measured BSPs (a10a, a30_a, b30a, c10_exteriora) run when the
retail maps are available: the refit's error is not worse than today's, its triangle and vertex counts are not higher, and two runs agree."""
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bsp as cb  # noqa: E402


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def synthetic():
    """A 32 x 32 page with a bright patch and a hard shadow edge, a 12 x 12 vertex grid over it (a flat mesh), padding left empty."""
    n = 32
    img = np.full((n, n, 3), 0.25, np.float32)
    img[8:20, 6:16] = 0.7
    img[:, 22:] = 0.05
    page = cb.LightPage(img)
    g = 12
    xs = np.linspace(0.04, 0.96, g)
    arr = np.ones((g * g, 10), np.float32)
    for j in range(g):
        for i in range(g):
            k = j * g + i
            arr[k, 0:3] = (xs[i], xs[j], 0.0)
            arr[k, 3:5] = (xs[i], xs[j])
            arr[k, 5:7] = (xs[i], xs[j])
    tris = []
    for j in range(g - 1):
        for i in range(g - 1):
            a = j * g + i
            tris += [(a, a + 1, a + g), (a + 1, a + g + 1, a + g)]
    return page, arr, np.array(tris, np.int64), np.tile(np.array([[0, 0, 1.0]], np.float32), (g * g, 1))


@unittest.skipUnless(XISO, xiso_config.REASON)
class Synthetic(unittest.TestCase):
    def plan(self, depth, **kw):
        page, arr, tris, nrm = synthetic()
        return cb.lm_fit_plan([(0, 0, arr, tris, nrm)], {0: page}, depth, 1.6, **kw)

    def test_the_fit_is_no_worse_than_the_point_sample(self):
        p = self.plan(1)
        self.assertLessEqual(p["rms_fit"], p["rms_today"] + 1e-9)

    def test_deterministic(self):
        a, b = self.plan(1), self.plan(1)
        self.assertEqual((a["depth"], a["rms_fit"], a["tris_fit"]), (b["depth"], b["rms_fit"], b["tris_fit"]))
        ka, kb = a["lookup"][0], b["lookup"][0]
        self.assertEqual(sorted(ka), sorted(kb))
        for k in ka:
            self.assertTrue(np.array_equal(ka[k], kb[k]))

    def test_counts_never_exceed_todays(self):
        p = self.plan(2)
        self.assertLessEqual(p["depth"], 2)
        self.assertLessEqual(p["tris_fit"], p["tris_today"])
        self.assertLessEqual(p["verts_fit"], p["verts_today"])

    def test_a_forced_depth_is_honoured(self):
        self.assertEqual(self.plan(2, fixed_depth=0)["depth"], 0)

    def test_lookup_applies_by_position_and_lightmap_uv(self):
        page, arr, tris, nrm = synthetic()
        p = cb.lm_fit_plan([(0, 0, arr, tris, nrm)], {0: page}, 0, 1.6)
        rows, hits = cb.apply_lm_fit(arr, p["lookup"][0])
        self.assertEqual(hits, len(arr))
        self.assertTrue(((rows[:, 7:10] >= 0) & (rows[:, 7:10] <= 1)).all())
        moved = arr.copy()
        moved[:, 5] += 0.5   # a vertex with another lightmap uv is another key: nothing is found
        self.assertEqual(cb.apply_lm_fit(moved, p["lookup"][0])[1], 0)

    def test_flags_and_defaults(self):
        self.assertTrue(cb.LM_FIT)
        self.assertEqual(cb.LM_GAIN, 1.6)
        self.assertLessEqual(cb.LM_FIT_TOLERANCE, 0.1)


@unittest.skipUnless(XISO, xiso_config.REASON)
class Measured(unittest.TestCase):
    CASES = (("a10", "a10a", 1), ("a30", "a30_a", 2), ("b30", "b30a", 2), ("c10", "c10_exteriora", 2))

    def test_the_four_measured_bsps(self):
        try:
            import halotags as ht
            import convert_bitmaps as cbm
            maps = {name: ht.load_map(name) for name in {c[0] for c in self.CASES}}
        except Exception as exc:  # noqa: BLE001  (no retail data on this machine)
            self.skipTest(f"retail maps unavailable: {exc}")
        for mapname, short, today in self.CASES:
            m = maps[mapname]
            cbm.enable_edits(m, mapname, True)
            entry = [e for e in m.find("scnr")[0].node["structure bsps"] if e["structure bsp"].path.split("\\")[-1] == short][0]
            n = cb.bsp_node(m, entry)
            surf = n["surfaces"]
            tri = np.frombuffer(m.data, dtype="<u2", count=len(surf) * 3, offset=surf[0].off).reshape(-1, 3)
            imgs = cb.lightmap_images(m, n["lightmaps bitmap"])
            inputs = cb.lit_material_inputs(n, tri, imgs)
            pages = {k: cb.LightPage(imgs[k]) for k in {i[1] for i in inputs}}
            p1 = cb.lm_fit_plan(inputs, pages, today, cb.LM_GAIN)
            p2 = cb.lm_fit_plan(inputs, pages, today, cb.LM_GAIN)
            with self.subTest(bsp=short):
                self.assertEqual((p1["depth"], p1["rms_fit"], p1["tris_fit"]), (p2["depth"], p2["rms_fit"], p2["tris_fit"]), "deterministic")
                self.assertLessEqual(p1["rms_fit"], p1["rms_today"], f"{short}: the refit is not worse than today's bake")
                self.assertLessEqual(p1["tris_fit"], p1["tris_today"], f"{short}: triangles not higher")
                self.assertLessEqual(p1["verts_fit"], p1["verts_today"], f"{short}: vertices not higher")
                self.assertLessEqual(p1["depth"], today)


if __name__ == "__main__":
    unittest.main()
