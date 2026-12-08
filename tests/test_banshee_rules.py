"""VEHICLES B piece 2: the AI Banshee's combat flight checked tick by tick against the OpenCE rules (tests/banshee_rules_test.c; docs/archive/feature/VEHICLES.md
"Banshee combat and damage" and "Banshee combat rules harness"). Built twice (strict and fast math, as tests/test_banshee.py), run on the real a30 vehicles.bin.
Nothing here touches a user directory: the harness lives in a temporary directory; assets_build is only read.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
A30 = ROOT / "assets_build" / "a30"
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]
FAST = ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists(), "needs a host gcc and the built a30 vehicles")
class RulesTests(unittest.TestCase):
    def test_every_transition_follows_its_rule(self):
        env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as tmp:
            for name, extra in (("strict", []), ("fast", FAST)):
                exe = Path(tmp) / f"banshee_rules_{name}.exe"
                subprocess.run([CC, *BASE, *extra, str(ROOT / "tests/banshee_rules_test.c"), "-lm", "-o", str(exe)], cwd=ROOT, env=env, check=True)
                run = subprocess.run([str(exe), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin")], cwd=ROOT, env=env, capture_output=True, text=True)
                print(f"\n[{name}]\n{run.stdout}")
                self.assertEqual(run.returncode, 0, name + "\n" + run.stdout + run.stderr)
                self.assertIn(" 0 failures", run.stdout, name)
                self.assertIn("UNPROVEN", run.stdout, name)


if __name__ == "__main__":
    unittest.main()
