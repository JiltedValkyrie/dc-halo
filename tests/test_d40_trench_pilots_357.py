"""#357 (the skip census, 2026-11-14): d40's trench Banshees get their pilots. trench_attack_banshee_1 / _2 (woken by trench_banshee1_thread / 2_thread): object_create, object_teleport,
recording_play, sleep (recording_time - 450), ai_place trench_banshee_pilots/pilot1 (pilot2), (vehicle_load_magic v_trench_banshee_N "b-driver" (list_get (ai_actors ...) 0)),
ai_vehicle_encounter. OpenCE units.c vehicle_scripting_load_magic seats the Elite; before, d40 had no BANSHEE_LIST_PILOTS so the load fell to "Omitted staging": the Elites stood
at their spawn and the Banshees, with no seated pilot, never fought (src/vehicle.c fighter_tick flies a ship whose pilot is seated). Reads assets_build/d40."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402

D40 = ROOT / "assets_build" / "d40"


class D40TrenchPilots(unittest.TestCase):
    def test_the_module_flag(self):
        self.assertTrue(campaign_maps.load("d40").BANSHEE_LIST_PILOTS)

    @unittest.skipUnless((D40 / "campaign/inventory.json").exists(), "assets_build/d40 not built")
    def test_both_pilots_are_seated(self):
        report = {}
        cc.package(D40, None, campaign_maps.load("d40"), dry_run=True, report=report)
        comp = report["compiler"]
        self.assertEqual([], [a for a in comp.audit if a["operation"] == "vehicle_load_magic" and a["script"].startswith("trench_")])
        index = {n["name"]: i for i, n in enumerate(comp.inv["object names"])}
        ships = {index["v_trench_banshee_1"], index["v_trench_banshee_2"]}
        loads = [r for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"] and (r[3] & 0xff) == cc.VEH_OPS["load_squad"] and (r[3] >> 8) in ships]
        self.assertEqual(ships, {r[3] >> 8 for r in loads})
        self.assertEqual(2, len(loads))
        self.assertTrue(all(r[4] == 1.0 for r in loads))   # the one B-driver seat: mask 1


if __name__ == "__main__":
    unittest.main()
