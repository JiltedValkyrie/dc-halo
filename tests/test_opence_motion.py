"""Real local collision bridge, synthetic room/ramp; no live gameplay claim."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import bipmove_fixtures as fx
from tests import host_cc
ROOT = Path(__file__).resolve().parents[1]

class NativeMotion(unittest.TestCase):
    def test_real_local_and_remote_motion(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        include = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="native-motion-") as temp:
            dest = Path(temp)
            fx.room_scene().write(dest, "room")
            fx.ramp_scene(20).write(dest, "ramp")
            for mode, flags in host_cc.runnable(self, (("strict", []), ("fast", ["-ffast-math"]),
                                ("sanitize", ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"])), cc):
                exe = dest / (mode + ".exe")
                cmd = [host_cc.cc_for(flags, cc), "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                       "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE_WORLD_PROBE=1", "-Dmemalign(a,n)=malloc(n)",
                       "-Isrc", f"-I{include}", "tests/opence_motion_test.c", "src/bipmove.c",
                       "src/collision.c", "-lm", "-o", str(exe)]
                build = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True, timeout=120)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                for scene in ("room", "ramp"):
                    run = subprocess.run([str(exe), str(dest / (scene + ".dcc")),
                                          str(dest / (scene + ".dcm"))], text=True, capture_output=True, timeout=30)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("PASS local native movement", run.stdout)
                    print(mode, scene, run.stdout.strip())