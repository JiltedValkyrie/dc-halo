"""The seated player's camera, yaw arc and exit gate (c10 opening ride: weird camera, a false 'press to exit' prompt).

OpenCE: director.c director_desired_perspective (a seat follows only with the third person camera flag; the Pelican's riders, flags 0x420, are first person), player_control.c
player_control_modify_desired_angles (the seat's yaw arc turns with the vehicle), bipeds.c biped_update (the action press), players.c player_input_enable (cinematic_start). tests/seat_view_test.c
checks src/seat_view.h; the wiring tests pin level.c to it."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


@unittest.skipUnless(CC, "no host compiler")
class Host(unittest.TestCase):
    def test_rules(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "seat_view.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"), str(ROOT / "tests/seat_view_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, run.returncode, run.stdout + run.stderr)
            self.assertIn("seat_view ok", run.stdout)


class Wiring(unittest.TestCase):
    def test_level_uses_the_rules(self):
        level = read("src/level.c")
        self.assertIn('#include "seat_view.h"', level)
        frame = level[level.index("static void vehicle_player_frame(float feet[3]) {"):]
        frame = frame[:frame.index("\n}\n")]
        self.assertIn("seat_exit_ok(", frame)   # the prompt is shown only when the press exits
        seated = level[level.index("static void vehicle_seated_input("):]
        seated = seated[:seated.index("\n}\n")]
        self.assertIn("seat_view_clamp_yaw(", seated)
        self.assertIn("seat_exit_ok(", seated)  # the press does nothing while input is off
        chase = level[level.index("static void chase_camera_frame(float dt) {"):]
        chase = chase[:chase.index("\n}\n")]
        self.assertIn("seat_view_follows(", chase)

    def test_cinematic_start_deletes_projectiles(self):
        self.assertIn("gameplay_projectiles_delete_all(&gameplay);", read("src/level.c"))   # cinematics.c:196
        self.assertIn("void gameplay_projectiles_delete_all(gameplay_t *g)", read("src/gameplay.c"))


if __name__ == "__main__":
    unittest.main()
