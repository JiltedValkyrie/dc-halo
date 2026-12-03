"""#155 VIDEO FILTER (Halo: DCE DEPARTURE, a DCE addition; Gouache's locked v2): OFF / CRT (FLATSCREEN) / AERIALS (DAD'S TV) / REC ROOM (GRAMPA'S TV, #199), drawn last in the translucent list over the game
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
        # #199 b5 v2 REC ROOM at 320x240 (Gouache (b)): the mask a 320 pixel even under AA 2X (the quad 640 tile pixels wide); b6: its lines 0.80 as AERIALS (no t1n texture)
        self.assertIn("const int low = crt_mode == 3 && h < 360.0f;", draw)
        self.assertIn("(low ? 320.0f : w) * CRT_T1_U_PX", draw)
        self.assertNotIn("t1n", self.c)
        self.assertIn("crt_t1_texel(x, y)", function("tex_make", self.c))
        self.assertIn("if (crt_mode == 3 && trail_on) trail_draw(x0, w, h);", draw)   # b6: the trail under the mask and the corners
        self.assertIn("crawl ^= 1u;", draw)
        # #155 FLATSCREEN (Gouache 2026-11-11: "rgb phosphors flicker like Aerials, none of the lines or VHS banding"): the dots crawl and flicker on the 33 ms tick
        self.assertIn("const float u0 = CRT_T1_U0 + ((t & 1u) ? CRT_T1_CRAWL : 0.0f);", draw)
        self.assertIn("quad(&line_hdr, x0, 0.0f, x1, h, u0 / (float)CRT_LINE_SIDE, 0.0f, (u0 + w * CRT_T1_U_PX) / (float)CRT_LINE_SIDE, h / (float)CRT_LINE_SIDE, flick);", draw)
        self.assertIn("const int step = dads || t != flat_tick;", draw)   # FLATSCREEN one flicker step a tick; AERIALS / REC ROOM every frame, as before
        self.assertIn("#define CRT_FLAT_LINE ((float)CRT_LINE_RGB4 * (1.0f / 15.0f))", (SRC / "crt_filter.h").read_text(encoding="utf-8"))   # b7: AERIALS' lines back
        self.assertIn("#define CRT_FLAT_TRIAD CRT_T1_TRIAD", (SRC / "crt_filter.h").read_text(encoding="utf-8"))   # b7: AERIALS' 0.88 mask
        self.assertEqual(draw.count("flick);"), 2)   # the flicker: AERIALS (+ REC ROOM) and, since #155 2026-11-11, FLATSCREEN
        self.assertIn("crt_flat_texel(x, y)", function("tex_make", self.c))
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

    def test_199_grampa_bleed_and_grain(self):
        early = function("crt_filter_early", self.c)
        self.assertTrue(early.split("{", 1)[1].lstrip().startswith("if (crt_mode != 3) return;"))   # GRAMPA'S only: OFF / FLAT / DAD'S make nothing here
        self.assertIn("quad_z = CRT_BLEED_Z;", early)   # under the HUD
        self.assertTrue(early.rstrip().rstrip("}").rstrip().endswith("quad_z = CRT_Z;"))
        self.assertIn("quad(&bleed_hdr, x0, 0.0f, x1, h, 0.0f, 0.0f, 1.0f, (float)CRT_BLEED_ROWS / (float)CRT_BLEED_TEX_ROWS, trail_on ? dimmed : neutral);", early)
        self.assertIn("trail_on = h < 360.0f && fb_live", early)   # b6: 320x240 only, after a lit front-buffer pixel
        self.assertIn("if (band_make()) {", early)   # the grain: the band tile, no VRAM more
        alloc = function("bleed_alloc", self.c)
        self.assertIn("if (pvr_mem_available() < CRT_BLEED_RESERVE + bytes || !(bleed_mem = pvr_mem_malloc(bytes))) return 0;", alloc)   # the gameplay reserve stays free
        self.assertIn("c.blend.src = PVR_BLEND_DESTCOLOR;", alloc)
        self.assertIn("c.blend.dst = PVR_BLEND_DESTCOLOR;", alloc)   # 2x multiply
        self.assertIn("c.txr.uv_clamp = PVR_UVCLAMP_UV;", alloc)
        load = function("crt_filter_load", self.c)
        self.assertIn("if (crt_mode != 3 || bleed_tried) return;", load)
        self.assertIn("const int ok = bleed_try() || (fit && (saved = fit()) && bleed_try());", load)   # ONE fit step at most (Lead)
        self.assertEqual(load.count("printf("), 3)   # one row a load: the map, the map after the step, or off (DAD'S look)
        read = function("bleed_read", self.c)
        self.assertIn("const uintptr_t frame = PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u);", read)   # b8 #199: the frame on screen, 32-bit view (probe v1's zeros)
        self.assertNotIn("pvr_get_front_buffer", read)   # her b7 log: it handed the half-drawn render target
        self.assertNotIn("pvr_get_front_buffer", function("crt_filter_early", self.c))   # the trail reads the same shown frame
        self.assertIn("PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u)", function("sun_probe_read", (SRC / "level.c").read_text(encoding="utf-8")))
        self.assertNotIn("pvr_mem_malloc", read)
        self.assertIn("dev += crt_bleed_row(c, cols, shift, strength, (const float (*)[3])fx, out);", read)
        self.assertIn("crt_bleed_untexel(was[x] = map[r * cols + x], m);", read)   # b6: last frame's map divided out (no feedback swing at 1.0)
        self.assertIn("out[x] = crt_bleed_ease(out[x], was[x]);", read)
        self.assertEqual(read.count("printf("), 2)   # once a load: the live row; the black-read guard row
        self.assertIn("(0.001f * CRT_SMEAR_SPEED)", read)   # b7: the smear's clock at 15 % (her b6 verdict), one constant
        self.assertIn("#define CRT_SMEAR_SPEED 0.15f", (SRC / "crt_filter.h").read_text(encoding="utf-8"))
        where = function("fb_where", self.c)
        self.assertIn("PVR_GET(PVR_FB_ADDR)", where)
        self.assertIn("PVR_GET(PVR_RENDER_ADDR)", where)
        self.assertLess(self.c.index("#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE\n/* PARITYTEST, one row a load"), self.c.index("static __attribute__((noinline)) void fb_where("))   # PARITYTEST only
        self.assertIn("if (f == CRT_TRAIL_GUARD && !fb_live)", read)
        trail = function("trail_draw", self.c)
        self.assertIn("pvr_txr_set_stride(trail_w);", trail)
        self.assertIn("PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED | PVR_TXRFMT_X32_STRIDE", trail)
        self.assertIn("c.blend.src = PVR_BLEND_ONE;", trail)
        self.assertIn("c.blend.dst = PVR_BLEND_ONE;", trail)
        self.assertIn("#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE", trail)   # the trail's view row: PARITYTEST only
        self.assertIn("build/level.o build/pvr_fx.o build/crt_filter.o ", (ROOT / "Makefile").read_text(encoding="utf-8"))   # the tier flag + its stamp (two lines)
        for text in ("pvr_render_to_texture", "pvr_scene_begin_txr", "malloc(", "memalign("):
            self.assertNotIn(text, read)   # no RAM: the stack only
        h = (SRC / "crt_filter.h").read_text(encoding="utf-8")
        self.assertIn("#define CRT_BLEED_RESERVE (448u * 1024u + 2u * 1024u)", h)
        self.assertIn("#define CRT_BLEED_SHIFT_PX 16.0f", h)   # Gouache 199d
        self.assertIn("#define CRT_BLEED_STRENGTH 1.0f", h)
        self.assertIn("#define CRT_BLEED_STRENGTH_OLD 0.6f", h)   # the map read-back fails: b5's damped bleed
        self.assertIn("#define CRT_TRAIL_PX 4.0f", h)   # Gouache: 4 px at 320
        self.assertIn("    if (mode == 3 && crt_mode != 3) degauss_pending = 1;", function("crt_filter_set", self.c))

    def test_199_names_and_notes(self):   # Gouache 2026-11-09 (her order): the menu names and notes
        d = (SRC / "menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('{ "OFF", "CRT (FLATSCREEN)", "AERIALS", "REC ROOM" };', d)
        for note in ("Teleport back to the year 2001, slam sugary beverages and crunchy snacks.", "Wood paneling, a haze of smoke, a tube older than the couch."):
            self.assertIn('"' + note + '"', d)
            self.assertLessEqual(len(note), 100)

    def test_199_grampa_wiring(self):
        self.assertEqual(LEVEL.count("crt_filter_load(cinema_mode ? NULL : crt_fit_step);"), 1)   # the campaign load: after its fit pass; a cutscene: no step
        self.assertEqual(LEVEL.count("crt_filter_load(crt_fit_step);"), 1)   # FIREFIGHT
        for i in (LEVEL.index("crt_filter_load(cinema_mode"), LEVEL.index("crt_filter_load(crt_fit_step);")):
            self.assertLess(LEVEL.rindex("fit_room(lazy_reserve);", 0, i), i)
        step = function("crt_fit_step")
        self.assertIn("return fit_shrink_one() ? fit_saved - before : 0u;", step)
        frame = LEVEL[LEVEL.index("    screen_fx_video_draw(cinema_mode ? cinematic_frame() : NULL);"):]
        self.assertLess(frame.index("crt_filter_early("), frame.index("hud_game_cover("))   # early in the list, before the HUD
        call = frame[:frame.index("hud_game_cover(")]
        self.assertIn("screen_low ? 320u : screen_wide ? 768u : 640u, screen_low ? 240u : 480u,", call)   # the front buffer's real width (KOS: never 1280 under AA 2X)
        self.assertNotIn("screen_fsaa ? 2u", call)
        scene = (SRC / "scene.c").read_text(encoding="utf-8")
        self.assertLess(scene.index("crt_filter_early("), scene.index("crt_filter_draw("))

    def test_every_pvr_start_forgets_the_textures(self):
        self.assertIn("bleed_mem = NULL;", function("crt_filter_forget", self.c))   # #199: the map went with the PVR
        self.assertIn("crt_filter_forget();", function("level_pvr_start"))
        self.assertIn("crt_filter_forget();", function("menu_pvr_start"))
        main = (SRC / "main.c").read_text(encoding="utf-8")
        self.assertEqual(main.count("crt_filter_forget();"), 2)   # wide_live_test's two PVR starts (main()'s first one: nothing made yet)
        self.assertEqual(main.count("crt_filter_set("), 2)   # the front end's two scene_render callers


if __name__ == "__main__":
    unittest.main()
