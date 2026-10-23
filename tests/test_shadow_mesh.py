"""Mesh shadow volumes (src/shadow_mesh.c, OBJECT SHADOWS WORLD SERIES; docs/CAMPAIGN_PRESENTATION.md "World Series shadows"): the portable weld, lit
triangles, walls and extrusion on the host, and the level.c wiring."""
import unittest

from test_depth_cues import LEVEL, ROOT, build_and_run, function


class HostTests(unittest.TestCase):
    def test_shadow_mesh(self):
        self.assertIn("shadow_mesh_test: ok", build_and_run("shadow_mesh_test.c", ["shadow_mesh.c", "shadow.c"]))


class WiringTests(unittest.TestCase):
    def test_value_and_tables(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("VIDEO_SHADOW_WORLD_SERIES 11", menu_h)
        self.assertIn("VIDEO_SHADOW_COUNT 12", menu_h)
        self.assertIn("video_shadow_mesh[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 }", menu_c)
        self.assertIn("WORLD SERIES", (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))   # video_row_text, menu_draw.c

    def test_collected_at_the_hero_and_sent_with_the_volumes(self):
        regions = function("draw_regions")
        self.assertIn("ws_cur", regions)   # the far mesh walk
        capture = function("ws_capture")
        for text in ("draw_regions(m, 1, 0,", "sm_light(", "shadow_dir"):
            self.assertIn(text, capture)
        send = function("ws_send")
        for text in ("sm_extrude(", "near_z", "sv_emit("):
            self.assertIn(text, send)
        volumes = function("draw_shadow_volumes")
        self.assertIn("ws_send(", volumes)
        self.assertIn("sv_pick_nodes", function("shadow_hero_capture"))   # the limb prisms stay as the fallback

    def test_credit_and_no_foreign_code(self):
        header = (ROOT / "src/shadow_mesh.h").read_text(encoding="utf-8")
        self.assertIn("John Brooks", header)
        self.assertIn("his code is not in this", header)
        # constants of the shared source (apex 1e8, the 0.998 push, the 0.41 / 0.45 tint) are not carried over
        code = (ROOT / "src/shadow_mesh.c").read_text(encoding="utf-8") + header
        for text in ("100000240", "0.998", "0.41", "KMY_", "Ren_"):
            self.assertNotIn(text, code)

if __name__ == "__main__":
    unittest.main()
