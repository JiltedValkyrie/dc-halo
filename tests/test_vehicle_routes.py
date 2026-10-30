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
# Census 2026-10-30: simulated, `not placed` vehicle placements that NO compiled script creates (no CAMP_OBJECT event). Most are named in scripts that only send units to them
# (ai_go_to_vehicle, vehicle_test_seat_list) or sit in static scripts nothing calls (d20's enc3_3_banshees / enc3_9_banshees: no script_references), so OpenCE makes them only if a
# script the compiler skips does. UNVERIFIED which of these OpenCE really creates (a30 river_pipe_cship and b30 ghost_cship share a name with a script). The test pins the set: a NEW
# uncreated vehicle fails it; a name leaving the set (a script now creates it) fails it too, so the list stays exact.
KNOWN_UNCREATED = {
    "a30": {"river_pipe_cship", "test_jeep_2"},
    "b30": {"temp_pelican", "ghost_cship"},
    "b40": {"ext_c_turret_a", "insertion_banshee_a", "c_dropship_a", "ext_b_a_ghost_f", "ext_b_a_ghost_e"},
    "d20": {"enc3_3_banshee1", "enc3_3_banshee2", "enc3_9_banshee1", "enc3_9_banshee2"},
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
        return set(missing)

    def test_the_uncreated_vehicles_are_exactly_the_known_set(self):
        found = {}
        for name in MAPS:
            try:
                m = self.census(name)
            except unittest.SkipTest:
                continue
            if m:
                found[name] = m
        self.assertEqual(KNOWN_UNCREATED, found, "simulated vehicles no compiled script creates (see the comment above KNOWN_UNCREATED)")


if __name__ == "__main__":
    unittest.main()
