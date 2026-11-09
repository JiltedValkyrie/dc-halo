"""#150 (her b8: d40 x70's sun flare shows through the bomber's hull): a cutscene with no collision (the cine path of level.c draw_sun) hides the flare chain
while the sun ray from the camera passes through a big drawn object's model box (OpenCE draws a flare only while sun pixels pass the depth test,
rasterizer_lights.c:960). The F-X70-COCKPIT-FLARE windows stay (tests/test_cine_camera_cut.py)."""
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src"


class CineSunOcclusion(unittest.TestCase):
    def setUp(self):
        self.level = (SRC / "level.c").read_text(encoding="utf-8")

    def test_box_test(self):
        i = self.level.index("static int cine_sun_blocked(const float d[3]) {")
        body = self.level[i:i + 1800]
        self.assertIn("#define CINE_SUN_MIN_WU 1.0f", self.level)
        self.assertIn("if (pl->hidden || pl->absent || (pl->nodraw && !cinema_mode)) continue;", body)
        self.assertIn("if (m->radius * s < CINE_SUN_MIN_WU) continue;", body)
        self.assertIn("const shz_vec3_t col = shz_vec3_init(pl->r[k], pl->r[3 + k], pl->r[6 + k]);", body)   # row major r: its transpose takes world to model
        self.assertIn("const float a = (m->lo[k] - o) * iv, b = (m->hi[k] - o) * iv;", body)

    def test_only_the_cine_path_and_after_the_cockpit_windows(self):
        cockpit = self.level.index("if (cine && map_current() == 9u && cinematic_x70_cockpit()) cine = 0;")
        fade = self.level.index("const float want = map_current() != MAP_A10 && cine_sun_blocked(d) ? 0.0f : 1.0f;")   # a10 identical by source (Parity P150)
        self.assertLess(cockpit, fade)
        self.assertIn("const int cine_cut = sun_cam_cut();", self.level)   # called every cine frame, a10 too
        self.assertIn("cine_sun_vis = map_current() == MAP_A10 || cine_cut ? want : want > cine_sun_vis ? shz_fminf(want, cine_sun_vis + 0.25f) : shz_fmaxf(want, cine_sun_vis - 0.25f);", self.level)   # a10: 1 at once, no stale fade
        self.assertIn("(cine ? cine_sun_vis : (float)sun_occ.visibility * (1.0f / 255.0f)) * share", self.level)


if __name__ == "__main__":
    unittest.main()
