"""The player's sidestep over the real c10 floor at several frame times (her report: strafing outdoors is jerky, indoors and forward fine).

OpenCE steps the support rule, the ground plane and gravity once a 30 Hz tick. level.c fed the mover the whole frame's step in one call; at the 15 to 25 fps of the outdoor maps one
long step over uneven floor left the ground and landed again two to four times as often as the same walk at 30 Hz (every hop is a jerk of the step the camera follows).
level.c player_walk_bip now walks a long frame in pieces of at most one tick. tests/strafe_test.c runs level.c's pipeline (pm_desired, pm_velocity_step, amove_player_step_aim over the
map's collision) from many points of the c10 exterior, eight facings, strafing left, right and forward along the same line, at 33, 50, 66 and 100 ms frames."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
BSP = ROOT / "assets_build/c10/bsp"
START = ("-142.885", "-35.553", "38.571")   # c10 player start 0 (campaign inventory): the exterior floor


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Wiring(unittest.TestCase):
    def test_a_long_frame_is_walked_in_ticks(self):
        level = read("src/level.c")
        body = level[level.index("static int player_walk_bip(float feet[3]"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("unsigned pieces=(unsigned)shz_ceilf(dt*PM_TICKS-0.05f);", body)
        self.assertIn("if(pieces>4) pieces=4;", body)
        self.assertIn("amove_player_step_aim(&in,aiming,feet,&out)", body)
        self.assertIn("*impact=worst;", body)   # the hardest landing of the frame


@unittest.skipUnless(CC and (BSP / "c10_exteriora.dcm").exists(), "host gcc or the c10 bake missing")
class Host(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "strafe.exe"
        subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/strafe_test.c"), str(ROOT / "src/actor_mover.c"), str(ROOT / "src/bipmove.c"), str(ROOT / "src/collision.c"),
                        str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_strafe(self, dt, nosplit=False):
        env = dict(os.environ)
        env.pop("STRAFE_NOSPLIT", None)
        if nosplit:
            env["STRAFE_NOSPLIT"] = "1"
        return subprocess.run([str(self.exe), str(BSP / "c10_exteriora.dcc"), str(BSP / "c10_exteriora.dcm"), *START, "120", dt], capture_output=True, text=True, env=env)

    def test_every_frame_time_walks_smoothly(self):
        for dt in ("0.0333", "0.05", "0.066", "0.1"):
            with self.subTest(frame=dt):
                run = self.run_strafe(dt)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_the_old_long_step_is_what_failed(self):
        run = self.run_strafe("0.066", nosplit=True)
        self.assertNotEqual(run.returncode, 0, run.stdout)   # 2.8 ground changes a run at 66 ms, the limit is 1.6


if __name__ == "__main__":
    unittest.main()
