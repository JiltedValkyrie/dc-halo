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
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/player_motion_test.c"), str(ROOT / "src/bipmove.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("PASS", run.stdout)

    def test_level_uses_the_tags(self):
        self.assertIn("amove_player_tags(&pm_info, &pm_kind)", LEVEL)
        # #50: the mover clamps the body's own clipped velocity (bipeds.c :3033, :3840, :3848-3849); level.c no longer accelerates walk_vel itself
        self.assertNotIn("pm_velocity_step(walk_vel", LEVEL)
        self.assertIn("pm_limits[0] = accel; pm_limits[1] = pm_accel_air(&pm_info);", LEVEL)
        self.assertIn("player_walk_bip(feet, move, heading, aim_fwd, dt, head, &fall_speed, &grounded, &impact, pm_tags ? pm_limits : NULL, walk_vel)", LEVEL)
        self.assertIn("if(limits) { vel[0]=out.velocity[0];vel[1]=out.velocity[1]; }", LEVEL)
        # the jump recovery timer (bipeds.c :2234-2242, :1931, :4175): only the jump resets it, a landing does not, it starts at 127
        self.assertIn("grounded_ticks < PM_JUMP_TIMER_MAX) grounded_ticks += dt * PM_TICKS;", LEVEL)
        self.assertNotIn("grounded_ticks=0.0f", LEVEL)
        self.assertEqual(5, LEVEL.count("grounded_ticks = 0.0f"))   # local knock, online local impulse, local jump, remote impulse, remote lift carry (#77 added the lift pair)
        self.assertEqual(3, LEVEL.count("grounded_ticks=PM_JUMP_TIMER_MAX"))
        self.assertIn("fall_speed = pm_tags ? -pm_jump_speed(&pm_kind) * (1.0f - pm_info.stun_turning_penalty * gameplay.player.body_stun) : -1.4f;", LEVEL)
        self.assertIn("pm_can_jump(grounded_ticks, land_freeze > 0.0f)", LEVEL)
        self.assertEqual(2, LEVEL.count("land_freeze=pm_landing_seconds(&pm_kind,impact)"))
        self.assertIn("#define AIM_PITCH_LIMIT 1.4922565f", LEVEL)
        self.assertIn("return walk_mode ? AIM_PITCH_LIMIT : FLY_PITCH_LIMIT;", LEVEL)


if __name__ == "__main__":
    unittest.main()
