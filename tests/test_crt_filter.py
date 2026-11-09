"""#155 VIDEO FILTER (Halo: DCE DEPARTURE, a DCE addition; Gouache's locked v2): OFF / CRT (FLATSCREEN) / CRT (DAD'S TV), drawn last in the translucent list over the game
and the menus (src/crt_filter.h / .c), nothing at OFF. Host test of the texels and the wiring pins."""
import unittest

from test_depth_cues import LEVEL, ROOT, build_and_run, function

SRC = ROOT / "src"


class HostTests(unittest.TestCase):
    def test_texels(self):
        self.assertIn("crt_filter_test: ok", build_and_run("crt_filter_test.c", []))


class WiringTests(unittest.TestCase):
    def setUp(self):
        self.c = (SRC / "crt_filter.c").read_text(encoding="utf-8")

    def test_off_draws_nothing_and_takes_no_vram(self):
        draw = function("crt_filter_draw", self.c)
        self.assertTrue(draw.split("{", 1)[1].lstrip().startswith("if (!crt_mode || !line_make()) return;"))   # OFF: before any texture is made
        self.assertIn("if (crt_mode != 2 || !corner_make()) return;", draw)   # the corner mask: DAD'S TV only
        self.assertNotIn("pvr_mem_malloc", function("crt_filter_set", self.c))

    def test_pvr_native_no_frame_copy(self):
        for text in ("pvr_render_to_texture", "pvr_scene_begin_txr", "pvr_scene_finish"):
            self.assertNotIn(text, self.c)
        self.assertEqual(self.c.count("quad(&line_hdr,"), 1)
        self.assertEqual(self.c.count("quad(&haze_hdr,"), 4)
        self.assertEqual(self.c.count("quad(&corner_hdr,"), 4)
        self.assertIn("c.blend.dst = PVR_BLEND_ONE;", function("line_make", self.c))   # the haze is added, never a vignette

    def test_drawn_last_over_game_and_menus(self):
        frame = LEVEL[LEVEL.index("    profile_overlay_draw();   /* the achievement toast and the SAVING corner"):]
        self.assertLess(frame.index("crt_filter_draw("), frame.index("pvr_list_finish();"))
        scene = (SRC / "scene.c").read_text(encoding="utf-8")
        i = scene.index("crt_filter_draw(")
        self.assertLess(scene.index('quad(&ui_header,SX(0),0,640*x_squeeze,480'), i)
        self.assertLess(i, scene.index("pvr_scene_finish();", i))
        self.assertIn("crt_filter_set(video->crt_filter);", function("video_apply_options"))

    def test_every_pvr_start_forgets_the_textures(self):
        self.assertIn("crt_filter_forget();", function("level_pvr_start"))
        self.assertIn("crt_filter_forget();", function("menu_pvr_start"))
        main = (SRC / "main.c").read_text(encoding="utf-8")
        self.assertEqual(main.count("crt_filter_forget();"), 2)   # wide_live_test's two PVR starts (main()'s first one: nothing made yet)
        self.assertEqual(main.count("crt_filter_set("), 2)   # the front end's two scene_render callers


if __name__ == "__main__":
    unittest.main()
