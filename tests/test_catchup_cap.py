"""F-FRAMETIME-CATCHUP (Lead 2026-11-06): the adaptive catch-up cap (src/catchup_cap.h), the step/tick diagnostics rows and their wiring in level.c / gameplay.c.

The state machine is compiled with the host gcc and fed synthetic frame times: it enters only after a full second of frames over 100 ms (one frame at or under 100 ms starts the second again),
holds on frames between 50 and 100 ms, leaves after 3 frames in a row under 50 ms, never moves at 30 fps (or 20 fps), and treats a 1 s frame (a load, a pause) as no evidence either way.
MP: the cap is half the full cap rounded up (6 -> 3). Campaign (F-ONE-TICK): 1 tick, 2 only while frames are over 66.7 ms (on after one, off after 3 in a row under 60 ms). The behaviour of gameplay_update under a halved cap is tests/gameplay_test.c (run by test_weapons). The row formats
and the wiring (reset at a level start, AI / FIREFIGHT / MP walk dt follow the cap, the ring is filled inside the hitch frame and printed a frame later) are source pins."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
GAMEPLAY = (ROOT / "src/gameplay.c").read_text(encoding="utf-8", errors="replace")
HEADER = (ROOT / "src/catchup_cap.h").read_text(encoding="utf-8")

HARNESS = r'''
#include <stdio.h>
#include "catchup_cap.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int feed(catchup_t *c, unsigned n, uint32_t us) { int changes = 0; for (unsigned i = 0; i < n; i++) changes += catchup_frame(c, us); return changes; }
int main(void) {
    catchup_t c; catchup_reset(&c);
    CHECK(catchup_cap(&c, 2) == 2 && catchup_cap(&c, 6) == 6, "full at rest");
    /* never at 30 fps, 20 fps, 15 fps (66 ms) or a run of 100 ms frames: not over the threshold */
    CHECK(feed(&c, 5000, 33333) == 0 && !c.reduced, "30 fps");
    CHECK(feed(&c, 5000, 50000) == 0 && !c.reduced, "20 fps");
    CHECK(feed(&c, 5000, 66666) == 0 && !c.reduced, "15 fps");
    CHECK(feed(&c, 5000, 100000) == 0 && !c.reduced, "exactly 100 ms is not over");
    /* enter: frames of 110 ms, the tenth makes the second */
    catchup_reset(&c);
    CHECK(feed(&c, 9, 110000) == 0 && !c.reduced, "9 x 110 ms = 990 ms: not yet");
    CHECK(catchup_frame(&c, 110000) == 1 && c.reduced, "the 10th x 110 ms enters");
    CHECK(c.slow_frames == 10 && c.slow_us == 1100000u, "the entering run is kept for the log: %u frames %u us", (unsigned)c.slow_frames, (unsigned)c.slow_us);
    CHECK(catchup_cap(&c, 2) == 1 && catchup_cap(&c, 6) == 3, "halved: 2 -> 1, 6 -> 3");
    /* hold: 50..100 ms frames keep it, any number */
    CHECK(feed(&c, 400, 60000) == 0 && c.reduced, "60 ms frames hold");
    CHECK(feed(&c, 400, 50000) == 0 && c.reduced, "exactly 50 ms is not under: holds");
    CHECK(feed(&c, 400, 120000) == 0 && c.reduced, "slow frames hold");
    /* leave: needs 3 in a row; a slow frame between starts the count again */
    CHECK(feed(&c, 2, 40000) == 0 && c.reduced, "2 fast frames: not yet");
    CHECK(catchup_frame(&c, 70000) == 0 && c.reduced, "a 70 ms frame resets the count");
    CHECK(feed(&c, 2, 30000) == 0 && c.reduced, "2 fast again");
    CHECK(catchup_frame(&c, 30000) == 1 && !c.reduced && catchup_cap(&c, 2) == 2, "the third in a row leaves");
    /* a flapping console: 90 ms frames broken by one 70 ms frame every 5 never enters (needs a full second of them in a row) */
    catchup_reset(&c);
    int changes = 0;
    for (int i = 0; i < 2000; i++) changes += catchup_frame(&c, i % 5 == 4 ? 70000 : 110000);
    CHECK(changes == 0 && !c.reduced, "a 70 ms frame in every 5 keeps it out");
    /* a load (1 s or more) is no evidence: it neither enters nor leaves, it restarts the counters */
    catchup_reset(&c);
    feed(&c, 9, 110000);
    CHECK(catchup_frame(&c, 49000000u) == 0 && !c.reduced && c.slow_us == 0, "a 49 s load frame does not enter and clears the run");
    feed(&c, 9, 110000);
    CHECK(!c.reduced, "the 9 frames after a load: still a run of 9 only");
    /* F-ONE-TICK campaign floor: 1 tick at 30 / 20 / 15 fps, 2 after one frame over 66.7 ms, back to 1 after 3 in a row under 60 ms */
    catchup_t f; catchup_reset(&f);
    int fl = 0;
    for (int i = 0; i < 500; i++) fl += catchup_floor_frame(&f, i % 2 ? 33333 : 66667);
    CHECK(fl == 0 && !f.floor && catchup_campaign_cap(&f) == 1, "30 to 15 fps: 1 tick (slow motion)");
    CHECK(catchup_floor_frame(&f, 70000) == 1 && f.floor && catchup_campaign_cap(&f) == 2, "one frame over 66.7 ms: the 2nd tick");
    CHECK(catchup_floor_frame(&f, 62000) == 0 && f.floor, "60..66.7 ms holds");
    CHECK(catchup_floor_frame(&f, 50000) == 0 && catchup_floor_frame(&f, 50000) == 0 && f.floor, "2 fast frames: not yet");
    CHECK(catchup_floor_frame(&f, 61000) == 0 && f.floor, "a 61 ms frame restarts the count");
    CHECK(catchup_floor_frame(&f, 40000) == 0 && catchup_floor_frame(&f, 40000) == 0 && catchup_floor_frame(&f, 40000) == 1 && !f.floor && catchup_campaign_cap(&f) == 1, "3 in a row under 60 ms: 1 tick");
    CHECK(catchup_floor_frame(&f, 49000000u) == 0 && !f.floor, "a load frame is no evidence");
    feed(&c, 1, 110000);
    CHECK(c.reduced, "the 10th after the load enters");
    CHECK(catchup_frame(&c, 49000000u) == 0 && c.reduced, "a load while reduced keeps the state");
    /* reset (a level start) is the full cap */
    catchup_reset(&c);
    CHECK(!c.reduced && catchup_cap(&c, 6) == 6, "reset");
    /* a long run of mixed good play after a leave stays out */
    for (int i = 0; i < 3000; i++) catchup_frame(&c, 33000 + (uint32_t)(i % 7) * 4000u);
    CHECK(!c.reduced, "30 fps with jitter never enters");
    printf(fails ? "catchup FAILED %d\n" : "catchup ok\n", fails);
    return fails != 0;
}
'''


@unittest.skipUnless(CC, "host compiler unavailable")
class CatchupMachine(unittest.TestCase):
    def test_synthetic_frames(self):
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "catchup.c"
            exe = Path(folder) / "catchup.exe"
            c.write_text(HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("catchup ok", run.stdout)

    def test_thresholds_are_the_ones_lead_called(self):
        for line in ("#define CATCHUP_ENTER_US 100000u", "#define CATCHUP_HOLD_US 1000000u", "#define CATCHUP_LEAVE_US 50000u", "#define CATCHUP_LEAVE_FRAMES 3u", "#define CATCHUP_LOAD_US 1000000u"):
            self.assertIn(line, HEADER)
        self.assertIn("OpenCE game_time.c:393-454", HEADER)   # the DEPARTURE is named where it is made


class CatchupWiring(unittest.TestCase):
    def test_gameplay_update_runs_under_the_cap_in_force(self):
        self.assertIn("unsigned gameplay_step_cap = GP_MAX_STEPS;", GAMEPLAY)
        body = GAMEPLAY[GAMEPLAY.index("void gameplay_update(gameplay_t *g, float dt"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("const unsigned cap = gameplay_step_cap < 1u ? 1u : gameplay_step_cap > GP_MAX_STEPS ? GP_MAX_STEPS : gameplay_step_cap;", body)
        self.assertIn("if (dt > GP_STEP * cap) { g->dropped_ticks++; dt = GP_STEP * cap; }", body)
        self.assertIn("steps++ < cap) {", body)
        self.assertNotIn("steps++ < GP_MAX_STEPS", body)
        self.assertEqual(body.count("gameplay_tick_hook(steps - 1u, "), 2)   # before and after each tick

    def test_every_catch_up_loop_follows_the_cap(self):
        ai = LEVEL[LEVEL.index("static void ai_frame(float dt) {"):]
        ai = ai[:ai.index("\n}\n")]
        self.assertIn("const unsigned step_cap=gameplay_step_cap;", ai)
        self.assertIn("steps++<step_cap;", ai)
        self.assertNotIn("steps++<GP_MAX_STEPS", ai)
        self.assertNotIn("GP_STEP*GP_MAX_STEPS", ai)
        self.assertIn("ticks < gameplay_step_cap; ticks++) ff_route_acc -= GP_STEP;", LEVEL)
        self.assertIn("ticks < gameplay_step_cap; ticks++) ff_bots_acc -= GP_STEP;", LEVEL)
        self.assertIn("dt = shz_fminf(dt, GP_STEP * gameplay_step_cap);", LEVEL)
        self.assertIn("if (due > GP_MAX_STEPS) due = 1u;", LEVEL)   # the load test of mp_level_tick keeps the MAXIMUM: a halved cap must not read a full frame as a load

    def test_state_is_fed_once_a_frame_and_reset_at_a_level_start(self):
        self.assertIn("catchup_reset(&catchup);gameplay_step_cap=DCE_MULTIPLAYER ? GP_MAX_STEPS : 1u;", LEVEL)
        end = LEVEL[LEVEL.index("static void ft_frame_end(void) {"):]
        end = end[:end.index("\n}\n")]
        self.assertIn("if (catchup_frame(&catchup, f_us)) catchup_apply();", end)   # MP
        self.assertIn("if (catchup_floor_frame(&catchup, f_us)) catchup_apply();", end)   # campaign, F-ONE-TICK
        self.assertIn("const uint32_t f_us = (uint32_t)frame_profile.last_total;", end)
        self.assertIn("ft_frame_diag(f_us);", end)
        self.assertEqual(LEVEL.count("ft_frame_end();"), 1)
        self.assertLess(LEVEL.index("    if(frame_profile.hitch_new) {"), LEVEL.index("    ft_frame_end();"))   # after the hitch rows of that frame
        apply = LEVEL[LEVEL.index("static void catchup_apply(void) {"):]
        apply = apply[:apply.index("\n}\n")]
        self.assertIn("gameplay_step_cap = catchup_cap(&catchup, GP_MAX_STEPS);", apply)
        self.assertIn("gameplay_step_cap = catchup_campaign_cap(&catchup);", apply)
        self.assertIn("if (catchup_rows >= 8u) return;", apply)   # one row a change, 8 a session, in every image
        self.assertIn('"CATCHUP cap %u -> %u: %lu frames over %u ms in %lu ms (mean %lu ms)\\n"', apply)
        self.assertIn('"CATCHUP cap %u -> %u: %u frames in a row under %u ms\\n"', apply)


class DiagnosticRows(unittest.TestCase):
    def test_ring_size_and_pump(self):
        self.assertIn("#define FT_RING_LINES 13u", LEVEL)
        self.assertIn("#define FT_LINE 240u", LEVEL)   # 13 x 240 = 3120 B, malloc'd on the first hitch only (phase 2 added the collision rows)
        self.assertIn("if (!ft_ring) ft_ring = malloc(FT_RING_LINES * FT_LINE);", LEVEL)
        pump = LEVEL[LEVEL.index("static void ft_pump(void) {"):]
        pump = pump[:pump.index("\n}\n")]
        self.assertEqual(pump.count("printf("), 1)   # one row a frame
        hitch = LEVEL[LEVEL.index("    if(FT_ON()) ft_pump();"):]
        hitch = hitch[:hitch.index("    ft_frame_end();")]
        self.assertLess(hitch.index("ft_pump();"), hitch.index("ft_hitch_rows(frame_profile.hitches)"))   # the older rows go out before this frame's are queued
        self.assertIn("if(frame_profile.hitches<=40) { printf(", hitch)   # the cap of 40 stays, shared
        self.assertIn("if(FT_ON()) ft_hitch_rows(frame_profile.hitches);", hitch)
        self.assertIn("#define FT_ON() (serial_verbose || CAMDIAG || show_stats >= 2)", LEVEL)
        self.assertIn("#else\n#define FT_ON() 0\n#define ft_before_update(dt) ((void)0)", LEVEL)   # a release image: stubs, no diagnostic code

    def test_row_formats(self):
        rows = LEVEL[LEVEL.index("static void ft_hitch_rows(unsigned n) {"):LEVEL.index("static void ft_window_row(void) {")]
        self.assertIn('"HITCHX1 #%u F %lu map %d %s cap %u/%u | run %u owed %u clamp %u ai %u |"', rows)
        self.assertIn('" t%u %lu/c%lu/a%lu"', rows)
        self.assertIn('" | io %lu | log %lu us prev %lu us"', rows)
        self.assertIn('"HITCHX2 #%u act %u/%u/%u/%u unstick %u |"', rows)
        self.assertIn('" %s %lu/%lu"', rows)
        self.assertIn('" | top %s | mv %lu wk %lu pr %lu/%lu us %lu | %.0f %.0f %.0f veh %d heap %luK"', rows)
        window = LEVEL[LEVEL.index("static void ft_window_row(void) {"):LEVEL.index("static void ft_frame_diag(const uint32_t f_us) {")]
        self.assertIn('"FRAMESUM map %d frames %u F<33 %u <50 %u <67 %u <100 %u >=100 %u | steps/fr %.2f at-cap %u dropped %lu | cap %u/%u %s | mover/tick mv %.1f pr %.1f/%.1f us %lu capped %u | worst %lu ms at %.0f %.0f %.0f"', window)
        end = LEVEL[LEVEL.index("static void ft_frame_diag(const uint32_t f_us) {"):]
        end = end[:end.index("\n}\n")]
        self.assertIn("f_us < 33334u ? 0 : f_us < 50000u ? 1 : f_us < 66667u ? 2 : f_us < 100000u ? 3 : 4", end)   # the histogram edges: <33, <50, <67, <100, >=100 ms
        self.assertIn("if (++w->frames >= 120u)", end)
        # F-FRAMESUM-UNDERFLOW: a map start (gameplay_init) or a revert lowers gameplay.dropped_ticks; the window sums each frame's guarded delta, never a count across frames
        self.assertIn("w->dropped += ft.clamp;", end)
        self.assertIn("(unsigned long)w->dropped,", window)
        self.assertIn("ft.clamp = gameplay.dropped_ticks >= ft.drop0 ? gameplay.dropped_ticks - ft.drop0 : 0u;", LEVEL)
        self.assertNotIn("w->drop0", LEVEL)

    def test_lines_fit_the_slot(self):
        # the longest HITCHX1 with 8 ticks and 7 digit numbers, and HITCHX2 with every part over 1 ms, against the 240 byte slot (the snprintf is bounded at FT_LINE + 64 and cut at FT_LINE)
        line1 = "HITCHX1 #40 F 1234 map 10 HALF cap 6/6 | run 6 owed 14 clamp 1 ai 6 |" + "".join(" t%d 123/c120/a12" % t for t in range(1, 7)) + " | io 1234"
        line2 = "HITCHX2 #40 act 32/32/32/32 unstick 1234 |" + "".join(" %s 123/1234" % n for n in ("plyr", "dev", "veh", "settle", "walk", "move", "probe", "corpse", "trace", "sight")) + " | top corpse | mv 1234 wk 12 pr 1234/12345 us 123456 | -1234 -1234 -1234 veh -1 heap 12345K"
        self.assertLess(len(line1), 240 + 64)
        self.assertGreater(len(line2), 240)   # a worst case row is cut at the slot: the head of the row (steps, parts) is the part that matters, and the cut is bounded
        self.assertIn("strncpy(slot, line, FT_LINE - 1u); slot[FT_LINE - 1u] = 0;", LEVEL)

    def test_tick_hook_and_update_site(self):
        update = LEVEL[LEVEL.index("            ft_before_update(dt);"):LEVEL.index("            ft_after_update();", LEVEL.index("            ft_before_update(dt);"))]
        self.assertIn("PROFILE_JOB(FP_AI, gameplay_update(&gameplay,dt,feet,&combat_world));", update)
        self.assertIn("if (mp_level_guest()) gameplay_update_guest(&gameplay, dt);", update)
        self.assertIn("gameplay_tick_hook = FT_ON() ? ft_tick_hook : NULL;", LEVEL)   # nothing hooked in a release image's frame
        self.assertIn("if (FT_ON()) ft_phys_sample(fresh);", LEVEL)


if __name__ == "__main__":
    unittest.main()
