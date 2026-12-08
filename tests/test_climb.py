"""The player climbing onto things (her report: jumping on top of things must work as in CE).

There is no step-up code in the port: collision_move_pill's sphere / edge cylinder features (src/bipmove.c, OpenCE physics/collisions.c:1560) roll a walker over a lip, and the jump is
the tag's 2.1 wu/s under gravity 3.2087 (apex 0.69 wu). tests/climb_test.c runs level.c's player pipeline (pm_desired, pm_velocity_step, the jump, amove_player_step_aim at 30 Hz)
into a box of every height 0.10 .. 1.00 wu in a hand built room: a walk into it, a standing jump from several gaps, a running jump from eleven take-off distances.
Measured 2026-10-30 (tag feel): walking climbs 0.10 only (the lip rule bipmove_test pins against the compiled OpenCE function); a standing or running jump lands on top of a box up to
0.70 wu and not on 0.80; the pre-tags feel (jump 1.4, instant acceleration) managed 0.30."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which(os.environ.get("CC", "gcc"))
PHYS_DIR = ROOT / "assets_build/c10"
HEIGHTS = (10, 20, 30, 40, 50, 60, 70, 80, 90, 100)


@unittest.skipUnless(CC and (PHYS_DIR / "tags.pak").exists(), "host gcc or the c10 tag pack missing")
class Climb(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import bipmove_fixtures as fx
        import collision_features as cf
        cls.tmp = tempfile.TemporaryDirectory()
        d = Path(cls.tmp.name)
        phys = cf.build_phys(PHYS_DIR)[0]
        for c in HEIGHTS:
            b = fx.room_scene(half=7.0, solid=((1, -6.5, 0), (6.5, 6.5, c / 100)), height=4.0).sbsp()
            nn, npl = len(b.n3), len(b.pl)
            data, _ = cf.encode(cf.build_model(b), nn, npl, phys)
            nodes = b.n3.astype("<u4").tobytes()
            (d / f"step_{c:02d}.dcc").write_bytes(b"DCCB" + struct.pack("<III", 3, nn, npl) + nodes + b"\0" * (-len(nodes) % 16) + b.pl.astype("<f4").tobytes() + struct.pack("<4I", 0, 0, 0, 0))
            (d / f"step_{c:02d}.dcm").write_bytes(data)
        cls.exe = d / "climb.exe"
        subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/climb_test.c"), str(ROOT / "src/actor_mover.c"), str(ROOT / "src/bipmove.c"), str(ROOT / "src/collision.c"),
                        str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def rows(self, old):
        env = dict(os.environ)
        env.pop("CLIMB_OLD", None)
        if old: env["CLIMB_OLD"] = "1"
        run = subprocess.run([str(self.exe), self.tmp.name] + [str(h) for h in HEIGHTS], capture_output=True, text=True, env=env)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        out = {}
        for line in run.stdout.splitlines():
            if line.startswith("h "):
                p = line.split()
                out[round(float(p[1]) * 100)] = dict(walk=p[3] == "Y", stand=p[5] == "Y", run=int(p[-1].split("/")[0]))
        return out

    def test_tag_feel_jumps_onto_boxes_up_to_seven_tenths(self):
        rows = self.rows(False)
        for h in (10, 20, 30, 40, 50, 60, 70):
            self.assertTrue(rows[h]["stand"], f"standing jump onto {h} cm")
            self.assertEqual(rows[h]["run"], 11, f"running jump onto {h} cm")
        for h in (80, 90, 100):
            self.assertFalse(rows[h]["stand"] or rows[h]["run"], f"{h} cm is higher than the jump")
        self.assertTrue(rows[10]["walk"])
        self.assertFalse(any(rows[h]["walk"] for h in HEIGHTS if h > 10))   # the lip rule: a walker climbs only the low lip

    def test_the_pre_tag_feel_stopped_at_three_tenths(self):
        rows = self.rows(True)
        self.assertTrue(all(rows[h]["stand"] for h in (10, 20, 30)))
        self.assertFalse(any(rows[h]["stand"] or rows[h]["run"] for h in (40, 50, 60, 70, 80)))


if __name__ == "__main__":
    unittest.main()
