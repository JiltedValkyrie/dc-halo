"""A cutscene shot's cut and drift (retail `camera_set a 0`, `camera_set b N` on one tick, every map: x70, c40, b40 ...) reach level.c's camera observer in one frame; it jumps to a
first (cinematic_frame_t.camera_cut), then eases to b from there. Her d40 x70 boot 2026-11-05: "all of the camera movements have interpolation between them". a10 keeps its observer scope."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


class CameraCut(unittest.TestCase):
    def test_the_frame_carries_the_cut(self):
        header = (SRC / "cinematic.h").read_text(encoding="utf-8")
        self.assertIn("uint32_t camera_cut_serial;", header)
        self.assertIn("float camera_cut[7];", header)
        code = (SRC / "cinematic.c").read_text(encoding="utf-8")
        self.assertIn("if (e->value[7] <= 0.0f && frame.focus_object == UINT32_MAX) { frame.camera_cut_serial = frame.camera_serial;", code)
        self.assertIn("else if (frame.focus_object != UINT32_MAX) frame.camera_cut_serial = 0;", code)

    def test_level_jumps_to_the_cut_before_the_drift_and_never_on_a10(self):
        level = (SRC / "level.c").read_text(encoding="utf-8")
        m = re.search(r"if\(map_current\(\)!=MAP_A10 && !rel && frame->camera_cut_serial>cine_obs_serial && frame->camera_cut_serial!=frame->camera_serial\) \{.*?"
                      r"cam_observer_reset\(&cine_obs\);.*?cam_observer_command\(&cine_obs,&cut,0\.0f,0\);\s*\}\s*"
                      r"if\(\(frame->camera_serial!=cine_obs_serial", level, re.S)
        self.assertIsNotNone(m, "the cut jump sits before the drift command")

    def test_sun_flare_headers_follow_their_textures(self):
        level = (SRC / "level.c").read_text(encoding="utf-8")
        i = level.index("static int sun_flare_ready(void) {")
        body = level[i:level.index("pvr_poly_compile(&sun_flare_hdr[i], &c);", i)]
        self.assertIn("sun_flare_epoch == entry_epoch", body)
        self.assertIn("textures[sun_flare_entry[i]].mem == sun_flare_mem[i]", body)
        self.assertIn("entries[sun_flare_entry[i]].side == sun_flare_side[i]", body)

    def test_x70_cockpit_shots_draw_no_flare(self):
        level = (SRC / "level.c").read_text(encoding="utf-8")
        self.assertIn("if (cine && map_current() == 9u && cinematic_x70_cockpit()) cine = 0;", level)
        i = level.index("static int cinematic_x70_cockpit(void) {")
        body = level[i:i + 900]
        self.assertIn("f->bsp != 9u", body)
        self.assertIn("101.47f", body)
        self.assertIn("101.97f", body)


if __name__ == "__main__":
    unittest.main()
