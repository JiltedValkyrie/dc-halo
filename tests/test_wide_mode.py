"""EXPERIMENTAL 768x480 WIDE and SCREEN SHAPE (user 2026-10-22): the squeeze formula over 3 shapes x 3 resolutions, the HALOCFG v32 migration, the texture
pool numbers, and the wiring pins (every place that put the picture's centre or width at 640x480 now follows the mode). The menu rules and the live test
state machine are in tests/menu_test.c, the settings round trip in tests/settings_test.c (tests/test_hud.py runs both)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

PROBE = r"""
#include <stdio.h>
#include "menu.h"
int main(void) {
    for (int r = 0; r < VIDEO_RES_COUNT; r++)
        for (int s = 0; s < VIDEO_SHAPE_COUNT; s++) printf("%d %d %.9f\n", r, s, (double)video_xsq(r, s));
    return 0;
}
"""


def text(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def kos_pool_kb(width, height, fsaa=False, bins=(32, 32), vertex=2 << 20, overflow=6):
    """texture RAM after pvr_init, KOS pvr_buffers.c pvr_allocate_buffers: one TA bank (vertex buffer, OPBs x (1 + overflow), tile matrix, frame buffer), texture_base = 2 x the bank."""
    def up(x):
        return (x + 127) // 128 * 128
    tw, th = width // 32 * (2 if fsaa else 1), (height + 31) // 32
    out = up(vertex)
    out = up(out + sum(b * 4 * tw * th for b in bins) * (1 + overflow))
    out = up(out + 0x48 + (6 + 6 * tw * th) * 4)
    out = up(out + width * ((height + 31) // 32 * 32) * 2)
    return ((8 << 20) - out * 2) / 1024


class Squeeze(unittest.TestCase):
    def test_xsq_matrix(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "p.c", Path(tmp) / "p.exe"
            src.write_text(PROBE)
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), str(src), str(ROOT / "src/menu.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/controls.c"),
                            str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split("\n")
        frames = [(4, 3), (4, 3), (768, 480)]   # 320x240, 640x480, 768x480 (the frame's width : height)
        shapes = [(4, 3), (16, 10), (16, 9)]
        got = {}
        for line in out:
            if line.strip():
                r, s, v = line.split()
                got[(int(r), int(s))] = float(v)
        self.assertEqual(len(got), 9)
        for r, (fw, fh) in enumerate(frames):
            for s, (sw, sh) in enumerate(shapes):
                self.assertAlmostEqual(got[(r, s)], (fw / fh) / (sw / sh), places=6, msg=f"res {r} shape {s}")
        # the numbers the README gives
        self.assertAlmostEqual(got[(1, 0)], 1.0, places=6)
        self.assertAlmostEqual(got[(1, 1)], 0.8333333, places=6)
        self.assertEqual(got[(1, 2)], 0.75)
        self.assertEqual(got[(2, 1)], 1.0)
        self.assertAlmostEqual(got[(2, 2)], 0.9, places=6)

    def test_nothing_hard_wires_the_old_squeeze(self):
        # the squeeze used to be 0.75 in these places; each one now takes the shape's xsq
        self.assertNotIn("0.75f", text("src/scene.c"), "scene.c x_squeeze comes from scene_render(xsq)")
        self.assertNotIn("560.0f", text("src/video.c"))
        self.assertIn("320.0f - 320.0f * xsq", text("src/video.c"))
        level = text("src/level.c")
        self.assertNotIn("video->widescreen ? 0.75f", level)
        self.assertIn("xsq = video_xsq(res, shape);", level)
        self.assertIn("hud_set_aspect(xsq);", level)
        self.assertIn("video_xsq(VIDEO_RES_DEFAULT,menu.video.widescreen)", text("src/main.c"))


class Pool(unittest.TestCase):
    def test_texture_pool(self):
        p640, p768 = kos_pool_kb(640, 480), kos_pool_kb(768, 480)
        self.assertAlmostEqual(p640, 1831.75, places=2)
        self.assertAlmostEqual(p768, 1378.75, places=2)
        self.assertAlmostEqual(p640 - p768, 453.0, places=2)
        perf = text("docs/PERF_NOTES.md")   # the pool sizes left README / CONTROLS.md in the menu text pass (2026-10-24: no memory wording in player text)
        for needle in ("1379 KB", "1832 KB", "453 KB"):
            self.assertIn(needle, perf)

    def test_guards_read_the_live_pool(self):
        level = text("src/level.c")
        self.assertIn("vram_pool = pvr_mem_available();", level)
        self.assertIn("fit_short = !cinema_mode && !fit_room(lazy_reserve);", level)
        # the fallback: a map that did not fit goes back to 640x480 with a note, through the existing full reload
        i = level.index("if (screen_wide && !resident_reload && (prof_upload_fails > 0 || fit_short))")
        block = level[i:i + 900]
        self.assertIn("wide_forced_off = 1;", block)
        self.assertIn("goto resident_fallback;", block)
        self.assertIn("loading_show_now(\"768x480 not used\"", level)   # F140: drawn at once (the throttled screen would skip it before the sleep)
        self.assertIn("video_wide(v) == (screen_wide != 0)", level, "a checkpoint retry compares the mode actually running")

    def test_modes(self):
        level = text("src/level.c")
        self.assertIn("vid_set_mode(screen_wide ? DM_768x480 : screen_low ? DM_320x240 : DM_640x480, PM_RGB565);", level)
        self.assertIn("screen_fsaa = video && video_aa_on(video) && !screen_wide;", level)   # #199: video_aa_on is off at 768x480 too (menu.h)
        # #210: 320x240 on a TV cable starts on 480i's line 18, not KOS's 24 (centred, the bottom rows and corners on screen); VGA keeps KOS's mode
        start = level[level.index("static void level_pvr_start("):]
        start = start[:start.index(chr(10) + "}" + chr(10))]
        self.assertIn("if (screen_low && vid_check_cable() != CT_VGA) {", start)
        self.assertIn("vid_mode_t m = vid_builtin[DM_320x240_NTSC];", start)
        self.assertIn("m.bitmapy = 18; m.bordery1 = 18; m.bordery2 = 18 + 239;", start)
        self.assertIn("vid_set_mode_ex(&m);", start)
        main = text("src/main.c")
        for needle in ("vid_set_mode(DM_768x480, PM_RGB565);", "WIDE TEST: DM_768x480", "menu_wide_test_begin", "menu_wide_result(&menu, accepted);", "if (!audio_music_ready())"):
            self.assertIn(needle, main)


class Centre(unittest.TestCase):
    def test_world_follows_the_frame_centre(self):
        level = text("src/level.c")
        self.assertEqual(len(re.findall(r"320\.0f ?\* ?rscale_x ?\+", level)), 1, "only scr_mid's own definition keeps the bare centre")
        self.assertIn("scr_mid = 320.0f * rscale_x + scr_off;", level)
        self.assertIn("frustum_x = view_half_w * shz_invf_fsrra(focal * xsq);", level)
        self.assertIn("focal * xsq * (1.0f / view_half_w)", level, "the portal screen rectangle is normalised by the frame's half width")
        self.assertIn("out->x = scr_mid + v[0] * inv * focal * xsq * rscale_x;", level)
        self.assertIn("float w = 640.0f * rscale_x + 2.0f * scr_off;", level, "the space backdrop covers the whole frame")

    def test_hud_follows_hud_off(self):
        self.assertIn("extern float hud_off;", text("src/hud.h"))
        self.assertIn("hud_scale_x + hud_off", text("src/hud_game.c"))
        self.assertIn("hud_scale_x+hud_off", text("src/hud.c"))
        self.assertIn("hud_scale_x+hud_off", text("src/loading.c"))
        self.assertIn("hud_off / hud_scale_x", text("src/hud_game.c"), "full-screen effects reach the wider frame's edges")
        self.assertIn("if(full) w += 2.0f * hud_off;", text("src/level.c"))
        self.assertIn("key.off = hud_off;", text("src/hud_game.c"), "the pip cache is keyed on the offset")

    def test_menu_mode_resets_it(self):
        level = text("src/level.c")
        i = level.index("static void menu_pvr_start(void) {")
        self.assertIn("scr_off = hud_off = 0.0f; scr_mid = view_half_w = 320.0f;", level[i:i + 500])
        self.assertIn("wide_forced_off=1;", level)


class Docs(unittest.TestCase):
    def test_docs_and_menu_text(self):
        readme, controls, draw = text("docs/GAME_GUIDE.md"), text("docs/CONTROLS.md"), text("src/menu_draw.c")
        for needle in ("768x480 WIDE", "0.833", "0.9", "ACCEPT CHANGES", "10 seconds", "greyed"):
            self.assertIn(needle, readme, needle)
        for needle in ("video_xsq", "768x480 WIDE", "WIDE_TEST_MS", "HALOCFG v32"):
            self.assertIn(needle, controls, needle)
        for needle in ('"SCREEN SHAPE"', "Off at 768x480", "768x480 EXP", "ACCEPT CHANGES", "May blank the screen"):
            self.assertIn(needle, draw, needle)
        self.assertNotIn("WIDESCREEN 16:9", draw)


if __name__ == "__main__":
    unittest.main()
