"""The title menu's speed (docs/archive/ui/MENU_LAYOUT.md "Speed"): tests/menu_perf_test.c (division free blends, exact rect blend, the glow outside the CPU frame, the page cache, a redraw
budget) and the source pins that keep it that way (main.c draws only when the cache says so, scene.c holds an unchanged frame and draws the logo over it)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


def host_cc():
    """gcc on PATH, else msys's own (the host tests must run, not skip, where msys is installed); None only when neither exists"""
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def host_env(cc):
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")   # msys gcc finds its cc1 and DLLs
    return env
SOURCES = ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "menu_cache.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")


class MenuSpeedTests(unittest.TestCase):
    def test_host_checks(self):
        cc = host_cc()
        if not cc or not PACK.exists():
            self.skipTest("needs compiler and fonts.pak")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "menu_perf_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/menu_perf_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe)], check=True, env=host_env(cc))
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=host_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_perf_test: ok", result.stdout)

    def _host(self, test, extra_sources, *args):
        cc = host_cc()
        if not cc or not PACK.exists():
            self.skipTest("needs compiler and fonts.pak")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests" / test),
                            *[str(ROOT / "src" / f) for f in extra_sources], "-o", str(exe), "-lm"], check=True, env=host_env(cc))
            result = subprocess.run([str(exe), *args], capture_output=True, text=True, env=host_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return result.stdout

    def test_list_rows_chips_centring_and_shrink_to_fit(self):
        """tests/menu_layout_test.c: two-line list rows, one chip row inside the card, chevrons / chips / bars on the capitals' middle (within 1 px), every text shrunk to its box."""
        out = self._host("menu_layout_test.c", ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c"), str(PACK))
        self.assertIn("menu_layout_test: ok", out)

    def test_video_cost_pips_table(self):
        """tests/video_costs_test.c: every pip 0..4 or -1, every listed row has a source, distance rows follow their area rule, rows are non-decreasing in the menu's order."""
        out = self._host("video_costs_test.c", ("video_costs.c", "menu.c", "lang.c", "controls.c", "map.c"))
        self.assertIn("video_costs_test: ok", out)

    def test_credits_clock_is_smooth(self):
        """tests/credits_clock_test.c: jittery frame times, the shown time never backwards, steps within 15 %, ends at 151 s."""
        out = self._host("credits_clock_test.c", ("credits_clock.c", "credits.c", "credits_text.c"))
        self.assertIn("credits_clock_test: ok", out)

    def test_the_loop_redraws_only_what_changed(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn("if (!menu_cache_changed(&frame_cache, m, &info)) { scene_hold_ui(); return; }", main)
        # Each title-buffer lifecycle invalidates its frame; other owners can too.
        for signature in ("static int title_buffers_init(void)", "static void title_buffers_shutdown(void)"):
            body = main.split(signature + " {", 1)[1].split("\n}", 1)[0]
            self.assertEqual(body.count("menu_cache_invalidate(&frame_cache);"), 1, signature)
        self.assertIn("scene_set_glow(glow_state.glow_on", main)                 # the glow is the scene's quad
        self.assertNotIn("memset(frame,0,W * H * sizeof(*frame));\n    mw_sink_t", main)   # the clear is behind the cache check
        # the resident (pause) menu has no frame and no cache: HUD quads every frame
        self.assertIn("menu_hud_sink_grad(&sink, &hud, level_menu_rect, level_menu_grad);", main)

    def test_native_arena_release_refreshes_the_title_cache(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        release = main.split("void menu_native_arena_release(void *arena) {", 1)[1].split("\n}", 1)[0]
        guard = "if (arena != &native_arena.native || !(native_arena_generation & 0x80000000u)) return;"
        reload_icons = "difficulty_icons_load();"
        invalidate = "menu_cache_invalidate(&frame_cache);"
        self.assertIn(guard, release)
        self.assertEqual(release.count(reload_icons), 1)
        self.assertEqual(release.count(invalidate), 1)
        self.assertLess(release.index(guard), release.index(reload_icons))
        self.assertLess(release.index(reload_icons), release.index(invalidate))

    def test_the_scene_holds_the_frame_and_puts_the_logo_on_top(self):
        scene = (ROOT / "src/scene.c").read_text(encoding="utf-8")
        self.assertIn("if (upload && !(ui_hold && ui_uploaded)) {", scene)      # a008d35: the upload buffer (F1) is allocated, and an unchanged frame is not copied and uploaded again
        self.assertIn("ui_uploaded=0;", scene)
        self.assertEqual(scene.count("ui_uploaded=0;"), 2)                        # scene_init and scene_shutdown: a new texture is uploaded
        self.assertIn("l->u,l->v,1100,0xffffffff);", scene)                              # the logo quad (title or MAIN art): above the frame quad (z 1000), never dimmed by the scrim
        self.assertIn("quad(&ui_header,SX(0),0,640*x_squeeze,480,640.0f/1024,480.0f/512,1000,0xffffffff);", scene)
        self.assertIn("v.z=940.0f+10.0f*(float)k;", scene)                         # the glow's scrim colour and the glow: under the frame

    def test_no_division_in_the_pixel_loops(self):
        sink = (ROOT / "src/menu_sink_frame.c").read_text(encoding="utf-8")
        font = (ROOT / "src/font.c").read_text(encoding="utf-8")
        self.assertNotIn("/ 255", sink)
        self.assertNotIn("/ 255", font)
        self.assertIn("div255_round", font)


class DynamicPipWiring(unittest.TestCase):
    def test_no_pips_no_video_redraw(self):
        # pass 2 (Gouache 2026-11-03): the MEMORY block replaces the card's cost pips on both themes, so a DYNAMIC row no longer animates and VIDEO is a still page
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8", errors="replace")
        self.assertNotIn("video_cost_animate", draw)
        self.assertNotIn("pips_draw", draw)
        key = draw[draw.index("unsigned menu_draw_time_key("):]
        key = key[:key.index(chr(10) + "}" + chr(10))]
        self.assertNotIn("pip_level_dynamic", key)
        self.assertNotIn("PAGE_VIDEO", key)


if __name__ == "__main__":
    unittest.main()
