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
        self.assertTrue(draw.split("{", 1)[1].lstrip().startswith("if (!crt_mode) return;"))   # OFF: before any texture is made
        self.assertIn("if (!dads || !corner_make()) return;", draw)   # the corner mask: DAD'S TV only
        self.assertNotIn("pvr_mem_malloc", function("crt_filter_set", self.c))
        self.assertNotIn("pvr_mem_malloc", draw)

    def test_pvr_native_no_frame_copy(self):
        for text in ("pvr_render_to_texture", "pvr_scene_begin_txr", "pvr_scene_finish"):
            self.assertNotIn(text, self.c)
        self.assertEqual(self.c.count("quad(&haze_hdr,"), 5)   # 4 edges + the dropout, added
        self.assertEqual(self.c.count("quad(&corner_hdr,"), 4)
        make = function("tex_make", self.c)
        self.assertIn("c.blend.src = PVR_BLEND_DESTCOLOR;", make)   # both looks multiply the frame: no layer more than the old line quad
        self.assertIn("c.blend.dst = PVR_BLEND_ONE;", make)   # the haze is added, never a vignette

    def test_199_t1_and_t1_lite(self):
        draw = function("crt_filter_draw", self.c)
        self.assertIn("quad(&t1_hdr, x0, 0.0f, x1, h,", draw)   # DAD'S TV: T1, 4/3 texel a pixel, crawling
        self.assertIn("crawl ^= 1u;", draw)
        self.assertIn("quad(&line_hdr, x0, 0.0f, x1, h, 0.0f, 0.0f, w / (float)CRT_LINE_SIDE, h / (float)CRT_LINE_SIDE, flick);", draw)   # FLATSCREEN: lines + the flicker
        self.assertIn("dads_moments(x0, x1, h, s, ms);", draw)
        self.assertEqual(draw.count("dads_moments("), 1)   # the band, the head-switch, the dropout: DAD'S TV only

    def test_199_band_keeps_the_vram_reserve(self):
        band = function("band_make", self.c)
        self.assertIn("if (pvr_mem_available() < CRT_BAND_RESERVE || !(band_mem = pvr_mem_malloc(bytes))) {", band)
        self.assertIn("band_ready = 2;", band)   # tried once a PVR start: one serial row at most
        self.assertIn("c.gen.specular = PVR_SPECULAR_ENABLE;", band)   # frame x (a x noise + 1 - a): the feather
        h = (SRC / "crt_filter.h").read_text(encoding="utf-8")
        self.assertIn("#define CRT_BAND_RESERVE (448u * 1024u + 8u * 1024u)", h)
        self.assertIn("#define CRT_BAND_TILE 64u", h)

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
