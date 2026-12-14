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
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))
        self.assertTrue((sh4zam / "include/sh4zam/shz_sh4zam.h").is_file())
        with tempfile.TemporaryDirectory(prefix="mp-human-") as temp:
            directory = Path(temp)
            fx.room_scene().write(directory, "room")
            fx.ramp_scene(20).write(directory, "ramp")
            level = (ROOT / "src/level.c").read_text(encoding="utf-8")
            begin = level.index("/* Host: one per guest, slot p is remote[p - 1].")
            online = level[begin:level.index("} mp_online_t;", begin) + len("} mp_online_t;")]
            begin = level.index("/* The guest's row on this host;")
            functions = [level[begin:level.index('#include "vmu_leaderboard.h"', begin)]]
            for name in ("mp_level_guest", "player_fall_damage", "mp_level_remote_stun", "mp_level_receive", "mp_level_poll", "mp_level_prediction_riding", "mp_level_remote_move", "mp_level_snapshot_players"):
                kind = "int" if name in ("mp_level_guest", "mp_level_prediction_riding") else "void"
                begin = level.index(f"static {kind} {name}(")
                # Skip the forward declaration for the poll.
                if level.index(";", begin) < level.index("{", begin):
                    begin = level.index(f"static {kind} {name}(", begin + 1)
                functions.append(level[begin:level.index("\n}\n", begin) + 3])
            template = (ROOT / "tests/mp_remote_level.inc").read_text(encoding="utf-8")
            (directory / "mp_remote_level_generated.h").write_text(
                template.replace("/* ONLINE_TYPE */", online).replace("/* LEVEL_FUNCTIONS */", "\n".join(functions)), encoding="utf-8")
            for fast in (False, True):
                outputs = []
                for multiplayer in (0, 1):
                    exe = directory / f"mover-{int(fast)}-{multiplayer}.exe"
                    flags = ["-ffast-math", "-Wno-nan-infinity-disabled"] if fast else []
                    net = ["src/net/mp_net_vehicles.c"] if multiplayer else []   # multiplayer ELF only
                    cmd = [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                           f"-DDCE_MULTIPLAYER={multiplayer}", "-Dmemalign(a,n)=malloc(n)", "-DMP_CRUMB(step)=((void)0)",
                           "-Isrc", f"-I{directory}", f"-I{sh4zam / 'include'}",
                           "tests/mp_human_mover_test.c", *net, "src/bipmove.c", "src/collision.c",
                           "-lm", "-o", str(exe)]
                    build = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    scenes = []
                    for scene in ("room", "ramp"):
                        run = subprocess.run([str(exe), str(directory / f"{scene}.dcc"),
                                              str(directory / f"{scene}.dcm")],
                                             cwd=ROOT, capture_output=True, text=True)
                        self.assertEqual(run.returncode, 0, f"{fast=} {multiplayer=} {scene}: " + run.stdout + run.stderr)
                        receipts = [line for line in run.stdout.splitlines() if line.startswith("PASS local trace ")]
                        self.assertEqual(len(receipts), 1, run.stdout)
                        print(f"mover fast={int(fast)} mp={multiplayer} {scene}: {run.stdout.strip()}")
                        scenes.append(receipts[0])
                    outputs.append(scenes)
                self.assertEqual(outputs[0], outputs[1], "remote physics changed the local trace or pool size")


if __name__ == "__main__":
    unittest.main()
