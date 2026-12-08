"""Native object identity and ammo corrections through the real weapon machine."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SH4ZAM = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))


class NativeWeapons(unittest.TestCase):
    def run_fixture(self, flags=()):
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "opence_weapons.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_CHUPATHINGY_POC=1", *flags,
                            "-I", str(ROOT / "src"), "-I", str(SH4ZAM / "include"),
                            str(ROOT / "src/weapon.c"), str(ROOT / "src/net/opence_weapons.c"),
                            str(ROOT / "tests/opence_weapons_test.c"), "-lm", "-o", str(exe)],
                           check=True, timeout=90)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("opence_weapons: 0 failures", run.stdout)
        print(run.stdout.strip())

    def test_native_object_machine(self):
        self.run_fixture()

    def test_fast_math_native_object_machine(self):
        self.run_fixture(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


if __name__ == "__main__":
    unittest.main()
