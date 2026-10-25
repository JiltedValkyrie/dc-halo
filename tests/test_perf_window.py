"""The VERBOSE perf overlay's rolling windows (src/perf_window.h: ring wrap, 120 frame avg / p95 / max / min, the 480..600 frame long window, 10 us units, budget classes) and its layout
(src/perf_layout.h: regions inside the panel, none overlapping, every frame_profile job in one table row but the overlay's own, column widths against the real small font when the fonts pack is built),
plus the wiring of level.c: the chord, the excluded overlay bucket, the old rows kept as the Report view. tests/perf_window_test.c does the C part with the host gcc."""
import os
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

    def test_old_rows_are_the_report_view(self):
        level = text("src/level.c")
        self.assertIn("if (show_stats == 2 && perf_view != PERF_VIEW_REPORT) { draw_perf_overlay(); return; }", level)
        self.assertIn("if(show_stats==2) draw_verbose(", level)    # Report: the unchanged rows (MOVE, TEX, SKY, audio ...)
        verbose = level[level.index("static void verbose_build("):level.index("static char vb_text[")]
        for row in ("MOVE %s", "TEX ", "\"TRACE sight", "\"SIM ai", "\"PEAK RAM", "\"SKY %s", "\"HOT "):
            self.assertIn(row.strip('"'), verbose + text("src/level.c"), row)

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
        draw = level[level.index("static void perf_draw_frame(void) {"):level.index("/* Frame, Pie and Memory: called by draw_stats")]
        self.assertNotIn("snprintf", draw)


if __name__ == "__main__":
    unittest.main()
