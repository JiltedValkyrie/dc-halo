"""c40 vehicle sections end to end on the host (tests/c40_route_test.c): the compiled c40 package, its dormant script woken, the player in the trigger volume, the real vehicle table.

For the two platform Banshee sections (docs/archive/feature/VEHICLES.md "c40 boot fixes"): e7_c makes ban_plat1_a, e53_a ban_plat2_a (ban_mid_a / e51_a is not run here). The script is woken and its stage gate reached by hand, so this proves "if woken". Each runs in the BSP the player stands in (the
platform BSPs c40_c2 = 12 and c40_b1 = 6 included: the VEHICLE_BSP_MARGIN fix), the vehicle must be made there and the player must be able to enter and leave its driver seat; in a BSP
the placement's mask does not hold nothing is made (the control). Run from PowerShell (the host gcc and its DLLs, LEADAGENT section 5)."""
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
# (script, trigger volume, vehicle, frames): e7_c waits for pulse_1_trigger, sleeps 120 + 150 ticks, then creates ban_plat1_a (and _b in co-op only)
ROUTES = (("e7_c", "pulse_1_trigger", "ban_plat1_a", 400, 270), ("e53_a", "pulse_2_trigger", "ban_plat2_a", 400, 1))   # the last: the least tick the create may come at (e7_c sleeps 120 + 150 after the trigger; e53_a creates it at once)


@unittest.skipUnless(CC and (C40 / "campaign/c40.dccp").exists() and (C40 / "vehicles.bin").exists() and (C40 / "campaign/inventory.json").exists(), "c40 package / vehicles.bin not built or no host compiler")
class C40RouteTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.exe = Path(cls.tmp.name) / "c40_route_test.exe"
        build = subprocess.run([CC, *BASE, str(ROOT / "tests/c40_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(cls.exe)], capture_output=True, text=True)
        assert build.returncode == 0, build.stderr
        cls.inv = json.loads((C40 / "campaign/inventory.json").read_text())
        cls.names = [n["name"] for n in cls.inv["object names"]]
        cls.bsps = [e["structure bsp"]["path"].split(chr(92))[-1] for e in cls.inv["structure bsps"]]
        cls.mask = {cls.names[p["name_index"]]: p["bsp_mask"] for p in json.loads((C40 / "vehicles.json").read_text())["model"]["placements"] if p["name_index"] >= 0}

    def run_route(self, script, volume, vehicle, bsp, frames, absent=False):
        args = [str(self.exe), str(C40 / "campaign/c40.dccp"), str(C40 / "vehicles.bin"), script, volume, str(self.names.index(vehicle)), str(bsp), str(frames)]
        if absent:
            args.append("--expect-absent")
        run = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("c40 route: passed", run.stdout)
        return run.stdout

    def test_the_platform_banshees_are_made_where_the_player_stands_and_can_be_entered(self):
        for script, volume, vehicle, frames, least in ROUTES:
            mask = self.mask[vehicle]
            for bsp in range(len(self.bsps)):
                if mask >> bsp & 1:
                    out = self.run_route(script, volume, vehicle, bsp, frames)
                    self.assertIn("entered and left by the player", out, f"{vehicle} in {self.bsps[bsp]}")
                    self.assertGreaterEqual(int(out.split(" at tick ")[1].split()[0]), least, f"{vehicle} came before its script's delay")
        # the platform BSPs themselves (the margin): c40_c2 for plat1, c40_b1 for plat2
        self.assertTrue(self.mask["ban_plat1_a"] >> self.bsps.index("c40_c2") & 1)
        self.assertTrue(self.mask["ban_plat2_a"] >> self.bsps.index("c40_b1") & 1)

    def test_a_bsp_the_mask_does_not_hold_makes_nothing(self):
        script, volume, vehicle, frames, _ = ROUTES[0]
        absent = next((b for b in range(len(self.bsps)) if not self.mask[vehicle] >> b & 1), None)
        if absent is None:
            self.skipTest("the mask holds every BSP")
        self.run_route(script, volume, vehicle, absent, frames, absent=True)


if __name__ == "__main__":
    unittest.main()
