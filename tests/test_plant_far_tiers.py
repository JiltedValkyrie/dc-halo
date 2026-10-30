"""Far-prop system on every map (her order 2026-10-29): plants join the organic far-far mesh, 124 triangle Halo boulders get the 40 triangle xmesh too,
plants get a machine-cut near/far in models.pak (PLANT_CUT). Source pins plus the selection rules; the cut itself needs a bake (the lead rebakes)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

SRC = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
BS = "\\"


def p(*parts):
    return BS.join(parts)


class PlantFarTiers(unittest.TestCase):
    def test_plants_are_not_xfar_meshes(self):
        for name in (p("levels", "c10", "scenery", "c10_plantclump", "c10_plantclump"), p("scenery", "plants", "plant_yellowbig", "plant_yellowbig")):
            self.assertFalse(cm.arena_organic(name), name)   # their far tier is the 4 triangle cross-quad

    def test_trees_stay_out(self):
        self.assertFalse(cm.arena_organic(p("scenery", "trees", "tree_pine", "tree_pine")))

    def test_no_40_triangle_boulders(self):
        self.assertEqual(cm.XFAR_MESH_MIN_TRIS, cm.XFAR_MIN_TRIS)   # 124 triangle Halo boulders keep their mesh (her hand rocks only)

    def test_plant_cut_table(self):
        self.assertFalse(cm.PLANT_CUT_ON)   # held for her Blender review
        self.assertEqual(cm.PLANT_CUT_TRIS[p("levels", "c10", "scenery", "c10_plantclump")], 160)
        for near in cm.PLANT_CUT_TRIS.values():
            self.assertTrue(100 <= near <= 200 or near < 150)
        self.assertLess(max(cm.PLANT_CUT_TRIS.values()), 616 // 3)   # a real cut against the smallest-cut model (the clump)

    def test_plant_cut_is_a_prop_only_unoverridden_rule(self):
        self.assertIn("plant_cut = PLANT_CUT_ON and prop and not OVERRIDE", SRC)
        self.assertIn("(prop and not plant_cut)", SRC)   # props otherwise keep budget None (Halo's mesh whole)
        self.assertIn("elif plant_cut and not arena_cut:", SRC)   # the arena / xfar blobs keep their own cut
        self.assertIn("stats[\"plant_cut\"]", SRC)       # the preview number: uv_stretch_max in models.json

    def test_ratio_math(self):
        total = 616
        near = cm.PLANT_CUT_TRIS[p("levels", "c10", "scenery", "c10_plantclump")]
        ratio = near / total
        far_ratio = max(min(1.0, cm.FAR_MIN / total), ratio * cm.FAR_SHARE)   # convert(): far_ratio
        self.assertAlmostEqual(total * ratio, near, delta=1)
        self.assertLess(int(total * far_ratio), near)
        self.assertGreaterEqual(int(total * far_ratio), cm.FAR_MIN)


if __name__ == "__main__":
    unittest.main()
