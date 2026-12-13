"""The marker frame of a projectile's attachment effect (src/fx.c fx_frame_from_forward, used by level.c proj_att_update).

Builds tests/proj_fx_test.c with src/fx.c on the host and runs it. Run: python -m unittest tests.test_proj_fx"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HIDDEN = getattr(subprocess, "CREATE_NO_WINDOW", 0)   # children run without a console window


def compiler_env(cc):
    """The compiler's own directory alone on PATH: the MSYS2 bin directories on a Git Bash PATH make the host gcc fail silently."""
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = os.path.dirname(cc)
    return env


class ProjectileFrameTests(unittest.TestCase):
    def test_frame_is_orthonormal_and_follows_the_flight(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "proj_fx_test.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/proj_fx_test.c"), str(ROOT / "src/fx.c"), "-lm", "-o", str(exe)], check=True, creationflags=HIDDEN,
                           env=compiler_env(cc))
            out = subprocess.run([str(exe)], capture_output=True, text=True, cwd=d, creationflags=HIDDEN)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("proj_fx_test: ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
