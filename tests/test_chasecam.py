"""Observer smoothing between the first person and the chase view: host test of src/chasecam.c and the level.c wiring; no assets needed."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def level():
    return (ROOT / "src/level.c").read_text(encoding="utf8").replace("\r\n", "\n")


def function(text, signature):
    start = text.index(signature)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


class ChaseCamTests(unittest.TestCase):
    def run_c(self, flags):
        if not CC:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/chasecam_test.c"), str(ROOT / "src/chasecam.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn("FAIL", run.stderr)
        self.assertIn("0 failures", run.stdout)

    def test_recurrence_strict(self):
        self.run_c([])

    def test_recurrence_on_the_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def test_level_wiring(self):
        text = level()
        frame = function(text, "static void chase_camera_frame(float dt)")
        self.assertIn("vehicle_camera_command(", frame)          # following_camera_update's command
        self.assertIn("vehicle_camera_place(", frame)            # observer_postcheck
        self.assertIn("chasecam_update(&chase_cam, dt, seated, crouched, &cmd, &out)", frame)
        self.assertIn("chasecam_foot(&chase_cam, cam)", frame)   # the first person pose a boarding starts from
        self.assertIn("VEHICLE_CTL_CROUCH | VEHICLE_CTL_JUMP", frame)   # the crouch modifier or jump control drives the 0.5 s offset timer
        self.assertIn("chasecam_reset(&chase_cam)", frame)       # a scripted or dead camera cuts the observer
        # the frame runs after the dead camera and before render(); render draws the chase view first, dead camera second
        self.assertLess(text.index("script_dead_camera_frame(dt); }   /* M4"), text.index("chase_camera_frame(dt);  /* P-B4"))
        self.assertLess(text.index("chase_camera_frame(dt);  /* P-B4"), text.index("    }\n    memcpy(saved_cam"))
        render = function(text, "static void render(void)")
        self.assertLess(render.index("chase_view_on"), render.index("dead_view_on"))
        self.assertIn("memcpy(cam,chase_view_pos,sizeof(cam));", render)
        self.assertIn("if(chase_view_seated) {", render)         # the on-foot field stays during the ease back
        # the first person weapon stays hidden for the pause, as director_get_perspective keeps perspective 1
        self.assertIn("player_vehicle >= 0 || chasecam_busy(&chase_cam) || (firefight_mode && chase_view_on) || zoom_level >= 0)", text)
        # a revert, a death, a BSP unload and the level exit clear the ease
        self.assertIn("chasecam_reset(&chase_cam);", function(text, "static void player_death_reset(void) {"))

    def test_no_libm_math_in_the_new_glue(self):
        frame = function(level(), "static void chase_camera_frame(float dt)")
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fabsf)\(", frame))
        src = (ROOT / "src/chasecam.c").read_text(encoding="utf8")
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|powf|fabsf|sin|cos|sqrt)\(", src))   # scalar polynomials only: SH4ZAM has no equivalent


if __name__ == "__main__":
    unittest.main()
