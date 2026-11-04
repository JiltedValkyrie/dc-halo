"""Remote humans use the production player mover with independent existing slots.

Synthetic collision BSPs, real actor_mover/bipmove/collision and no private assets.
Campaign/MP local-player traces must match with interleaved remote movement.
These host checks are not a network gameplay or Flycast demonstration.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
import bipmove_fixtures as fx  # noqa: E402


class HumanMover(unittest.TestCase):
    def test_player_physics_and_slot_ownership(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc, "host C compiler required")
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam"))
        self.assertTrue((sh4zam / "include/sh4zam/shz_sh4zam.h").is_file())
        with tempfile.TemporaryDirectory(prefix="mp-human-") as temp:
            directory = Path(temp)
            fx.room_scene().write(directory, "room")
            fx.ramp_scene(20).write(directory, "ramp")
            for fast in (False, True):
                outputs = []
                for multiplayer in (0, 1):
                    exe = directory / f"mover-{int(fast)}-{multiplayer}.exe"
                    flags = ["-ffast-math", "-Wno-nan-infinity-disabled"] if fast else []
                    cmd = [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                           f"-DDCE_MULTIPLAYER={multiplayer}", "-Dmemalign(a,n)=malloc(n)",
                           "-Isrc", f"-I{sh4zam / 'include'}",
                           "tests/mp_human_mover_test.c", "src/bipmove.c", "src/collision.c",
                           "-lm", "-o", str(exe)]
                    build = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    scenes = []
                    for scene in ("room", "ramp"):
                        run = subprocess.run([str(exe), str(directory / f"{scene}.dcc"),
                                              str(directory / f"{scene}.dcm")],
                                             cwd=ROOT, capture_output=True, text=True)
                        self.assertEqual(run.returncode, 0, f"{fast=} {multiplayer=} {scene}: " + run.stdout + run.stderr)
                        self.assertTrue(run.stdout.startswith("PASS local trace "), run.stdout)
                        print(f"mover fast={int(fast)} mp={multiplayer} {scene}: {run.stdout.strip()}")
                        scenes.append(run.stdout)
                    outputs.append(scenes)
                self.assertEqual(outputs[0], outputs[1], "remote physics changed the local trace or pool size")


if __name__ == "__main__":
    unittest.main()
