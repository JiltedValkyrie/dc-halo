"""#204 (her MP test: trees can be walked and driven through): level_multiplayer_run never loaded campaign/objcoll.pak + objfeat.pak, so
add_object_collision (objcoll_loaded() false) returned at once and no placed scenery was solid for the player, the vehicles or the shots in a match.
The MP load now loads them like level_campaign, before vehicle_coll_load; the match end frees them. Source pins; the bake side is test_object_collision_convert."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class MpSceneryCollision(unittest.TestCase):
    def setUp(self):
        start = LEVEL.index("static int level_multiplayer_run(")
        self.run = LEVEL[start:LEVEL.index("\n}\n", start)]   # the function ends at the first brace in column 0

    def test_loaded_before_the_vehicle_hulls(self):
        load = self.run.index('objcoll_load(map_file("campaign/objcoll.pak")) == 0) objcoll_load_features(map_file("campaign/objfeat.pak"))')
        hook = self.run.index("bipmove_set_objects(objcoll_features_loaded() ? level_objects_gather : NULL, NULL);")
        hulls = self.run.index('vehicle_coll_load(map_file("vehcoll.pak"), map_file("vehfeat.pak"))')
        self.assertLess(load, hook)
        self.assertLess(hook, hulls)   # level_campaign order: the hulls register level_objects_gather after this hook

    def test_freed_with_the_match(self):
        self.assertLess(self.run.index("vehicle_defs_free();"), self.run.index("objcoll_free();   /* #204"))

    def test_campaign_and_firefight_loads_unchanged(self):
        self.assertEqual(len(re.findall(r'objcoll_load\(map_file\("campaign/objcoll\.pak"\)\)', LEVEL)), 4)   # firefight x2, campaign, MP

    def test_tracker_row(self):
        gaps = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("| F-MP-SCENERY-COLL (#204) |", gaps)


if __name__ == "__main__":
    unittest.main()
