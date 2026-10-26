"""The VERBOSE perf overlay's rolling windows (src/perf_window.h: ring wrap, 120 frame avg / p95 / max / min, the 480..600 frame long window, 10 us units, budget classes) and its layout
(src/perf_layout.h: regions inside the panel, none overlapping, every frame_profile job in one table row but the overlay's own, column widths against the real small font when the fonts pack is built),
plus the wiring of level.c: the chord, the excluded overlay bucket, the KOS counters on only while their view is up. tests/perf_window_test.c does the C part with the host gcc."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = Path(os.environ.get("HALO_FONTS_PAK", ROOT / "assets_build" / "menu" / "fonts.pak"))


def text(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace")


class PerfWindow(unittest.TestCase):
    def test_windows_and_layout(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "perf_window_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/perf_window_test.c"), str(ROOT / "src/font.c"),
                            "-o", str(exe), "-lm"], check=True)
            args = [str(exe)] + ([str(PACK)] if PACK.exists() else [])
            result = subprocess.run(args, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("perf_window_test: ok", result.stdout)


class Wiring(unittest.TestCase):
    def test_overlay_is_its_own_excluded_bucket(self):
        level = text("src/level.c")
        self.assertIn("PROFILE_JOB(FP_OVERLAY, draw_stats());", level)
        self.assertIn("perf_feed();", level)
        profile = text("src/frame_profile.h")
        self.assertIn("FP_INPUT, FP_SHADOW, FP_VBLANK, FP_OVERLAY", profile)
        self.assertIn("memcpy(p->last_us, p->us, sizeof(p->last_us));", profile)

    def test_feed_costs_nothing_with_the_overlay_off(self):
        level = text("src/level.c")
        feed = level[level.index("static void perf_feed(void) {"):level.index("static int perf_pad_poll(")]
        self.assertLess(feed.index("if (show_stats != 2)"), feed.index("pw_push("))
        self.assertIn("return;", feed.split("pw_push(")[0])

    def test_views_are_pie_memory_kos(self):
        level = text("src/level.c")
        self.assertIn("enum { PERF_VIEW_PIE, PERF_VIEW_MEMORY, PERF_VIEW_KOS };", level)
        self.assertIn("if (show_stats == 2) { draw_perf_overlay(); return; }", level)
        for gone in ("PERF_VIEW_REPORT", "PERF_VIEW_FRAME", "draw_verbose(", "verbose_build(", "perf_draw_frame("):
            self.assertNotIn(gone, level, gone)
        self.assertIn('"Pie", "Memory", "KOS"', level)
        self.assertIn("#define PL_VIEWS 3", text("src/perf_layout.h"))

    def test_kos_counters_run_only_on_their_view(self):
        level = text("src/level.c")
        feed = level[level.index("static void perf_feed(void) {"):level.index("static int perf_pad_poll(")]
        self.assertIn("show_stats == 2 && perf_view == PERF_VIEW_KOS && !pause_active && !perf_frozen", feed)
        self.assertIn("if (!kos) kp_end(&perf_kp);", feed)
        self.assertLess(feed.index("kp_end(&perf_kp)"), feed.index("if (show_stats != 2)"))   # DEBUG INFO changed away: the counters stop before anything else
        self.assertIn("kp_frame(&perf_kp, now)", feed)
        self.assertIn("kp_resume(&perf_kp, now)", feed)

    def test_kos_counters_stop_when_a_level_or_scene_ends(self):
        level = text("src/level.c")
        close = level[level.index("static void perf_close(void) {"):]
        close = close[:close.index("\n}\n")]
        self.assertIn("kp_end(&perf_kp);", close)
        self.assertIn("perf_frozen = 0;", close)
        cleanup = level[level.index("\ncleanup:\n"):]
        self.assertTrue(cleanup.startswith("\ncleanup:\n    perf_close();"))   # level_view: every way out of a level comes through cleanup
        scene = level[level.index("static int play_campaign_scene("):]
        scene = scene[:scene.index("\n}\n")]
        self.assertTrue(scene.endswith("perf_close();   /* the VERBOSE KOS counters stop with the scene */\n    return result;"))
        self.assertEqual(scene.count("return "), 2)   # the start failure (nothing drawn yet) and the end
        self.assertIn("menu_pvr_start();\n        perf_close();\n        return -1;", level)   # level_view's load failure
        callers = [line for line in level.splitlines() if "render_world();" in line and "static void" not in line]
        self.assertTrue(callers)
        self.assertEqual(level.count("perf_feed();"), 1)   # perf_feed is only reached from render_world

    def test_no_game_clock_reads_prfc0(self):
        # KOS: timer_ms/us/ns_gettime64 read TMU2 (timer_gettimespec -> __dreamcast_get_ticks); only perf_cntr_timer_ns reads PRFC0, which kp_hw_start takes over
        for path in sorted((ROOT / "src").glob("*.[ch]")):
            code = re.sub(r"/\*.*?\*/|//[^\n]*", "",path.read_text(encoding="utf-8", errors="replace"), flags=re.S)   # code only: the comments name the KOS calls
            self.assertNotIn("perf_cntr_timer_ns", code, path.name)
            if path.name != "kos_perf.c":
                self.assertNotIn("perf_cntr_", code, path.name)

    def test_kos_hardware_shim_uses_kos_perf_cntr(self):
        shim = text("src/kos_perf.c")
        for call in ("perf_cntr_start(PRFC0", "perf_cntr_start(PRFC1", "perf_cntr_stop(PRFC1)", "perf_cntr_timer_enable()", "perf_cntr_count(PRFC0)", "perf_cntr_count(PRFC1)"):
            self.assertIn(call, shim, call)
        self.assertNotIn("dbglog", shim)   # dbglog is compiled out of our KOS (-DDBGLOG_DISABLED)

    def test_chord_takes_the_input_only_while_held(self):
        level = text("src/level.c")
        poll = level[level.index("static int perf_pad_poll("):level.index("static char *pf_put(")]
        self.assertIn("st->ltrig <= 64 || st->rtrig <= 64", poll)
        self.assertIn("CONT_X", poll)
        self.assertIn("CONT_Y", poll)
        self.assertIn("if(perf_pad_poll(st)) memset(&co,0,sizeof(co));", level)
        self.assertLess(level.index("if(perf_pad_poll(st)) memset(&co,0,sizeof(co));"), level.index("const controls_out_t raw=co;"))

    def test_no_float_printing_in_the_per_frame_path(self):
        level = text("src/level.c")
        draw = level[level.index("static void perf_draw_pie(void) {"):level.index("/* Pie, Memory and KOS: called by draw_stats")]
        self.assertNotIn("snprintf", draw)
        build = level[level.index("static void perf_build_kos(void) {"):level.index("static void perf_build(void) {")]
        self.assertNotIn("%f", build)
        self.assertNotIn("%g", build)

    def test_kos_core_host_test(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "kos_perf_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/kos_perf_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("kos_perf_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
