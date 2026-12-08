"""a50 scripted ships and gun turrets, work item J2b (docs/archive/feature/VEHICLES.md "a50 ships and gun turrets").

* The compiler: the gun turret is a simulated type of the a50 module (its 43 ai_go_to_vehicle calls compile, "gunner" is seat mask 1 of the one-seat type), the seat labels
  equal assets_build/a50/vehicles.json, the Wraith has no placement and no script op.
* The route: tests/a50_ship_route_test.c drives the compiled package (plus a test-only copy that gives the static ship scripts a track each, so the host can wake them) with the
  REAL src/vehicle.c over the built vehicles.bin + vehpaths.bin. Nothing is written into assets_build.
Run: python -m unittest tests.test_a50_ships
"""
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

A50 = ROOT / "assets_build/a50"
SOURCE = A50 / "campaign"
CC = shutil.which("gcc") or shutil.which("cc")
NEEDS = unittest.skipUnless((SOURCE / "inventory.json").is_file() and (SOURCE / "scripts.json").is_file() and (A50 / "tags.pak").is_file() and (A50 / "vehicles.bin").is_file()
                            and (A50 / "vehpaths.bin").is_file(), "assets_build/a50 not built")

# the static scripts the ship chains live in: the package has no track for them (they run inlined in their callers, which wait for the player and for whole encounters), the test
# package gives each one a dormant track of its own
STATIC_SHIP_SCRIPTS = ("pelican_area4_a", "pelican_area4_b", "pelican_area5_a", "pelican_area5_b", "pelican_hangar_b", "c_dropship_area4", "c_dropship_area5", "hangar_dropship_b")
NAMES = ("insertion_pelican", "c_dropship_a", "hangar_dropship_a", "hangar_dropship_b", "hangar_first_floor_entr", "area3_turret_b", "area2_turret_a")


class WithShipTracks:
    """The a50 module with one more dormant track per static ship script (test only; assets_build and the shipped a50.dccp are untouched)."""

    def __init__(self, module):
        self._module = module

    def __getattr__(self, name):
        return getattr(self._module, name)

    def startup_tracks(self, c, mod, start_point):
        self._module.startup_tracks(c, mod, start_point)
        for name in STATIC_SHIP_SCRIPTS:
            if name not in c.dormant_names:
                c.dormant_names.append(name)


@NEEDS
class CompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = campaign_maps.load("a50")
        cls.report = {}
        cc.package(A50, None, cls.module, dry_run=True, report=cls.report)
        cls.vehicles = json.loads((A50 / "vehicles.json").read_text())

    def test_the_turret_is_a_simulated_type_with_the_tag_label(self):
        self.assertIn("c gun turret", self.module.SIMULATED_VEHICLES)
        labels = {t["path"].replace("\\", "/").split("/")[-1]: [s["label"] for s in self.vehicles["model"]["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]]
                  for t in self.vehicles["model"]["types"]}
        self.assertEqual(["GT-gunner"], labels["c gun turret"])
        self.assertEqual(list(self.module.SEAT_LABELS["c gun turret"]), labels["c gun turret"])

    def test_every_go_to_vehicle_of_the_turrets_compiles_to_seat_mask_one(self):
        """The 43 ai_go_to_vehicle calls (14 turrets) used to be skipped; now each is a CAMP_VEH_GO_TO of a turret with the mask of "gunner" (bit 0, the one seat)."""
        comp = self.report["compiler"]
        self.assertEqual(0, sum(1 for s in self.report["audit"]["skipped"] if s["op"] == "ai_go_to_vehicle"))
        go_to = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and (int(i[3]) & 255) == cc.VEH_OPS["go_to"]]
        turret_type = next(i for i, t in enumerate(self.vehicles["model"]["types"]) if t["path"].endswith("c gun turret"))
        turrets = {p["name_index"] for p in self.vehicles["model"]["placements"] if p["type"] == turret_type}
        self.assertEqual(14, len(turrets))
        self.assertGreaterEqual(len(go_to), 43)
        self.assertEqual(turrets, {int(i[3]) >> 8 for i in go_to})              # every go_to names a turret, and every turret is somebody's gun
        self.assertEqual({1}, {int(i[4]) & 0xffff for i in go_to})              # "gunner" matches seat 0 of the one-seat type

    def test_the_wraith_has_no_placement_and_no_op(self):
        inv = json.loads((SOURCE / "inventory.json").read_text())
        palette = [p["name"]["path"].split("\\")[-1] for p in inv["vehicle palette"]]
        self.assertIn("wraith", palette)
        wraith = palette.index("wraith")
        self.assertEqual([], [v for v in inv["vehicles"] if v["type"] == wraith])
        self.assertNotIn("wraith", (SOURCE / "scripts.json").read_text().lower())

    def test_the_vehicle_audio_bank_has_the_a50_loops(self):
        """Vehicle sound for a50 (work item J2b): the dropship, turret and Pelican attachments are baked (vehicle-audio step), the turret's loop rides the fixed type."""
        import vehicle_audio as va
        bank = va.unpack((A50 / "sfx/vehsfx.bin").read_bytes())
        vehicles = [t for t in bank["types"] if t["vehicle_type"] != 255]
        self.assertEqual([3, 6, 3, 3, 6, 3, 4], [t["vehicle_type"] for t in vehicles])
        self.assertEqual(5, sum(t["att_count"] for t in vehicles))
        self.assertEqual([1, 1, 3], [t["att_count"] for t in bank["types"][:3]])
        # DCVF version 3 (1bc9f9f) appends the machine rows (vehicle_type 255, found by the machine tag): a50's doors and holo displays, one loop each, after the vehicles
        machines = bank["types"][len(vehicles):]
        self.assertEqual([255] * 6, [t["vehicle_type"] for t in machines])
        self.assertEqual([1] * 6, [t["att_count"] for t in machines])
        self.assertEqual(11, len(bank["atts"]))        # c_dropship 1 (covydrop), gun turret 1 (c_turret hum), Pelican 3 (engine, wind, jet)


@NEEDS
@unittest.skipUnless(CC, "no host compiler")
class ShipRouteTests(unittest.TestCase):
    def test_the_compiled_a50_scripts_fly_their_ships_and_man_their_turrets(self):
        inv = json.loads((SOURCE / "inventory.json").read_text())
        index = {n["name"]: i for i, n in enumerate(inv["object names"])}
        with tempfile.TemporaryDirectory() as folder:
            report = {}
            cc.package(A50, None, WithShipTracks(campaign_maps.load("a50")), dry_run=True, report=report)
            package = Path(folder) / "a50.dccp"
            package.write_bytes(report["files"]["a50.dccp"])
            exe = Path(folder) / "a50_ship_route.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/a50_ship_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(package), str(A50 / "vehicles.bin"), str(A50 / "vehpaths.bin"), *[f"{n}={index[n]}" for n in NAMES]], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("a50 ship route: passed", run.stdout)
            self.assertIn("cutscene_insertion:", run.stdout)
            self.assertEqual(9, run.stdout.count("chain "), run.stdout)             # 6 Pelican scripts, 2 c_dropship_a scripts, hangar_dropship_b
            self.assertIn("area3_turret_b: sent 1, boarded 1", run.stdout)


if __name__ == "__main__":
    unittest.main()
