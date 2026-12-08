"""Mission chain (work item I): tests/a30_full_route_test.c, the whole a30 mission from the opening to game_won on the built data.

One run through the compiled package with the real vehicle table (src/vehicle.c), the real device model (src/devices.c, the bridge control pulled through device_control_touch), the
marines that walk to the vehicles the scripts send them to, the jeep driven into the cave, the three rescues (cliff, rubble, river) in three different orders and the extraction of
the last one: the player boards the Pelican, takeoff, game_won. Nothing is woken by hand. See the header of the C file for what it does and does not claim.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build/a30"
CC = shutil.which(os.environ.get("CC", "gcc")) or ("C:/msys64/mingw64/bin/gcc.exe" if Path("C:/msys64/mingw64/bin/gcc.exe").exists() else None)
FILES = [A30 / "campaign/a30.dccp", A30 / "vehicles.bin", A30 / "vehpaths.bin", A30 / "campaign/controls.bin"]
SOURCES = ["src/campaign.c", "src/devices.c", "src/collision.c", "src/anim.c", "src/save_world.c", "src/savegame.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"]


sys.path.insert(0, str(ROOT / "tools/assets"))


@unittest.skipUnless(CC and all(f.exists() for f in FILES), "a30 package / vehicles.bin / vehpaths.bin / controls.bin not built or no host compiler")
class A30FullRouteTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.folder.name) / "a30_full_route_test.exe"
        cls.env = os.environ.copy()
        cls.env["PATH"] = str(Path(CC).parent) + os.pathsep + cls.env.get("PATH", "")
        build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                                "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/a30_full_route_test.c"), *[str(ROOT / s) for s in SOURCES], "-lm", "-o", str(cls.exe)],
                               capture_output=True, text=True, cwd=ROOT, env=cls.env)
        assert build.returncode == 0, build.stderr

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def run_route(self, package=None, **extra_env):
        env = dict(self.env, **extra_env)
        files = [str(package or FILES[0]), *map(str, FILES[1:])]
        return subprocess.run([str(self.exe), *files], capture_output=True, text=True, cwd=ROOT, env=env)

    def legacy_package(self, folder):
        """The package as the compiler wrote it before OPENCE_ZERO_COUNT (and before 44c4d5f made the count per difficulty): a squad placed max(normal, insane) units capped at its
        location count, and a squad with counts 0/0 got len(locations) units (wave 2 of mission_first: 11 units for the 8 seats of its dropship). 44c4d5f removed that code
        (squad_difficulty_counts is OpenCE's encounters.c:2205 now: a 0/0 squad places nothing), so the old rule is put back here for this regression pin only."""
        import convert_campaign as cc
        import campaign_maps
        module = campaign_maps.load("a30")
        def legacy_counts(squad):
            places = len(squad["starting locations"])
            n = max(squad["normal diff count"], squad["insane diff count"])
            n = places if n <= 0 else min(n, places)
            return (n, n, n, n)
        shipped = cc.squad_difficulty_counts
        cc.squad_difficulty_counts = legacy_counts
        try:
            report = {}
            cc.package(A30, None, module, dry_run=True, report=report)
        finally:
            cc.squad_difficulty_counts = shipped
        path = Path(folder) / "legacy_a30.dccp"
        path.write_bytes(report["files"]["a30.dccp"])
        return path

    def test_start_to_game_won_in_every_rescue_order(self):
        run = self.run_route()
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        out = run.stdout
        self.assertIn("a30 full route: passed", out)
        self.assertNotIn("skipped", out)
        for order in ("cliff, rubble, river", "river, cliff, rubble", "rubble, river, cliff"):
            line = [l for l in out.splitlines() if l.startswith(f"a30 full route ({order})")]
            self.assertTrue(line, order)
            self.assertIn("game_won at", line[0])
            self.assertIn(" 0 failed", line[0])   # every marine sent to a vehicle sat

    def test_mission_first_ends_with_the_pelican(self):
        """The user's stall: after the six waves of mission_first the Pelican never came. The route must create foehammer_first, fly its recordings 51, 52, 53 in order and END the track,
        three times (the three orders), with no unit left hanging in the air."""
        run = self.run_route()
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        lines = [l for l in run.stdout.splitlines() if l.startswith("  mission_first:")]
        self.assertEqual(3, len(lines), run.stdout)
        for line in lines:
            self.assertIn("track ended", line)
            self.assertIn("0 left hanging", line)

    def test_legacy_package_stalls_when_a_ship_unit_hangs_in_the_air(self):
        """Regression pin. With the old package (wave 2: 11 units, 8 seats) and units that a ship has no seat for left where they are (the port has no actor gravity), mission_first waits
        on `(> 3 (ai_living_count first_wave))` for ever (no timeout in the script) and the Pelican is never created. This is what the user's dev image did."""
        with tempfile.TemporaryDirectory() as folder:
            run = self.run_route(self.legacy_package(folder), ROUTE_NO_OVERFLOW_ERASE="1")
        self.assertNotEqual(run.returncode, 0)
        self.assertIn("Pelican created at -1 (-1 never)", run.stdout)   # the Pelican was never created ...
        self.assertIn("track NOT ended", run.stdout)                    # ... mission_first never ended ...
        self.assertIn("4 left hanging", run.stdout)                     # ... because 4 units hang in the air (wave_2: 3, spawns 22 23 24 of n 11; lz_search: 1 elite, spawn 74 of n 9)
        self.assertNotIn("a30 full route: passed", run.stdout)

    def test_legacy_package_is_saved_by_the_overflow_rule_alone(self):
        """The level's rule (vehicle_ride_overflow: a unit a flying ship has no seat for is erased) is enough on its own, the package fix is the OpenCE count."""
        with tempfile.TemporaryDirectory() as folder:
            run = self.run_route(self.legacy_package(folder))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("4 unit(s) a flying ship had no seat for: 4 erased, 0 left hanging", run.stdout)

    def test_shipped_package_has_no_ship_with_units_hanging_in_mission_first(self):
        run = self.run_route(ROUTE_NO_OVERFLOW_ERASE="1")   # no overflow rule: the first area is fine, the shipped package gives wave 2 only 6 units
        lines = [l for l in run.stdout.splitlines() if l.startswith("  mission_first:")]
        self.assertTrue(lines, run.stdout)
        for line in lines:
            self.assertIn("track ended", line)
            self.assertIn("0 left hanging", line)


if __name__ == "__main__":
    unittest.main()
