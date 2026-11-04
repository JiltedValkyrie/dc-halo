"""No rock cross-quads in the MULTIPLAYER maps (her order 2026-11-04: they look bad, a30 uses far rock meshes). xfar.py --no-rock-cards (build_map.py passes it for
mp_maps.MP_MAPS only), the rocks' far form is a models_x.pak hand cut from import/3d/<map>/scenery/<name>/<name>_xfar.obj (convert_models.py, unchanged). The campaign maps
keep every rock card: the default of xfar.trees_of and the command lines of build_map.steps are what a30 / a50 / b30 / a10 had before."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map  # noqa: E402
import mp_maps  # noqa: E402
import xfar  # noqa: E402

BS = "\\"
CUTS = {   # MP map -> {model key: the campaign cut it copies (same mesh: positions compared 2026-11-04, max difference under 1e-6)}
    "bloodgulch": {"boulder_crouch": "b30", "boulder_doublewide": "b30", "a50_rock_large": "a50"},
    "sidewinder": {"snowrocksmall": "b30/boulder_crouch"},
}


def row(tag, name, tris):
    return {"tag": tag, "name": name.replace("/", BS), "prop_lod": {"near_tris": tris, "far_tris": tris, "hand_cut": False}}


ROCKS = [row(1, "scenery/rocks/boulder/boulder", 31), row(2, "scenery/rocks/boulder_crouch/boulder_crouch", 84), row(3, "scenery/rocks/boulder_large_grey/boulder_large_grey", 82),
         row(4, "levels/a50/scenery/a50_rock_large/a50_rock_large", 222), row(5, "scenery/rocks/b40_snowrocks/snowrock", 82)]
OTHERS = [row(10, "scenery/trees/tree_pine/tree_pine", 522), row(11, "scenery/plants/plant fern/plant fern", 54), row(12, "scenery/shrubs/shrub_large/shrub_large", 63),
          row(13, "scenery/trees/tree_leafy_stump/tree_leafy_stump", 104)]


class RockCards(unittest.TestCase):
    def test_default_keeps_every_rock(self):
        self.assertEqual(len(xfar.trees_of(ROCKS + OTHERS)), 9)
        self.assertEqual(xfar.trees_of(ROCKS + OTHERS), xfar.trees_of(ROCKS + OTHERS, True))

    def test_no_rock_cards_keeps_trees_and_plants(self):
        got = xfar.trees_of(ROCKS + OTHERS, rocks=False)
        self.assertEqual([g[0] for g in got], [10, 11, 12, 13])
        self.assertEqual(xfar.trees_of(OTHERS, rocks=False), xfar.trees_of(OTHERS))

    def test_flag_is_read_by_main(self):
        text = (ROOT / "tools/assets/xfar.py").read_text(encoding="utf-8")
        self.assertIn('trees_of(models, "--no-rock-cards" not in argv, "--no-cards" not in argv)', text)


class RockCardsBakeSteps(unittest.TestCase):
    def test_only_the_mp_maps_drop_rock_cards(self):
        for name in mp_maps.MP_MAPS:
            self.assertEqual(build_map.steps(name)["cross-quads"][-2:], ["--no-rock-cards", "--no-cards"], name)
            self.assertEqual(build_map.steps(name)["cross-quads"][0], "tools/assets/xfar.py", name)
        for name in build_map.BUILDABLE:
            if name in mp_maps.MP_MAPS:
                continue
            self.assertNotIn("--no-rock-cards", build_map.steps(name)["cross-quads"], name)
        for name in ("a10", "a30", "a50", "b30"):
            self.assertEqual(build_map.steps(name)["cross-quads"], ["tools/assets/xfar.py", "--map", name], name)


class RockCuts(unittest.TestCase):
    def test_cut_folders_are_the_campaign_cuts(self):
        for mp, cuts in CUTS.items():
            for key, src in cuts.items():
                dst = ROOT / "import/3d" / mp / "scenery" / key / f"{key}_xfar.obj"
                self.assertTrue(dst.exists(), dst)
                self.assertTrue(dst.with_suffix(".mtl").exists(), dst)
                if "/" in src:
                    src_map, src_key = src.split("/")
                else:
                    src_map, src_key = src, key
                orig = ROOT / "import/3d" / src_map / "scenery" / src_key / f"{src_key}_xfar.obj"
                self.assertEqual(dst.read_text(encoding="utf-8").replace(f"{key}_xfar", f"{src_key}_xfar"), orig.read_text(encoding="utf-8"), key)

    def test_the_82_triangle_rock_cut_serves_bloodgulch_and_sidewinder(self):   # Cortana's v2 (exact convex hull of the near rock: 28 vertices, 52 triangles); the two models are the same mesh
        for mp, key in (("bloodgulch", "boulder_large_grey"), ("sidewinder", "snowrock")):
            obj = ROOT / "import/3d" / mp / "scenery" / key / f"{key}_xfar.obj"
            lines = obj.read_text(encoding="utf-8").splitlines()
            self.assertEqual(sum(1 for x in lines if x.startswith("v ")), 28, key)
            self.assertEqual(sum(1 for x in lines if x.startswith("f ")), 52, key)
            self.assertIn(f"mtllib {key}_xfar.mtl", lines, key)
            self.assertTrue(obj.with_suffix(".mtl").exists(), key)
        a = (ROOT / "import/3d/bloodgulch/scenery/boulder_large_grey/boulder_large_grey_xfar.obj").read_text(encoding="utf-8")
        b = (ROOT / "import/3d/sidewinder/scenery/snowrock/snowrock_xfar.obj").read_text(encoding="utf-8")
        self.assertEqual(a.replace("boulder_large_grey_xfar", "snowrock_xfar"), b)

    def test_every_mp_rock_cut_has_uvs_in_0_1(self):
        # the MP bake stopped on raw 16 bit integers in the v2 cuts' `vt` lines (snowrock u 8288..27271: import_3d "UV u spans ... the model stores -1..1"); a vt is value / 32767
        for mp in ("bloodgulch", "sidewinder"):
            for obj in sorted((ROOT / "import/3d" / mp / "scenery").glob("*/*_xfar.obj")):
                uv = [float(x) for x in " ".join(l[3:] for l in obj.read_text(encoding="utf-8").splitlines() if l.startswith("vt ")).split()]
                self.assertTrue(uv, obj)
                self.assertTrue(all(0.0 <= x <= 1.0 for x in uv), obj)

    def test_built_campaign_cards_untouched_if_present(self):
        for name in ("a30", "a50", "b30"):
            path = ROOT / "assets_build" / name / "cross_quads.json"
            models = ROOT / "assets_build" / name / "models.json"
            if not (path.exists() and models.exists()):
                continue
            want = [t[0] for t in xfar.trees_of(json.loads(models.read_text(encoding="utf-8")))]
            got = [r["tag"] for r in json.loads(path.read_text(encoding="utf-8")) if "tag" in r and "skipped" not in r]
            self.assertTrue(set(got) <= set(want), name)
            self.assertTrue(any(xfar.is_rock(r["name"]) for r in json.loads(path.read_text(encoding="utf-8")) if "name" in r), name + ": rock cards stay in the campaign maps")


if __name__ == "__main__":
    unittest.main()
