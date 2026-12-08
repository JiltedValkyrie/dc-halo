"""F125: the cyborg's jump from the port's constants gives OpenCE's height and air time (tests/jump_height_test.c). OpenCE units/bipeds.c biped_jump (translational_velocity = the tag's jump_velocity,
0.07 wu a tick), physics/physics.c global_gravity 0.0035651792: apex about 0.69 wu, about 39 ticks. The JUMP serial row at a landing is the boot check of the same numbers."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class JumpHeight(unittest.TestCase):
    def test_apex_and_air_time(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or ("C:/msys64/mingw64/bin/gcc.exe" if Path("C:/msys64/mingw64/bin/gcc.exe").exists() else None)
        if not cc:
            self.skipTest("host gcc unavailable")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "jump.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/jump_height_test.c"), str(ROOT / "src/bipmove.c"), "-lm", "-o", str(exe)], check=True, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("jump_height_test: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
