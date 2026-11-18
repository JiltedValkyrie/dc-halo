"""F141 LOAD SPEED: the loading screen is redrawn at most every LOADING_DRAW_MS (b15 a30_a -> a30_b: 41 of 49 s were 1381 vsync-bound screens). The stream tick runs on
every call; loading_show_now draws at once for a message nothing follows (INSERT DISC, a note read during a sleep). The per-file KB line is gone from the screen (her b19
ruling); the serial LOADTIME rows keep the numbers (screen split, per kind, slowest items, sound sections)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def fn(source, name):
    return re.search(r"^(?:static )?(?:void|int|uint64_t) " + name + r"\([^\n]*\) \{.*?^\}", source, re.S | re.M).group()


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#include "loading_service.h"
#define LOADING_DRAW_MS 200
#define CRUMB_ON 0   /* loading.c's #436 step markers: off in a release image */
static uint64_t clock_us;
static unsigned ticks, draws, fractions;
static void tick(void) { ticks++; }
static void (*loading_tick)(void) = tick;
static uint64_t timer_us_gettime64(void) { return clock_us; }
static uint64_t timer_ms_gettime64(void) { return clock_us / 1000; }
static uint64_t screen_us, split_tick_us, split_wait_us, split_draw_us;
static unsigned split_drawn, split_skipped, session_skips;
static uint64_t last_draw_ms;
static int force_draw, message;
static float overall_fraction(size_t done, int known) { (void)done; (void)known; fractions++; return 0; }
static void progress_draw(size_t done, size_t total, int known) { (void)done; (void)total; (void)known; draws++; clock_us += 30000; split_wait_us += 25000; }
'''

MAIN = r'''
int main(void) {
    int bad = 0;
    clock_us = 10000000;   /* a new session: the first call draws */
    progress(0, 0, 0);
    if (draws != 1) bad |= 1;
    for (int i = 0; i < 100; i++) { clock_us += 1000; progress(0, 0, 0); }   /* 100 calls in 100 ms after a 30 ms screen: none drawn */
    if (draws != 1 || split_skipped != 100 || ticks != 101) bad |= 2;
    clock_us += 100000;   /* 230 ms after the last screen ended */
    progress(0, 0, 0);
    if (draws != 2) bad |= 4;
    force_draw = 1;   /* loading_show_now */
    progress(0, 0, 0);
    if (draws != 3 || force_draw || !message) bad |= 8;   /* G7: a forced screen is a message: its lines show */
    if (split_drawn != 3 || split_wait_us != 75000 || split_draw_us != 15000) bad |= 16;   /* the wait is apart from the draw: 3 x 30 ms, 25 of each the vsync */
    if (fractions != 100) bad |= 32;   /* the skipped calls keep the session's bookkeeping */
    printf(bad ? "bad %d\n" : "ok\n", bad);
    return bad != 0;
}
'''


class Throttle(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_progress_draws_on_the_timer_ticks_every_call(self):
        src = HARNESS + fn(read("src/loading.c"), "progress") + MAIN
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / "t.c"
            c.write_text(src)
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual("ok", r.stdout.strip(), r.stdout)

    def test_wiring(self):
        loading = read("src/loading.c")
        self.assertIn("#define LOADING_DRAW_MS 500", loading)
        draw = fn(loading, "progress_draw")
        self.assertNotIn("loading_tick", draw)   # the tick is progress()'s, every call
        self.assertNotIn("KB / %lu KB", loading)   # her ruling: no per-file KB line on the screen
        self.assertIn("void loading_show_now(const char *stage,const char *asset)", loading)
        self.assertIn("void loading_show_now(const char *stage, const char *asset);", read("src/loading.h"))
        # a message nothing follows is drawn at once
        self.assertIn("prompt_draw(mi ? mi->title : NULL,", read("src/disc_prompt.c"))   # G7: the level is the title
        self.assertIn("loading_title(title);", read("src/disc_prompt.c"))
        self.assertIn("loading_show_now(stage, \"\");", read("src/disc_prompt.c"))
        level = read("src/level.c")
        self.assertIn('loading_show_now("768x480 not used"', level)
        self.assertEqual(level.count('loading_show_now("Reloading everything"'), 2)
        # the serial rows her boot reads
        report = fn(level, "load_files_report")
        self.assertIn("LOADTIME screen:", report)
        self.assertIn("load_kind_report();", report)
        self.assertIn("load_kind_add(LOAD_KIND_TEXTURES", level)
        self.assertIn("load_kind_add(LOAD_KIND_MODELS", level)
        self.assertIn("load_kind_add(LOAD_KIND_ANIMS", level)
        # the first frame after a load measures itself, not the load (b15 'Hitch #2 49333ms: update 38172' was the whole load)
        end = level[level.index("    load_files_report();\n    io_prof_reset(&io_prof);"):][:600]
        self.assertIn("frame_profile.start = frame_profile.last = timer_us_gettime64();", end)
        for label in ("index/area", "vehicle loops", "footsteps", "weapons/fx/hud", "voices", "tables", "ambient beds", "variety/chatter", "vehicles"):
            self.assertIn('load_sound_row("%s");' % label, level)


if __name__ == "__main__":
    unittest.main()
