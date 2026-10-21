"""Props are Halo's own meshes (convert_models PROP_MODELS, user ruling 2026-10-21): no machine decimation of a prop's near or far version.
halo-64's rule (near at 800, far at 25%) turned the a10 oxy tank (one 335 triangle geometry in every LOD slot) into 90 triangles of floating shards.
The policy is tested on the converter's text and constants; the numbers are read from the built assets_build/<map>/models.json and skip when a
map is not built (`build_map.py --map X --only models`; a10: `convert_models.py --map a10`)."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

# Props (and one FAR_ONLY vehicle) with a hand cut in import/3d from tools/assets/blender_decimate_prop.py, each signed off in Blender
HAND_CUT_PROPS = {
    "scenery\\vehicles\\lifepod_crashed\\lifepod_crashed",
    "levels\\b30\\devices\\interior tech objects\\holo control room display\\holo control room display",
    "scenery\\vehicles\\pelican_crashed\\pelican_crashed",
}


def built_models():
    for models in sorted(BUILD.glob("*/models.json")):
        yield models.parent.name, json.loads(models.read_text())


class PropPolicyTests(unittest.TestCase):
    def test_classes_and_limit(self):
        self.assertEqual(cm.PROP_CLASSES, {"scen", "mach", "ctrl", "lifi", "plac", "ssce"})
        self.assertFalse(cm.PROP_CLASSES & cm.NON_PROP_CLASSES)
        self.assertEqual(cm.PROP_MAX_TRIANGLES, 3000)
        self.assertEqual(cm.PROP_MODELS, set())            # filled by main(): nothing changes for an importer of the module

    def test_a_prop_has_no_triangle_budget_so_no_far_share(self):
        """convert(): budget None for a prop -> ratio 1 and far_ratio 1, the far version is Halo's lowest slot whole (alias when it is the near geometry)."""
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertRegex(text, r"budget = None if \(halo_lods or DECIMATE or only_low or prop or hand_cut or")
        self.assertIn("prop = tag.index in PROP_MODELS and not vehicle and not only_low", text)
        self.assertIn("hand_cut = bool(OVERRIDE) and tag.path in FAR_ONLY", text)
        # the other groups keep halo-64's budgets
        self.assertEqual((cm.DEFAULT_BUDGET, cm.FAR_SHARE), (800, 0.25))
        self.assertEqual(cm.GROUP_BUDGETS["weap"], 600)

    def test_the_cut_table_names_every_hand_cut_model(self):
        text = (ROOT / "tools/assets/blender_decimate_prop.py").read_text(encoding="utf-8")
        table = text[text.index("CUTS = {"):text.index("RATIOS = ")]
        keys = set(re.findall(r'^    "([a-z_]+/[a-z_]+)":', table, re.M))
        self.assertEqual(keys, {"scenery/lifepod_crashed", "vehicles/lifepod", "devices/holo_control_room_display", "scenery/pelican_crashed"})

    def test_the_reduction_list_names_every_cut(self):
        """docs/PROP_REDUCTIONS.md is the human twin of the CUTS table: one row per key, with the Halo triangle count and the cap"""
        text = (ROOT / "docs/PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        for key, halo, cap in (("vehicles/lifepod", 7486, 2622), ("scenery/lifepod_crashed", 6954, 2089),
                               ("devices/holo_control_room_display", 2720, 852), ("scenery/pelican_crashed", 4277, 2744)):
            row = next((line for line in text.splitlines() if f"(key `{key}`)" in line or f"(`{key}`)" in line), None)
            self.assertIsNotNone(row, key)
            self.assertIn(f"| {halo} |", row)
            self.assertIn(f"| {cap} |", row)

    def test_a_prop_over_the_limit_without_a_hand_cut_stops_the_build(self):
        rows = [{"name": "p", "prop_lod": {"near_tris": cm.PROP_MAX_TRIANGLES + 1, "far_tris": 5, "hand_cut": False}}]
        with self.assertRaises(SystemExit):
            cm.prop_census(rows)
        rows[0]["prop_lod"]["hand_cut"] = True
        cm.prop_census(rows)                                # a hand cut passes
        rows[0]["prop_lod"].update(near_tris=cm.PROP_MAX_TRIANGLES, hand_cut=False)
        cm.prop_census(rows)                                # at the limit passes
        cm.prop_census([{"name": "not a prop"}])            # nothing to say


@unittest.skipUnless((BUILD / "a10" / "models.json").exists(), "a10 models.json not built")
class OxyTankTests(unittest.TestCase):
    def test_the_oxy_tank_is_halos_one_geometry_whole(self):
        """335 triangles / 482 vertices is the tag's only geometry (export/3d LIST.md); the machine far version made it 425 / 657 (90 triangle far copy)."""
        tank = next(m for m in json.loads((BUILD / "a10" / "models.json").read_text()) if m["name"].endswith("h oxy tank\\h oxy tank"))
        self.assertEqual((tank["triangles"], tank["vertices"]), (335, 482))
        self.assertEqual(tank["prop_lod"], {"near_tris": 335, "far_tris": 335, "hand_cut": False})


class BuiltMapsTests(unittest.TestCase):
    def test_every_built_prop_is_whole_or_a_listed_hand_cut(self):
        seen = 0
        for name, models in built_models():
            for m in models:
                lod = m.get("prop_lod")
                if not lod:
                    continue
                seen += 1
                self.assertLessEqual(lod["far_tris"], lod["near_tris"] if m["name"] not in HAND_CUT_PROPS else 10 ** 9, f"{name} {m['name']}")
                if lod["near_tris"] > cm.PROP_MAX_TRIANGLES:
                    self.assertTrue(lod["hand_cut"], f"{name} {m['name']} over the limit without a hand cut")
                if lod["hand_cut"]:
                    self.assertIn(m["name"], HAND_CUT_PROPS, f"{name} {m['name']}")
        if not seen:
            self.skipTest("no built map carries prop_lod (rebuild the models)")


if __name__ == "__main__":
    unittest.main()
