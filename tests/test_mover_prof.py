"""The Mover page of the VERBOSE perf overlay (src/mover_prof.h, level.c "the Mover page", counters and phase clock in src/bipmove.c): what one walk step and one AI probe of the OpenCE
mover cost. tests/mover_prof_test.c does the accounts with the host gcc; the rest checks the wiring: the counters are always on and change no result, the phase clock is off unless the
tab is counting, the object share is measured around add_objects, the step and probe wrappers mark and end exactly once."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace")


def body(source, head):
    start = source.index(head)
    return source[start:source.index("\n}\n", start)]


class MoverProf(unittest.TestCase):
    def test_header(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "mover_prof_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/mover_prof_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("mover_prof_test: ok", result.stdout)


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = text("src/level.c")
        self.bip = text("src/bipmove.c")

    def test_counters_always_on_clock_off_by_default(self):
        self.assertIn("#ifndef BIPMOVE_NO_STATS\n#define BM_STAT(x) (bipmove_stats.x++)", self.bip)
        self.assertIn("uint64_t (*bipmove_clock)(void);", self.bip)                        # NULL until the Mover tab is counting
        self.assertIn("#define BM_T0() (bipmove_clock ? (bipmove_stats.clock_reads++, bipmove_clock()) : (uint64_t)0)", self.bip)
        self.assertIn("if (bipmove_clock) { bipmove_stats.clock_reads++;", self.bip)
        # every timed phase reads the clock only through the macros
        self.assertEqual(len(re.findall(r"\bbipmove_clock\(\)", self.bip)), 2)
        for phase in ("us_struct", "us_gather", "us_parts", "us_move"):
            self.assertEqual(self.bip.count("BM_TADD(%s, t0);" % phase), 1, phase)

    def test_object_share_is_measured_around_add_objects(self):
        add = body(self.bip, "static void add_objects(")
        self.assertIn("bipmove_stats.obj_gathers++;", add)
        self.assertLess(add.index("g_obj_fn("), add.index("append_part("))
        for field in ("obj_nodes", "obj_leaf_items", "obj_surface_tests", "obj_surface_decodes", "obj_leaf_decodes", "obj_vertex_decodes"):
            self.assertIn("bipmove_stats.%s +=" % field, add)

    def test_nothing_the_mover_computes_changed(self):
        # the diff of bipmove.c against HEAD is counters and clock macros only: no line outside them touches a position, a velocity or a feature
        get = body(self.bip, "static int get_features(")
        self.assertLess(get.index("run_query_mode_ex(b, center, radius + QUERY_MARGIN, height, width, 0, 1);"), get.index("build_features(b, height, width, f);"))   # 1a128a4b: allow_fast 1 only takes the F-AI-FAST-COLL walk when g_fast_bsp == b (campaign / Firefight AI); the player and MP walk is run_query's
        self.assertIn("return f->ns || f->nc || f->np;", get)
        pill = body(self.bip, "int bipmove_move_pill(")
        self.assertIn("int r = move_point(position, velocity, &f, clipped_position, clipped_velocity, max_hits, hits);", pill)
        self.assertIn("return r;", pill)

    def test_step_and_probe_mark_and_end_once(self):
        step = body(self.level, "static int bip_step(")
        probe = body(self.level, "static int bip_probe(")
        for fn, kind in ((step, "MK_STEP"), (probe, "MK_PROBE")):
            self.assertEqual(fn.count("mover_mark(&mk);"), 1)
            self.assertEqual(fn.count("mover_end(&mk,%s);" % kind), 1)
            self.assertEqual(fn.count("return "), 1)                  # a single exit, so the end is always reached
            self.assertNotIn("bip_world_clip(", fn)                  # the clip goes through the timed wrapper
        clip = body(self.level, "static float bip_world_clip_t(")
        self.assertIn("if(!mk->live) return bip_world_clip(", clip)   # not counting: the plain call

    def test_page_counts_only_while_the_tab_is_up(self):
        sync = body(self.level, "static void mover_page_sync(int want) {")
        self.assertIn("mover_page = calloc(1, sizeof(*mover_page));", sync)
        self.assertIn("free(mover_page);", sync)
        self.assertIn("mover_prof = mover_page && !perf_frozen && !pause_active ? &mover_page->mp : NULL;", sync)
        self.assertIn("bipmove_clock = mover_prof ? mover_clock : NULL;", sync)
        self.assertIn("bipmove_clock = NULL;", sync)                  # freed with the tab
        feed = body(self.level, "static void perf_feed(void) {")
        self.assertIn("mover_page_sync(perf_tier() == 0 && perf_view == PERF_VIEW_MOVER);", feed)
        self.assertLess(feed.index("mover_page_sync("), feed.index("if (perf_tier() < 0)"))
        self.assertIn("mover_page_sync(0);", body(self.level, "static void perf_close(void) {"))
        self.assertIn("mover_page_frame(fresh);", body(self.level, "static void physdiag_frame(int fresh) {"))

    def test_tab_and_rows(self):
        self.assertIn("PERF_VIEW_MODELS, PERF_VIEW_MOVER };", self.level)
        self.assertIn('"Collision", "Models", "Mover" };', self.level)
        self.assertIn("else if (perf_view == PERF_VIEW_MOVER) perf_draw_mover();", self.level)
        self.assertIn('printf("MOVERPROF map %d %s n %.1f/frame avg us', self.level)
        # no printf in the per frame draw path
        draw = body(self.level, "static void perf_draw_mover(void) {")
        self.assertNotIn("snprintf", draw)
        rows = re.search(r"static const struct \{ const char \*name; unsigned field; int ms; \} rows\[MV_ROWS\] = \{(.*?)\n    \};", self.level, re.S)
        self.assertIsNotNone(rows)
        self.assertEqual(len(re.findall(r"\{ \"", rows.group(1))), 22)
        self.assertIn("#define MV_ROWS 22", self.level)


if __name__ == "__main__":
    unittest.main()
