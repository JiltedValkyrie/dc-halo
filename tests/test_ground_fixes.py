"""P-C6: ships and units under the ground, ships that vanish (user boot report on the dev image).

Real data: assets_build/a30/vehicles.json (seat markers) and a30 vehpaths via the collision probe is too heavy for a unit test; the geometry
numbers are in docs/archive/feature/VEHICLES.md "Ground and vanishing ships".  Source rules cover src/level.c (it cannot be built on the host).
"""
import json
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MarkerLookup(unittest.TestCase):
    def test_marker_names_match_without_case(self):  # OpenCE models.c compares markers with _stricmp
        self.assertEqual(ev.marker_index(["a", "cd-passengerl01"], "CD-passengerL01"), 1)
        self.assertEqual(ev.marker_index(["a"], "missing"), -1)
        self.assertEqual(ev.marker_index(["a"], ""), -1)

    def test_every_dropship_passenger_seat_has_its_marker_in_the_baked_a30_table(self):
        path = ROOT / "assets_build/a30/vehicles.json"
        if not path.exists():
            self.skipTest("a30 vehicles.json not built")
        seats = json.loads(path.read_text())["model"]["seats"]
        cd = [s for s in seats if str(s.get("marker", "")).startswith("CD-passenger")]
        self.assertEqual(len(cd), 8)
        for s in cd:
            self.assertGreaterEqual(s["marker_index"], 0, s["marker"])


def body(name):
    return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\r?\n.*?^\}}", LEVEL, re.S | re.M).group()


@unittest.skipUnless(INVADER, invader_defs.REASON)
class LevelRules(unittest.TestCase):
    def test_unload_retries_from_above_when_the_spot_is_inside_the_floor(self):
        b = body("vehicle_actor_place_at_seat")
        self.assertIn("VEHICLE_EXIT_LIFT", b)
        self.assertEqual(b.count("coll_ground("), 2)

    def test_the_scripted_camera_uses_the_bounding_centre_and_stays_above_the_floor(self):
        b = body("script_camera_follow")
        self.assertIn("vehicle_bounding_centre(", b)
        self.assertIn("coll_trace(focus,origin", b)   # A2: the guard covers the focus -> origin leg; observer_check_penetration does the rest
        self.assertIn("observer_check_penetration(", b)
        self.assertNotIn("v->com[i]+scam.rel_off", b)

    def test_cinematic_path_actors_follow_the_floor(self):
        b = body("cinematic_models")
        self.assertIn("a->path>=0 && coll_loaded()", b)
        self.assertIn("coll_trace(top,bottom", b)

    def test_ships_get_submission_priority_and_fall_back_to_the_low_mesh(self):
        self.assertRegex(LEVEL, r"movie_star \|\| placements\[placement_order\[k\]\.i\]\.kind == 1 \|\|\s*placements\[placement_order\[k\]\.i\]\.vehicle")
        self.assertIn("lod = VEHICLE_LOD_FAR;", LEVEL)
        self.assertIn("verts_left <= 60) lod = VEHICLE_LOD_NONE", LEVEL)
        self.assertNotIn("!occupied && verts_left <= floor + 60) lod = VEHICLE_LOD_NONE", LEVEL)

    def test_a_ship_outside_every_cluster_is_not_range_culled(self):
        self.assertIn("!shooter && !pl->vehicle && !ff_lowest_tier(pl) && dist2 >", LEVEL)


if __name__ == "__main__":
    unittest.main()
