"""A lift is an object that outlives a structure BSP switch (her report, c10: the elevator was not there after the ride down into the next area).

OpenCE object_types.c :1046 re-places only scenery and light fixtures when the structure BSP changes; machines stay where they are. The port builds a .pl per BSP from the scenario
placements by BSP membership of the placement's position, so a lift placed in one BSP was missing from the next one, where its platform stops. convert_placements.py now takes the
membership of an elevator machine (tag machine flags bit 2) over the whole travel of its platform node, read from the position animation of its graph (elevator_travels)."""
import json
import sys
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_placements as cpl  # noqa: E402


def record(pos, travel=None, model=7):
    r = {"id": "machine:0", "kind": "machine", "kind_id": 5, "model_tag": model, "pos": list(pos), "rot": [0.0, 0.0, 0.0], "pl_disabled": False, "bsps": [], "in_campaign": False,
         "pl_representation": 0, "pl_lod": 0, "pl_cull": 0, "pl_hidden": False, "pl_offset": [0, 0, 0], "pl_yaw_offset": 0, "pl_halo": None}
    if travel:
        r["elevator_travel"] = travel
    return r


class Membership(unittest.TestCase):
    # two stacked BSPs: "upper" holds z 20..80, "lower" z -40..20 (the same x y); a tree here is just that z range
    boxes = {"upper": (np.array([[-10, -10, 20]], np.float32), np.array([[10, 10, 80]], np.float32)),
             "lower": (np.array([[-10, -10, -40]], np.float32), np.array([[10, 10, 20]], np.float32))}
    trees = {"upper": (20.0, 80.0), "lower": (-40.0, 20.0)}

    def pl(self, rec):
        with mock.patch.object(cpl, "on_bsp", lambda tree, pos: tree[0] <= pos[2] < tree[1]):
            return cpl.build_pl([rec], self.boxes, self.trees)

    def test_a_lift_is_in_every_bsp_its_platform_can_be_in(self):
        rec = record([0, 0, 42.0], travel=[0, 0, -40.0])        # c10 lift_a: placed at 42, the platform goes 40 down (and 40 up either side of the placement)
        out = self.pl(rec)
        self.assertEqual(sorted(rec["bsps"]), ["lower", "upper"])
        self.assertEqual({k: len(v) for k, v in out.items()}, {"upper": 1, "lower": 1})

    def test_a_lift_whose_travel_stays_inside_one_bsp_is_in_that_bsp_only(self):
        rec = record([0, 0, 50.0], travel=[0, 0, 10.0])
        self.pl(rec)
        self.assertEqual(rec["bsps"], ["upper"])

    def test_any_other_machine_is_where_it_was_placed(self):
        rec = record([0, 0, 42.0])
        self.pl(rec)
        self.assertEqual(rec["bsps"], ["upper"])

    def test_the_row_keeps_the_scenario_position(self):
        rec = record([0, 0, 42.0], travel=[0, 0, -40.0])
        out = self.pl(rec)
        for rows in out.values():
            self.assertAlmostEqual(cpl.ROW.unpack(rows[0][:cpl.ROW.size])[3], 42.0, places=3)   # z of the row: the lift is drawn from its device position, not from this


@unittest.skipUnless((ROOT / "assets_build/c10/placements.json").exists(), "c10 not built")
class RealC10(unittest.TestCase):
    def test_the_lifts_are_in_the_next_bsp(self):
        records = {r["name"]: r for r in json.loads((ROOT / "assets_build/c10/placements.json").read_text()) if r["kind"] == "machine" and r.get("name")}
        self.assertIn("c10_interiora", records["lift_a"]["bsps"])      # the ride down from the exterior ends in the interior
        self.assertIn("c10_exteriora", records["lift_a"]["bsps"])
        self.assertIn("c10_interiorc", records["lift_b"]["bsps"])
        self.assertIn("c10_exteriorb", records["lift_d"]["bsps"])
        self.assertEqual(set(records["lift_a_falling"]["bsps"]), set(records["lift_a"]["bsps"]))
        for name in ("lift_a", "lift_b", "lift_d"):
            self.assertAlmostEqual(abs(records[name]["elevator_travel"][2]), 40.06, places=1)   # the platform node's travel from its antr (position 0 to 1)
        self.assertAlmostEqual(abs(records["lift_a_falling"]["elevator_travel"][2]), 79.2, places=1)
        for short in ("c10_exteriora", "c10_interiora"):               # the .pl rows are really there
            data = (ROOT / "assets_build/c10/bsp" / f"{short}.pl").read_bytes()
            self.assertEqual(data[:4], b"DCPL")


@unittest.skipUnless((ROOT / "assets_build/b40/tags.pak").exists() and (ROOT / "assets_build/d40/tags.pak").exists(), "b40 / d40 not built")
class RealTravels(unittest.TestCase):
    def test_the_platform_travels_of_the_tags(self):
        """tests/elevator_test.c rides these distances: c10 lift 40.06, falling lift 79.2 (above), b40_lift1600 16, b40_lift4800 48, d40 elevator 101.09 wu."""
        import halotags as ht
        for name, expected in (("b40", {16.0, 48.0}), ("d40", {101.09})):
            scn = ht.load_map(name).find("scnr")[0].node
            travels = cpl.elevator_travels(scn, ht.ROOT / "assets_build" / name)
            found = {round(abs(t[2]), 2) for t in travels.values() if abs(t[2]) > 1.0}
            self.assertTrue(expected <= found, (name, found))


if __name__ == "__main__":
    unittest.main()
