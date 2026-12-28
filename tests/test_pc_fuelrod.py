"""Host unit tests for src/pc_fuelrod.c (Halo CE PC Fuel Rod Gun parity).

Builds tests/pc_fuelrod_test.c with src/pc_fuelrod.c on the host and runs it.
Run: python -m unittest tests.test_pc_fuelrod"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HIDDEN = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def compiler_env(cc):
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = os.path.dirname(cc)
    return env


class PcFuelRodTests(unittest.TestCase):
    def test_fuelrod_physics_fx_and_ballistics(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc and os.name == "nt":
            cand = Path("C:/msys64/mingw64/bin/gcc.exe")
            if cand.exists():
                cc = str(cand)
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "pc_fuelrod_test.exe"
            subprocess.run(
                [
                    cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-DDCE_MULTIPLAYER=1",
                    "-I", str(ROOT / "src"),
                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"),
                    str(ROOT / "tests/pc_fuelrod_test.c"),
                    str(ROOT / "src/pc_fuelrod.c"),
                    "-lm", "-o", str(exe),
                ],
                check=True,
                creationflags=HIDDEN,
                env=compiler_env(cc),
            )
            out = subprocess.run([str(exe)], capture_output=True, text=True, cwd=d,
                                 creationflags=HIDDEN)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("pc_fuelrod_test: ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
