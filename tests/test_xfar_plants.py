"""Cross-quads for every tree, plant and rock (her approval 2026-10-29 of the textured preview of the 61 models of the ten maps). Asset selection only;
the engine reads any model tag of cross_quads.pak and keeps a models_x.pak far mesh where one exists."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import xfar  # noqa: E402

BS = "\\"
MAPS = {"a30": 5, "a50": 13, "b30": 13, "b40": 8, "c10": 7, "c40": 8, "d20": 7, "a10": 0, "c20": 0, "d40": 0}   # the preview's census


def row(tag, name, tris):
    return {"tag": tag, "name": name.replace("/", BS), "prop_lod": {"near_tris": tris, "far_tris": tris, "hand_cut": False}}


class CrossQuadSelection(unittest.TestCase):
    def test_plants_of_any_size(self):
        rows = [row(1748, "levels/c10/scenery/c10_plantclump/c10_plantclump", 616), row(1707, "scenery/plants/plant fern/plant fern", 54),
                row(2685, "scenery/shrubs/shrub_large/shrub_large", 63), row(1115, "levels/b40/scenery/b40_snowbush/b40_snowbush", 63),
                row(2048, "scenery/plants/plant_yellowbig/plant_yellowbig", 440)]
        self.assertEqual(len(xfar.trees_of(rows)), 5)

    def test_rocks_and_small_trees(self):
        rows = [row(1718, "scenery/rocks/boulder_moss_small/boulder_moss_small", 124), row(30, "scenery/rocks/boulder/boulder", 31),
                row(2700, "levels/a50/scenery/a50_rock_large/a50_rock_large", 222), row(2050, "scenery/rocks/rock_shardrubble/rock_shardrubble", 54),
                row(52, "scenery/trees/tree_leafy_stump/tree_leafy_stump", 104)]
        self.assertEqual(len(xfar.trees_of(rows)), 5)

    def test_not_props_of_this_kind(self):
        rows = [row(9, "levels/c10/scenery/c10_crate/c10_crate", 900), row(10, "scenery/rocks_smoldering/rocks_smoldering", 1),
                row(11, "levels/b30/scenery/cutscene_small_rock/cutscene_small_rock", 44), row(12, "levels/d20/devices/captain_implant/captain_implant", 252)]
        self.assertEqual(xfar.trees_of(rows), [])

    def test_built_census_if_present(self):
        for mp, want in MAPS.items():
            d = ROOT / "assets_build" / mp
            if not (d / "models.json").exists() or not (d / "placements.json").exists():
                continue
            used = {q["model_tag"] for q in json.loads((d / "placements.json").read_text(encoding="utf-8")) if q["kind"] == "scenery"}
            got = [t for t, _, _ in xfar.trees_of(json.loads((d / "models.json").read_text(encoding="utf-8"))) if t in used]
            self.assertEqual(len(got), want, mp)


if __name__ == "__main__":
    unittest.main()
