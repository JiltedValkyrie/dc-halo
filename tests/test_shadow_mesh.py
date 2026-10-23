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
        self.assertIn("VIDEO_SHADOW_COUNT 13", menu_h)
        self.assertIn("video_shadow_mesh[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2 }", menu_c)
        self.assertIn("WORLD SERIES", (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))   # video_row_text, menu_draw.c

    def test_collected_at_the_hero_and_sent_with_the_volumes(self):
        regions = function("draw_regions")
        self.assertIn("ws_cur", regions)   # the far mesh walk
        capture = function("ws_capture")
        for text in ("draw_regions(m, 1, 0,", "sm_volumes(", "shadow_dir"):
            self.assertIn(text, capture)
        send = function("ws_send")
        for text in ("sm_screen_volume(", "sm_apex(", "near_z", "SM_PUSH", "sv_emit_screen("):
            self.assertIn(text, send)
        volumes = function("draw_shadow_volumes")
        self.assertIn("ws_send(", volumes)
        self.assertIn("sv_pick_nodes", function("shadow_hero_capture"))   # the limb prisms stay as the fallback

    def test_credit_and_derivation_labelled(self):
        # Derived from Brooks' Render.c with his permission (third_party/JBrooksBSI/NOTICE.md): the header says so and names the functions it follows;
        # no Katana / Blue Shift API is carried over (the PVR calls are KOS's).
        header = (ROOT / "src/shadow_mesh.h").read_text(encoding="utf-8")
        for text in ("DERIVED from John Brooks", "third_party/JBrooksBSI", "Ren_ShadowStrips", "used with permission by John Brooks"):
            self.assertIn(text, header)
        code = (ROOT / "src/shadow_mesh.c").read_text(encoding="utf-8")
        for text in ("KMY_", "kmChange", "_StFloatDec", "Draw_SetupStoreQ"):   # the header's comment names his flags; the code uses none
            self.assertNotIn(text, code)

if __name__ == "__main__":
    unittest.main()
