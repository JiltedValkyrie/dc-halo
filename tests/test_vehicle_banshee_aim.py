"""9c BANSHEE_AIM: the AI Banshee pilot's bolts go at its target (OpenCE ai/actor_combat.c:1093 actor_aim_projectile, via items/weapons.c:2534), within 30 degrees
of the hull's forward (`ai weapon cannot rotate`, actor_combat.c:418-428); a player pilot keeps the marker's forward (weapons.c:2497-2502).
tests/vehicle_banshee_aim_test.c on the built b40 / c40 (skipped without them) prints the misses now vs before and checks the clip and the player's rule.
Nothing here touches a user directory: the harness lives in a temporary directory and assets_build is only read.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "host compiler unavailable")
class BansheeAimTests(unittest.TestCase):
    def run_map(self, name):
        built = ROOT / "assets_build" / name
        if not all((built / f).exists() for f in ("vehicles.bin", "weapons.bin")):
            self.skipTest(f"{name} not built")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "vehicle_banshee_aim_test"
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                                "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/vehicle_banshee_aim_test.c"),
                                *[str(ROOT / "src" / s) for s in ("vehweapon.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
                run = subprocess.run([str(exe), str(built)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout[-3000:] + run.stderr)
                self.assertIn(" 0 failures", run.stdout)
        return run.stdout

    def test_b40(self):
        out = self.run_map("b40")
        self.assertIn("Banshee bolts: worst miss now 0.00 wu", out)
        self.assertIn("a target 60 deg off: the bolt leaves 30.0 deg off the nose", out)

    def test_c40(self):
        self.run_map("c40")


class WiringTests(unittest.TestCase):
    def test_the_pilot_hands_its_target_to_the_shot(self):
        level = (ROOT / "src/level.c").read_text()
        start = re.search(r"\nstatic void vehicle_guns_frame\(float dt\) \{", level).start()
        body = level[start:level.index("\n}\n", start)]
        pilot = body[body.index("the AI pilot of a fighter"):]
        self.assertIn("f.ai = held != 0;", pilot)
        self.assertIn("memcpy(f.ai_target, target, 12);", pilot)


if __name__ == "__main__":
    unittest.main()
