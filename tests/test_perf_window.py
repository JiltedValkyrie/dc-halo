"""The VERBOSE perf overlay's rolling windows (src/perf_window.h: ring wrap, 120 frame avg / p95 / max / min, the 480..600 frame long window, 10 us units, budget classes) and its layout
(src/perf_layout.h: regions inside the panel, none overlapping, every frame_profile job in one table row but the overlay's own, column widths against the real small font when the fonts pack is built),
plus the wiring of level.c: the two tiers (VERBOSE: Frame, Collision, Mover, Models, BSP, Pie, Memory, Report; KOS: Pie, Memory, KOS), the chord, the excluded overlay bucket, the KOS counters
on only while their view is up, the BSP view's timers only on its tab. tests/perf_window_test.c, tests/kos_perf_test.c and tests/bsp_spike_test.c do the C parts with the host gcc."""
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
        self.assertIn("PROFILE_JOB_ALWAYS(FP_OVERLAY, draw_stats());", level)   # F-PERF-MARKS: the bucket frame_work reads, not a statistic mark
        self.assertIn("perf_feed();", level)
        profile = text("src/frame_profile.h")
        self.assertIn("FP_INPUT, FP_SHADOW, FP_VBLANK, FP_OVERLAY", profile)
        self.assertIn("memcpy(p->last_us, p->us, sizeof(p->last_us));", profile)

    def test_feed_costs_nothing_with_the_overlay_off(self):
        level = text("src/level.c")
        feed = level[level.index("static void perf_feed(void) {"):level.index("static int perf_pad_poll(")]
        self.assertLess(feed.index("if (perf_tier() < 0)"), feed.index("pw_push("))
        self.assertIn("return;", feed.split("pw_push(")[0])

    def test_verbose_and_kos_tiers(self):
        level = text("src/level.c")
        self.assertIn("enum { PERF_VIEW_FRAME, PERF_VIEW_BSP, PERF_VIEW_PIE, PERF_VIEW_MEMORY, PERF_VIEW_REPORT, PERF_VIEW_KOS, PERF_VIEW_COLL, PERF_VIEW_MODELS, PERF_VIEW_MOVER };", level)
        self.assertIn("{ { PERF_VIEW_FRAME, PERF_VIEW_COLL, PERF_VIEW_MOVER, PERF_VIEW_MODELS, PERF_VIEW_BSP, PERF_VIEW_PIE, PERF_VIEW_MEMORY, PERF_VIEW_REPORT },", level)   # VERBOSE: the old views, BSP, Collision and Models
        self.assertIn("{ PERF_VIEW_PIE, PERF_VIEW_MEMORY, PERF_VIEW_KOS } };", level)                                          # KOS: its own DEBUG INFO value
        self.assertIn("static const uint8_t perf_tier_count[2] = { 8, 3 };", level)
        self.assertIn("static int perf_tier(void) { return show_stats == 2 ? 0 : show_stats == STATS_KOS ? 1 : -1; }", level)
        self.assertIn("if (show_stats == STATS_KOS || (show_stats == 2 && perf_view != PERF_VIEW_REPORT)) { draw_perf_overlay(); return; }", level)
        self.assertIn("if(show_stats==2) draw_verbose(", level)   # Report: the old VERBOSE rows
        for back in ("static void verbose_build(float y) {", "static void perf_draw_frame(void) {", '"DETAIL store failed %u  (pool %s)"'):
            self.assertIn(back, level, back)
        self.assertIn("#define PL_VIEWS 8", text("src/perf_layout.h"))
        menu = text("src/menu.h")
        self.assertIn("#define DEBUG_INFO_KOS 5", menu)
        self.assertIn("#define DEBUG_INFO_TIERS 6", menu)   # appended after FOGGY: a saved 0..4 keeps its meaning, no settings version change
        self.assertIn('"OFF", "SIMPLE", "VERBOSE", "ASSETS", "FOGGY", "KOS" };', text("src/menu_draw.c"))

    def test_bsp_view_timers_only_on_its_tab(self):
        level = text("src/level.c")
        self.assertIn("bsd_on = show_stats == 2 && perf_view == PERF_VIEW_BSP && !perf_frozen && !pause_active;", level)
        chunk = level[level.index("static void draw_chunk(const bsp_chunk *c) {"):]
        chunk = chunk[:chunk.index("\n}\n")]
        self.assertIn("if (bsd_list) { bsd_t0 = timer_us_gettime64(); bsd_dst_chunk = 0; }", chunk)   # every other caller (detail passes) is untimed
        self.assertEqual(chunk.count("if (bsd_list) bsd_chunk_end();"), 2)   # both exits: the strips and the triangle loop
        self.assertEqual(level.count("bsd_list = bsd_on;"), 1)
        # the timer opens before the chunk loop and closes after it, before the BSP profile closes (25d99ca5 put the ocean draw between the close and that line; the ocean is not chunk time)
        self.assertLess(level.index("bsd_list = bsd_on;"), level.index("bsd_list = 0;"))
        self.assertLess(level.index("bsd_list = 0;"), level.index("frame_profile_enter(&frame_profile, bsp_job"))
        self.assertIn("if (bsd_list) bsd_mid = timer_us_gettime64();", level)
        feed = level[level.index("static void bsd_feed(int crossed) {"):]
        feed = feed[:feed.index("\n}\n")]
        self.assertIn("if (!bsd_on || !frame_profile.last_total) return;", feed)
        self.assertIn("if (bs_wants_heap(&bsd, &f)) f.heap_kb", feed)   # one mallinfo, only for a kept frame
        self.assertIn("bsd_feed(camdiag_frame(frame_profile.last_total));", level)
        self.assertIn('{ if (DEV_OVERLAYS) camdiag_print("SLOW", frame_us); crossed = 1; }', level)   # a7fe80c2 (#481): only the print is a dev overlay, the crossing still feeds bsd_feed
        self.assertIn("bs_reset(&bsd);", level[level.index("static void perf_close(void) {"):level.index("static int perf_pad_poll(")])

    def test_bsp_spike_host_test(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "bsp_spike_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/bsp_spike_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("bsp_spike_test: ok", result.stdout)

    def test_kos_counters_run_only_on_their_view(self):
        level = text("src/level.c")
        feed = level[level.index("static void perf_feed(void) {"):level.index("static int perf_pad_poll(")]
        self.assertIn("perf_tier() == 1 && perf_view == PERF_VIEW_KOS && !pause_active && !perf_frozen", feed)   # the KOS tier's KOS view only
        self.assertIn("if (!kos) kp_end(&perf_kp);", feed)
        self.assertLess(feed.index("kp_end(&perf_kp)"), feed.index("if (perf_tier() < 0)"))   # DEBUG INFO changed away: the counters stop before anything else
        self.assertIn("kp_frame(&perf_kp, now)", feed)
        self.assertIn("kp_resume(&perf_kp, now)", feed)

    def test_kos_counters_stop_when_a_level_or_scene_ends(self):
        level = text("src/level.c")
        close = level[level.index("static void perf_close(void) {"):]
        close = close[:close.index("\n}\n")]
        self.assertIn("kp_end(&perf_kp);", close)
        self.assertIn("perf_frozen = 0;", close)
        cleanup = level[level.index("\ncleanup:\n"):]
        self.assertRegex(cleanup, r"^\ncleanup:\n(?:#if DCE_OPENCE_WORLD_PROBE\n    if \(mp_mode==3\) mp_native_unload\(\);[^\n]*\n#endif\n)?    perf_close\(\);")   # level_view: every way out of a level comes through cleanup
        scene = level[level.index("static int play_campaign_scene("):]
        scene = scene[:scene.index("\n}\n")]
        self.assertTrue(scene.endswith("perf_close();   /* the VERBOSE KOS counters stop with the scene */\n    x10_swap=0;   /* #436: the gameplay loads after the scene use the arena as before */\n    return result;"))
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
        chord = "if(perf_pad_poll(st)) { memset(&co,0,sizeof(co)); cstate.btn_cancel|=(uint16_t)(1u<<PAD_L); }"   # F-LT-GRENADE: the L press was the chord's, no zoom tap or grenade hold after it
        self.assertIn(chord, level)
        self.assertLess(level.index(chord), level.index("const controls_out_t raw=co;"))

    def test_no_float_printing_in_the_per_frame_path(self):
        level = text("src/level.c")
        draw = level[level.index("static void perf_draw_frame(void) {"):level.index("/* The panel views: called by draw_stats")]
        self.assertNotIn("snprintf", draw)
        build = level[level.index("static void perf_build_kos(void) {"):level.index("static void perf_build(void) {")]
        self.assertNotIn("%f", build)
        self.assertNotIn("%g", build)
        spike = text("src/bsp_spike.h")
        self.assertNotIn("%f", spike)   # the BSP view: integers in 0.1 ms (bs_ms)
        self.assertNotIn("%g", spike)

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
