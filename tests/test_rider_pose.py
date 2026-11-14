"""F-RIDER-JERK (b30 boot 2026-11-05: the Pelican's riders jerk, not attached): the seats' cached posed frames are keyed by seat_pose_frame, and vehicles_frame must bump it right after the
vehicles step, so a rider drawn after the step takes the hull's pose of THIS tick (OpenCE objects.c object_attach_to_marker: the child follows the parent's node matrix of the same tick).
Source pin: tests/test_vehicle_draw.py stubs seat_pose_invalidate, so nothing else pinned the call."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class RiderPose(unittest.TestCase):
    def test_invalidate_after_the_step(self):
        step = LEVEL.index("vehicles_advance(&vehicles, &vehicle_defs, &world, vehicle_ctl, focus, dt, &vehicle_accum, &traces);")
        call = LEVEL.index("seat_pose_invalidate();", step)
        self.assertLess(call - step, 400)   # the next statement, before anything reads a seat pose
        self.assertIn("static void seat_pose_invalidate(void) { seat_pose_frame++; }", LEVEL)

    def test_the_cache_is_keyed_by_that_frame(self):
        self.assertIn("seat_pose[k].frame == seat_pose_frame && seat_pose[k].vi == vi", LEVEL)


if __name__ == "__main__":
    unittest.main()
