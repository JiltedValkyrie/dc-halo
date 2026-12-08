"""The player flies the Banshee (src/vehicle.c player_fighter_pass; FEATURE_GAPS "Vehicles" 5; c40 / d20 / d40 / b40).

tests/banshee_player_test.c over the built c40 vehicles.bin: speed seek to the tag's maximum, the turn toward the look vector, a hover at zero throttle, the fall after the player
leaves. Run from PowerShell (host gcc and its DLLs, LEADAGENT section 5)."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C40 = ROOT / "assets_build" / "c40"
CC = shutil.which(os.environ.get("CC", "gcc"))
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-ffast-math",
        "-Dmemalign(a,n)=malloc(n)"]


@unittest.skipUnless(CC and (C40 / "vehicles.bin").exists() and (C40 / "campaign/inventory.json").exists(), "c40 vehicles.bin not built or no host compiler")
class PlayerFlightTests(unittest.TestCase):
    def test_flight(self):
        names = [n["name"] for n in json.loads((C40 / "campaign/inventory.json").read_text())["object names"]]
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "banshee_player_test.exe"
            build = subprocess.run([CC, *BASE, str(ROOT / "tests/banshee_player_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(C40 / "vehicles.bin"), str(names.index("ban_plat1_a"))], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("banshee player flight: passed", run.stdout)

    def test_source_rules(self):
        src = (ROOT / "src" / "vehicle.c").read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))
        self.assertIn("player_fighter_pass(vs, defs, ctl, world);", src)
        start = src.index("static void player_fighter_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_control_t ctl[VEHICLE_MAX], const vehicle_world_t *world) {")
        body = src[start:src.index(chr(10) + "}" + chr(10), start)]
        for needle in ("t->vehicle_type != 5", "v->driver == 0", "fly_step(v, t,", "VEH_F_PLAYER_FLOWN", "v->pilot = VEH_PILOT_LOST"):
            self.assertIn(needle, body)


if __name__ == "__main__":
    unittest.main()
