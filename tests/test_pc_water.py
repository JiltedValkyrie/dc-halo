"""Host unit tests for src/pc_water.c / src/pc_water.h (Halo CE PC water, waterfall,
stream, Gephyrophobia chasm planar fog, and Ice Fields Fresnel / specular sheen).

Builds tests/pc_water_test.c with src/pc_water.c and src/ocean_water.c on the host.
Run: python -m unittest tests.test_pc_water
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT / "tests") not in sys.path:
    sys.path.insert(0, str(ROOT / "tests"))
import host_cc  # noqa: E402

HIDDEN = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def _compiler_env(cc):
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = os.path.dirname(cc)
    return env


class PcWaterTests(unittest.TestCase):
    def test_pc_water_deathisland_gephy_timberland_and_icefields(self):
        cc = host_cc.default_cc()
        if not cc:
            self.skipTest(host_cc.NO_COMPILER_REASON)
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "pc_water_test.exe"
            cmd = [
                cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                "-DDCE_MULTIPLAYER=1", "-DOCEAN_GALLERY=1", "-DWPN_PC_KINDS=2",
                "-I", str(ROOT / "src"),
                "-I", str(ROOT / "third_party/SH4DER-PVR/include"),
                "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"),
                str(ROOT / "tests/pc_water_test.c"),
                str(ROOT / "src/pc_water.c"),
                str(ROOT / "src/ocean_water.c"),
                "-lm", "-o", str(exe),
            ]
            done = subprocess.run(cmd, capture_output=True, text=True, creationflags=HIDDEN, env=_compiler_env(cc))
            self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True, cwd=d, creationflags=HIDDEN)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("pc_water_test: ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
