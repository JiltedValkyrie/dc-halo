"""A non-a10 map bakes its OWN editor pin (her order 2026-11-05: "bake those into the maps"): convert_placements applies the pin's placement rows (disabled, LOD,
cutscene-hidden, offset, cull, halo, Card), convert_campaign its spawn rows, build_cinematics its cutscene actor rows. a10 keeps its own pin and code path.
Disabled actor rows (spawns, bipeds, vehicles) stay enabled: her ruling 2026-11-04."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import cutscene_profiles as cp  # noqa: E402
import convert_placements as cpl  # noqa: E402

SHIPPED = ROOT / "tools" / "mapeditor" / "recommended" / "profiles"


class ActorsStayEnabled(unittest.TestCase):
    def pin_with(self, rows, spawns):
        """map_pin of a synthetic store: the editor folder and the store are replaced, only the actor rule is under test."""
        orig = cp.load_selected_build_profile, cp.recommended_map_of
        cp.load_selected_build_profile = lambda assets=None, project_dir=None: {"id": "x", "placements": rows, "spawns": spawns, "actors": []}
        cp.recommended_map_of = lambda pdir: "a30"
        try:
            return cp.map_pin("a30")
        finally:
            cp.load_selected_build_profile, cp.recommended_map_of = orig

    def test_a_pin_with_a_disabled_spawn_or_biped_leaves_it_enabled(self):
        pin = self.pin_with([{"kind": "biped", "block_index": 2, "disabled": True}, {"kind": "vehicle", "block_index": 1, "disabled": True},
                             {"kind": "scenery", "block_index": 3, "disabled": True}],
                            [{"id": 58, "disabled": True, "lod": "low"}, {"id": 59}])
        self.assertFalse(pin["placements"][0]["disabled"] or pin["placements"][1]["disabled"])
        self.assertTrue(pin["placements"][2]["disabled"], "scenery disables still apply")
        self.assertFalse(pin["spawns"][0]["disabled"])
        self.assertEqual(pin["spawns"][0]["lod"], "low", "the spawn's other pins stay")

    def test_a10_and_unknown_maps_have_no_map_pin(self):
        self.assertIsNone(cp.map_pin("a10"))
        self.assertIsNone(cp.map_pin("no_such_map"))

    def test_the_shipped_a30_pin_keeps_its_actors(self):
        if not (ROOT / "assets_build" / "a30" / "campaign" / "inventory.json").is_file():
            self.skipTest("a30 not built")
        pin = cp.map_pin("a30")
        if pin is None:
            self.skipTest("no a30 map pin or build")
        self.assertFalse(any(r.get("disabled") for r in pin["spawns"]))
        self.assertFalse(any(r.get("disabled") for r in pin["placements"] if r["kind"] in cp.ACTOR_PLACEMENT_KINDS and r.get("name") not in cp.HIDDEN_BODY_NAMES["a30"]))
        self.assertGreater(sum(1 for r in pin["placements"] if r.get("disabled")), 0, "a30's scenery disables still apply")


class ApplyPinRows(unittest.TestCase):
    def test_disabled_lod_and_hidden_rows_reach_the_records(self):
        base = {"kind": "scenery", "kind_id": 0, "name_index": -1, "model_tag": 7, "pos": [1.0, 2.0, 3.0]}
        records = [dict(base, id="scenery:0", block_index=0), dict(base, id="scenery:1", block_index=1), dict(base, id="scenery:2", block_index=2)]
        profile = {"placements": [
            {"kind": "scenery", "block_index": 0, "model_tag": 7, "pos": [1.0, 2.0, 3.0], "disabled": True},
            {"kind": "scenery", "block_index": 1, "model_tag": 7, "pos": [1.0, 2.0, 3.0], "lod": "low"},
            {"kind": "scenery", "block_index": 2, "model_tag": 7, "pos": [1.0, 2.0, 3.0], "cutscene_hidden": True}]}
        issues, _ = cpl.apply_profile(records, profile)
        self.assertEqual([i for i in issues if i.severity == cp.ERROR], [])
        self.assertTrue(records[0]["pl_disabled"] and not records[1]["pl_disabled"])
        self.assertEqual(records[1]["pl_lod"], cp.LOD_CODE["low"])
        self.assertTrue(records[2]["pl_hidden"])

    def test_a_stale_row_still_errors(self):
        record = {"id": "scenery:0", "kind": "scenery", "kind_id": 0, "block_index": 0, "name_index": -1, "model_tag": 7, "pos": [1.0, 2.0, 3.0]}
        profile = {"placements": [{"kind": "scenery", "block_index": 0, "model_tag": 7, "pos": [9.0, 2.0, 3.0], "disabled": True}]}
        issues, _ = cpl.apply_profile([record], profile)
        self.assertTrue(any(i.severity == cp.ERROR and i.code == "placement_stale" for i in issues))


class WiringStaysA10Safe(unittest.TestCase):
    def test_the_new_paths_are_guarded_away_from_a10(self):
        placements = (ROOT / "tools/assets/convert_placements.py").read_text(encoding="utf-8")
        self.assertIn('if profile is None and not args.profile and args.map != "a10":', placements)
        self.assertIn('elif root.resolve() == (ht.ROOT / "assets_build" / "a10").resolve():', placements)
        campaign = (ROOT / "tools/assets/convert_campaign.py").read_text(encoding="utf-8")
        self.assertRegex(campaign, r'if module\.NAME != "a10":\n\s+pin = cp\.map_pin\(module\.NAME, root\)')
        self.assertIn("profile = cp.load_selected_build_profile(root)   # read-only: never writes the editor project", campaign)
        cine = (ROOT / "tools/assets/build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn('elif args.map != "a10" and args.assets.resolve() == (ROOT / "assets_build" / args.map).resolve():', cine)
        self.assertIsNone(re.search(r'map_pin\(["\']a10', cine + campaign + placements))


if __name__ == "__main__":
    unittest.main()
