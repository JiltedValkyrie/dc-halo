"""The player's walking model from the tags (src/player_motion.h, OpenCE bipeds.c :3775-3864): the host test and the wiring pins."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class PlayerMotion(unittest.TestCase):
    def test_host_model(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc: self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "pm.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/player_motion_test.c"), str(ROOT / "src/bipmove.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("PASS", run.stdout)

    def test_level_uses_the_tags(self):
        self.assertIn("amove_player_tags(&pm_info, &pm_kind)", LEVEL)
        self.assertIn("pm_velocity_step(walk_vel, desired, grounded ? accel : pm_accel_air(&pm_info), dt);", LEVEL)
        self.assertIn("fall_speed = pm_tags ? -pm_jump_speed(&pm_kind) * (1.0f - pm_info.stun_turning_penalty * gameplay.player.body_stun) : -1.4f;", LEVEL)
        self.assertIn("pm_can_jump(grounded_ticks, land_freeze > 0.0f)", LEVEL)
        self.assertEqual(2, LEVEL.count("land_freeze=pm_landing_seconds(&pm_kind,impact)"))
        self.assertIn("const float pitch_limit = walk_mode ? 1.4922565f : 1.4f;", LEVEL)


if __name__ == "__main__":
    unittest.main()
