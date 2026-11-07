"""The lift carry (her blocker report, c10 c10_exteriora, device lift_a: the Chief bounced on the descending platform and fell through).

OpenCE keeps a biped on an elevator platform: a biped whose collision touched a machine of an elevator definition remembers it for 60 ticks (bipeds.c :3003-3030, :4000-4010) and
the machine translates every such biped by its elevator node's displacement each tick (device_machines.c :304-345). The port had no carry, so a platform that descends faster than
gravity pulls left the rider in the air; he landed on it at several wu/s, took FALL damage and bounced. src/elevator.h is the rule, level.c lift_contact / lift_carry /
devices_refresh_poses apply it; tests/elevator_test.c includes that block of level.c as it is, over stand-ins for the model and the pose, and rides the platform down and up.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc")


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class WiringTests(unittest.TestCase):
    def test_the_rule_is_applied_in_the_frame_order(self):
        level = read("src/level.c")
        self.assertIn('#include "elevator.h"', level)
        frame = level[level.index("lift_contact(feet,"):]
        frame = frame[:frame.index("stuck_watch_doors();")]
        order = [frame.index(x) for x in ("lift_contact(", "devices_update(&devices,dt,list,listed)", "devices_refresh_poses(0);", "lift_carry(cam,feet);")]
        self.assertEqual(order, sorted(order))   # contact before the devices move, the carry after their poses
        self.assertIn("elevator_clear(&player_lift);", level)
        restore = level[level.index("devices=checkpoint.doors;weapon=checkpoint.weapon;"):][:400]
        self.assertIn("elevator_clear(&player_lift);", restore)   # the 60 tick memory is not in the snapshot

    def test_header_constants(self):
        header = read("src/elevator.h")
        self.assertIn("#define ELEVATOR_STICKY_TICKS 60", header)   # bipeds.c :4008
        # her rule 2026-11-06 (d40 The Maw pistons): carried only while STANDING on the top, never from above, below or beside
        self.assertIn("#define ELEVATOR_TOP_BELOW 0.05f", header)      # the radius ring (d40 piston heads: walkway 0.10 under the top beside the box end)
        self.assertIn("#define ELEVATOR_TOP_BELOW_IN 0.25f", header)   # over the box itself: c10 lift_a's floor 0.20 under the bounds top (rim), F-LIFT-TOP-ONLY
        self.assertIn("#define ELEVATOR_TOP_ABOVE 0.35f", header)
        self.assertIn("if (elevator_over(feet_bottom, 0.0f, world_lo, world_hi)) return ELEVATOR_TOP_BELOW_IN;", header)
        self.assertIn("below >= 0.0f && feet_bottom[2] >= world_hi[2] - below && feet_bottom[2] <= world_hi[2] + ELEVATOR_TOP_ABOVE", header)
        self.assertIn("elevator_still_riding", header)
        self.assertNotIn("world_lo[2] - 0.2f", header)   # the old bounds test (whole box, underside included)

    def test_standing_on_the_top_is_the_only_carry(self):
        level = read("src/level.c")
        self.assertIn("lift_contact(feet,campaign_mode && walk_mode && !cinema_mode && !gameplay.player.dead && player_vehicle<0 && grounded)", level)   # the sole, grounded
        self.assertIn("if(elevator_carries(&player_lift,(int)id) && lift_rider_over(id,feet_bottom,d))", level)   # the memory does not drag him from beside or below
        self.assertIn("if(amove_on() && amove_airborne((unsigned)s)) continue;", level)   # an actor in the air is not carried
        self.assertIn("DEPARTURE", read("src/elevator.h"))


@unittest.skipUnless(CC, "host gcc not installed")
class HostTests(unittest.TestCase):
    def test_a_rider_goes_down_and_up_with_the_lift(self):
        level = read("src/level.c")
        start = level.index("/* ELEVATORS (src/elevator.h")
        end = level.index("/* object_create / object_destroy (hs_library_external.c:446")
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "level_elevator_block.h").write_text(level[start:end], encoding="utf8")
            exe = Path(tmp) / "elevator_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-variable", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", tmp, str(ROOT / "tests/elevator_test.c"),
                            str(ROOT / "src/devices.c"), str(ROOT / "src/collision.c"), str(ROOT / "src/gameplay.c"), str(ROOT / "src/weapon.c"),
                            str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, env=dict(os.environ, TEMP=tmp, TMPDIR=tmp))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("elevator: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
