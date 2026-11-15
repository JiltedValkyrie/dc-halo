"""The Collision and Models pages of the VERBOSE perf overlay (src/coll_prof.h, level.c "the Collision and Models pages"): what costs the time in "Collision + physics" (who asked, what ran,
the biggest cells, the top five entities) and in "Model draw" (the top five models). tests/coll_prof_test.c does the accounts with the host gcc; the rest checks the wiring: diagnostics
only (gameplay.c gains context stores and nothing else), counting only while the tab is up, the memory freed with the tab, the serial rows."""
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


class CollProf(unittest.TestCase):
    def test_header(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "coll_prof_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/coll_prof_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("coll_prof_test: ok", result.stdout)


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = text("src/level.c")
        self.gameplay = text("src/gameplay.c")

    def test_phys_macros_charge_through_the_page(self):
        level = self.level
        self.assertIn("#define PHYS_ENTER(part, now) unsigned saved_part = cp_phys_enter(coll_prof, &phys_split, (part), (now))", level)
        self.assertIn("#define PHYS_LEAVE(now) cp_phys_enter(coll_prof, &phys_split, saved_part, (now))", level)
        job = body(level, "#define PHYS_JOB(part, statement)")
        self.assertIn("cp_job_ctx(part);", job)
        self.assertIn("cp_ctx = cp_job;", job)               # the context goes back after the job
        self.assertEqual(level.count("phys_split_enter(&phys_split"), 0)   # every site goes through cp_phys_enter (a NULL page is phys_split_enter alone)

    def test_actor_sites_set_and_restore_their_context(self):
        level = self.level
        for part, who in (("PS_WALK", "CW_ACTOR0+gameplay.actors[slot].kind,slot"), ("PS_PROBE", "CW_ACTOR0+actor->kind,(int)(actor-gameplay.actors)"), ("PS_CORPSE", "CW_CORPSE,CP_ENT_NONE")):
            self.assertIn("CP_SET(%s);unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,t0);PHYS_ENTER(%s,t0);" % (who, part), level)
        # #122 iter 2 (40e48a89): the async probe job pump (aiq_pump) is the fourth site
        self.assertIn("const cp_ctx_t cp_before=cp_ctx;if(actor) CP_SET(CW_ACTOR0+actor->kind,aiq[q].slot);unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,t0);PHYS_ENTER(PS_PROBE,t0);", level)
        # 2026-11-15: five sites now (the #383 flyer ray adds two: level.c path_3d answers save and restore cp_ctx too)
        self.assertEqual(level.count("const cp_ctx_t cp_before=cp_ctx;"), 5)
        self.assertEqual(level.count("cp_ctx=cp_before;"), 5)   # one restore a site, on the single exit

    def test_gameplay_only_gains_context_stores(self):
        g = self.gameplay
        self.assertIn('#include "coll_prof.h"', g)
        push = g.count("CP_PUSH(")
        self.assertEqual(push, 1)                            # gameplay_update
        self.assertEqual(g.count("CP_POP();"), 1)
        update = body(g, "void gameplay_update(gameplay_t *g, float dt")
        self.assertLess(update.index("CP_PUSH("), update.index("while (g->accumulator"))
        self.assertTrue(update.rstrip().endswith("CP_POP();"))
        self.assertNotIn("return", update[update.index("CP_PUSH("):])   # no exit between the push and the pop
        self.assertIn("_Static_assert(GP_KINDS == CP_ACTOR_KINDS", g)
        # the context stores use no timer and no allocation
        for line in g.splitlines():
            if "CP_SET(" in line or "cp_ctx" in line:
                self.assertNotIn("timer_", line)
                self.assertNotIn("malloc", line)

    def test_counting_only_while_the_tab_is_up(self):
        level = self.level
        sync = body(level, "static void coll_page_sync(int want) {")
        self.assertIn("coll_page = calloc(1, sizeof(*coll_page));", sync)
        self.assertIn("free(coll_page);", sync)
        self.assertIn("coll_prof = coll_page && !perf_frozen && !pause_active ? &coll_page->cp : NULL;", sync)
        msync = body(level, "static void model_page_sync(int want) {")
        self.assertIn("model_prof = model_page && !perf_frozen && !pause_active ? &model_page->ents : NULL;", msync)
        feed = body(level, "static void perf_feed(void) {")
        self.assertIn("coll_page_sync(perf_tier() == 0 && perf_view == PERF_VIEW_COLL);", feed)
        self.assertIn("model_page_sync(perf_tier() == 0 && perf_view == PERF_VIEW_MODELS);", feed)
        self.assertLess(feed.index("model_page_sync("), feed.index("if (perf_tier() < 0)"))   # DEBUG INFO changed away: the pages are freed first
        close = body(level, "static void perf_close(void) {")
        self.assertIn("coll_page_sync(0);", close)
        self.assertIn("model_page_sync(0);", close)

    def test_models_loop_costs_one_timer_read_a_placement_only_when_counting(self):
        level = self.level
        loop = level[level.index("uint64_t mt_prev = model_prof ? timer_us_gettime64() : 0;"):]
        loop = loop[:loop.index("/* Placement halos")]
        self.assertIn("if (model_prof && k) {", loop)
        self.assertEqual(loop.count("timer_us_gettime64()"), 3)        # the start, one a placement, the last one after the loop
        self.assertIn("mt_key = m->tag;", loop)
        self.assertIn("if (model_prof && n) mt_charge(", loop)

    def test_serial_rows_and_page_rows(self):
        level = self.level
        self.assertIn('"COLLPROF map %d frames %u avg %.2f max %.2f ms ops %u/frame', level)
        self.assertIn('printf("COLLPROF', level.replace('n = snprintf(line, sizeof(line), "COLLPROF', 'printf("COLLPROF'))
        self.assertIn('"MODELPROF map %d frames %u loop avg', level)
        phys = body(level, "static void physdiag_frame(int fresh) {")
        self.assertLess(phys.index("coll_page_frame(fresh);"), phys.index("if (fresh) { phys_split_reset"))
        self.assertIn("model_page_frame(fresh);", phys)
        # the page's draw functions print nothing with printf (the Frame table's rule is tested in test_perf_window)
        self.assertIn("static void perf_draw_collision(void) {", level)
        self.assertIn("static void perf_draw_models(void) {", level)
        self.assertIn("else if (perf_view == PERF_VIEW_COLL) perf_draw_collision();", level)
        self.assertIn("else if (perf_view == PERF_VIEW_MODELS) perf_draw_models();", level)

    def test_all_actor_kinds_named(self):
        gameplay_h = text("src/gameplay.h")
        m = re.search(r"enum \{ GP_CREW,(.*?)GP_KINDS \};", gameplay_h, re.S)
        self.assertIsNotNone(m)
        names = [n.strip() for n in ("GP_CREW," + m.group(1)).split(",") if n.strip()]
        self.assertEqual(len(names), 11)                    # CP_ACTOR_KINDS


if __name__ == "__main__":
    unittest.main()
