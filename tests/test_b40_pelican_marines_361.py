"""#361 (the skip census, 2026-11-14): b40's ext_a Pelican carries its marines. ini_cinematic_ext_a_pelican -> cinematic_ext_a_pelican: ai_place ext_a_area_a_marines,
unit_enter_vehicle ext_a_pelican_jeep "cargo", (vehicle_load_magic pelican_a "rider" (ai_actors ext_a_area_a_marines)), recording_play, vehicle_unload pelican_a "rider",
ai_command_list. OpenCE units.c vehicle_scripting_load_magic seats the squad in the "rider" seats; before, b40 had no PELICAN_SQUAD_LOADS so the load fell to "Omitted staging":
the marines stood at their ai_place point and the Pelican landed empty. Reads assets_build/b40."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402

B40 = ROOT / "assets_build" / "b40"


class B40PelicanMarines(unittest.TestCase):
    def test_the_module_flag(self):
        self.assertTrue(campaign_maps.load("b40").PELICAN_SQUAD_LOADS)

    @unittest.skipUnless((B40 / "campaign/inventory.json").exists(), "assets_build/b40 not built")
    def test_the_marines_ride_and_unload(self):
        report = {}
        cc.package(B40, None, campaign_maps.load("b40"), dry_run=True, report=report)
        comp = report["compiler"]
        self.assertEqual([], [a for a in comp.audit if a["operation"] == "vehicle_load_magic"])
        ship = {n["name"]: i for i, n in enumerate(comp.inv["object names"])}["pelican_a"]
        ops = {v: k for k, v in cc.VEH_OPS.items()}
        rows = [(ops[r[3] & 0xff], r[2], r[4]) for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"] and (r[3] >> 8) == ship]
        loads = [r for r in rows if r[0] == "load_squad"]
        self.assertEqual(1, len(loads))
        self.assertEqual(0x80000000, loads[0][1] & 0x80000000)   # an ai_actors squad reference
        self.assertEqual([loads[0][2]], [r[2] for r in rows if r[0] == "unload"])   # the same "rider" seats: P-riderLF .. P-riderLB01, not cargo
        self.assertEqual(3966.0, loads[0][2])
        self.assertLess(rows.index(loads[0]), [r[0] for r in rows].index("unload"))


if __name__ == "__main__":
    unittest.main()
