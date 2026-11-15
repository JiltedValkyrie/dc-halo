"""Route census of the vehicle sections, every map with gameplay vehicles (overnight block 2026-10-30).

For each map the module simulates, every placement of a simulated vehicle type that the scenario does NOT place from the start (flag bit 0, `not placed`) and that the module does not
list in NEVER_CREATED_VEHICLES must be made by a compiled script (a CAMP_OBJECT event: object_create / object_create_containing), or it can never exist in the game (OpenCE
objects.c object_new_from_scenario). A placement that fails the test is a vehicle the player would never meet. A placement the scenario places from the start must have its
type simulated with seat labels. Compiles each campaign with convert_campaign.package(dry_run) and reads assets_build/<map>/campaign/inventory.json; skipped without them.
"""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402

BS = chr(92)
MAPS = ("a30", "a50", "b30", "b40", "c10", "c40", "d20", "d40")
# Census 2026-10-30: 13 simulated `not automatic` placements that NO compiled script creates (a30 2, b30 2, b40 5, d20 4; b30 already had its 11 falling boxes and beach Ghosts) were traced against the retail scripts and OpenCE (objects.c object_new_from_scenario: a
# not-automatic object is made only by object_create / _anew / _containing; a BSP switch re-places scenery and light fixtures only, object_types.c :1046): they are named only by
# ai_go_to_vehicle / ai_vehicle_enterable_disable / a seat test / a script-name wake, or sit in static scripts nothing calls (d20's enc3_3_banshees, enc3_9_banshees; the dormant
# enc3_9_banshee_hook that would call the second is woken by nobody). The campaign modules list them in NEVER_CREATED_VEHICLES (no BSP mask: no model, no VRAM). Here: nothing else
# may be uncreated, and every listed name must really be uncreated by the compiled scripts.
NEVER = {
    "a30": {"river_pipe_cship", "test_jeep_2"},
    "b30": {"temp_pelican", "ghost_cship"} | {f"falling_box_{i}" for i in range(1, 8)} | {f"beach_ghost_{i}" for i in range(1, 5)},
    "b40": {"ext_c_turret_a", "insertion_banshee_a", "c_dropship_a", "ext_b_a_ghost_e", "ext_b_a_ghost_f"},
    "d20": {"enc3_3_banshee1", "enc3_3_banshee2", "enc3_9_banshee1", "enc3_9_banshee2"},
    "d40": {"enc6_5_dropship2"},   # simulated since #355; no d40 script names it as an object (d40.py)
}


class RouteCensusTests(unittest.TestCase):
    def census(self, name):
        d = ROOT / "assets_build" / name / "campaign"
        if not (d / "inventory.json").exists() or not (d / "scripts.json").exists() or not (ROOT / "assets_build" / name / "tags.pak").exists():
            self.skipTest(f"{name} not built")
        module = campaign_maps.load(name)
        report = {}
        cc.package(ROOT / "assets_build" / name, None, module, dry_run=True, report=report)
        created = {int(i[2]) for i in report["compiler"].code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["object"]}
        inv = json.loads((d / "inventory.json").read_text())
        palette = [v["name"]["path"].split(BS)[-1] for v in inv["vehicle palette"]]
        names = [n["name"] for n in inv["object names"]]
        simulated = {x.lower() for x in module.SIMULATED_VEHICLES}
        inert = set(getattr(module, "NEVER_CREATED_VEHICLES", ()))
        missing = []
        for row in inv["vehicles"]:
            kind = palette[row["type"]].lower()
            if kind not in simulated or row["name"] < 0:
                continue
            label = names[row["name"]]
            if label in inert:
                continue
            if row["not placed"] & 1 and row["name"] not in created:
                missing.append(label)
        self.created_names = {names[i] for i in created if i < len(names)}
        return set(missing)

    def test_no_simulated_vehicle_is_left_uncreated(self):
        found = {}
        for name in MAPS:
            try:
                m = self.census(name)
            except unittest.SkipTest:
                continue
            if m:
                found[name] = m
        self.assertEqual({}, found, "simulated `not automatic` vehicles no compiled script creates and the module does not list in NEVER_CREATED_VEHICLES")

    def test_the_never_created_lists_are_exact_and_really_never_created(self):
        for name, expected in NEVER.items():
            try:
                self.census(name)
            except unittest.SkipTest:
                continue
            listed = set(getattr(campaign_maps.load(name), "NEVER_CREATED_VEHICLES", ()))
            self.assertEqual(expected, listed, name)
            self.assertEqual(set(), listed & self.created_names, f"{name}: a compiled script creates a vehicle the module calls never created")


if __name__ == "__main__":
    unittest.main()

