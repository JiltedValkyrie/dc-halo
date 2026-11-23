"""FRAME FAR (her ruling 2026-10-28; rule perf-T 2026-10-29, src/framefar.h): while the frame's own work runs over budget, non-hero characters (enemies and
allies) that OpenCE draws near take their far geometry, one at a time, the furthest first. Source pins for the rule, its exclusions and its wiring."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
FRAMEFAR = (ROOT / "src" / "framefar.h").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Numbers(unittest.TestCase):
    """perf-T (2026-10-29): the rule lives in src/framefar.h, host tested in C (tests/framefar_test.c): one character a step with a dwell, furthest first,
    step 0 the hand armour detail (first down, last up), the arms last down / first up, a sticky set by placement id, restore only with headroom > cost + 1.5 ms, back-off, and a replay of a jittery
    AI-noise frame-time trace that must flip at least 10x less than the old wall-time rule."""

    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "framefar_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/framefar_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("framefar_test: ok", run.stdout)

    def test_thresholds(self):
        num = {k: float(v) for k, v in re.findall(r"#define (FF_[A-Z_]+) ([0-9.]+)f", FRAMEFAR)}
        self.assertLess(num["FF_SLOW_MS"], 33.37)                    # work, not wall time: under the 30 CAP frame
        self.assertLess(num["FF_BUDGET_MS"], num["FF_SLOW_MS"])      # restores need room below where drops start
        self.assertEqual(num["FF_MARGIN_MS"], 1.5)                   # a change never costs more than it saves
        self.assertEqual((num["FF_DOWN_S"], num["FF_DWELL_S"], num["FF_UP_S"], num["FF_UP_MAX_S"]), (0.25, 0.25, 4.0, 16.0))
        self.assertIn("FF_BUDGET_MS - f->ema_ms > up_cost_ms + FF_MARGIN_MS", FRAMEFAR)


class FrameFarTests(unittest.TestCase):
    def test_exclusions(self):
        rule = body("static inline int frame_far_eligible(")
        for term in ("!cinema_mode", "!cinematic_on", "!gallery_on", "m->character", "!m->hero", "!m->chief", "!m->cortana", "!pl->vehicle", "!pl->seated",
                     "!pl->bot", "player_foot_placement"):
            self.assertIn(term, rule)

    def test_sticky_set_no_rerank(self):
        """perf-T: the set is placement ids, never re-ranked by distance or clamped to the characters seen this frame (the a50 pops)."""
        frame = body("static void frame_far_frame(void) {")
        self.assertNotIn("qsort", frame)
        self.assertNotIn("timer_us_gettime64", frame)   # input = work (frame_profile), never wall time between passes
        self.assertIn("frame_work(&work, &dt);", frame)   # #260: the work sum lives in frame_work, shared with the lamps' fade
        self.assertIn("frame_profile.last_us[FP_VBLANK] + frame_profile.last_us[FP_OVERLAY]", body("static __attribute__((noinline)) void frame_work("))
        far = body("static inline int frame_far(")
        self.assertNotIn("(unsigned)(pl - placements)", far)   # never the frame's placement index (sync_actor_models rebuilds the actors' every frame)
        self.assertIn("const int key = frame_far_key(pl);", far)
        self.assertIn("if (key < 0 || (frame_far_hold_aim && key == frame_far_held)) return 0;", far)
        # v43 DYNAMIC: the aim target (or the last one) is taken out of the far set at once and never noted
        self.assertIn("if (key != frame_far_held) { frame_far_held = key; framefar_forget(&ff_ctl, (unsigned)key); }", frame)
        self.assertIn("frame_far_held = -1;", body("static void frame_far_level_reset(void) {"))
        self.assertIn("return framefar_in(&ff_ctl, id);", far)
        self.assertIn("if ((f->far[i].unseen_s += dt) >= FF_PRUNE_S) framefar_remove(f, i);", FRAMEFAR)

    def test_reset_with_the_placements(self):
        """Review fix (2026-10-29): the far set names this level's placements and actors, so it is cleared wherever the placements are freed and rebuilt (level
        load, resident retry, BSP switch), as lod_pressure is; a never-reset static is safe too (framefar.h primes a zero struct, tests/framefar_test.c)."""
        self.assertIn("frame_far_level_reset();", body("static void unload_models(void) {"))
        self.assertIn("frame_far_level_reset();", body("static void unload_models_resident(void) {"))
        load = LEVEL[LEVEL.index("placement_light = NULL;\n    placement_halo = NULL;\n    placement_count = static_placement_count = 0;"):]
        self.assertLess(load.index("frame_far_level_reset();"), load.index("placements = calloc(placement_capacity"))
        self.assertLess(LEVEL.index("static void frame_far_level_reset(void);"), LEVEL.index("static void unload_models(void) {"))   # declared before its first caller
        self.assertIn("if (!f->ready) framefar_prime(f);", FRAMEFAR)

    def test_stable_keys_and_gone_characters(self):
        """Review fix (2026-10-29): the far set is keyed per character, not by the placement index sync_actor_models reassigns every frame: a static placement
        keeps its index, a live actor is FF_KEY_ACTOR | its persistent id, a body FF_KEY_BODY | its actor id and corpse slot. An actor or body with no placement
        this frame leaves the set (framefar_keep_listed), and every reused row is forgotten before gameplay_forget_actor (forget_actor)."""
        key = body("static int frame_far_key(const placement_t *pl) {")
        self.assertIn("FF_KEY_ACTOR | (gameplay.actors[pl->actor].id & 0x3FFFu)", key)
        self.assertIn("FF_KEY_BODY | ((c->actor_id & 0x1FFu) << 5) | (unsigned)(pl->corpse - 1)", key)
        self.assertIn("return idx < static_placement_count && idx < FF_KEY_ACTOR ? (int)idx : -1;", key)
        frame = body("static void frame_far_frame(void) {")
        self.assertIn("framefar_keep_listed(&ff_ctl, FF_KEY_ACTOR, live, live_n);", frame)
        self.assertLess(frame.index("framefar_keep_listed("), frame.index("framefar_step("))
        self.assertIn("static void forget_actor(uint32_t id) { frame_far_forget_actor(id); gameplay_forget_actor(&gameplay, id); }", LEVEL)
        # every other call goes through the wrapper (a reused row never inherits a far state)
        self.assertEqual(LEVEL.count("gameplay_forget_actor("), 1)

    def test_wired_into_draw_models(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertNotIn("frame_far_frame()", draw)
        # 7bb38dae (#458): the aimed enemy (aim_pin) never takes its far mesh here
        self.assertIn("if (mode == IMPOSTOR_DRAW_NEAR && !aim_pin && (int)placement_order[k].i != near_ally && frame_far(m, pl, dist2, !translucent && !balanced_far(m, pl)))", draw)   # #429: not the nearest ally inside the character LOD line;   # only OpenCE's near ones, bias only to far
        self.assertLess(draw.index("mode = placement_lod_mode(&lod_in);"), draw.index("frame_far(m, pl, dist2,"))
        world = body("static void render_world(void) {")
        self.assertLess(world.index("frame_far_frame();"), world.index("dd_frame();"))   # once a frame, S1 before dd_frame reads frame_far_sat

    def test_restore_cost_from_vertices(self):
        """A restore's cost is the character's near-minus-far vertices x FF_US_PER_VERT, taken at load."""
        self.assertIn("m->ff_cost_us = m->far_lighter ? frame_far_cost(m, play_tier, play_tier, 1) : 0;", LEVEL)
        self.assertIn("memcpy(&vertex_count, m->data + m->off[6] + (first_part + q) * 40 + 8, 4);", body("static unsigned model_geom_verts("))
        self.assertIn("if (note) framefar_note(&ff_ctl, id, dist2, m->ff_cost_us);", body("static inline int frame_far("))

    def test_gated_by_object_detail_dynamic(self):
        """User 2026-10-28: FRAME FAR runs only with OBJECT DETAIL DYNAMIC (menu value 0, the Balanced tier's models); every other value runs without it."""
        self.assertTrue(body("static inline int frame_far_eligible(").lstrip().split("return", 1)[1].lstrip().startswith("frame_far_on &&"))
        self.assertIn("if (!frame_far_on) { if (ff_ctl.ready) frame_far_level_reset(); return; }", body("static void frame_far_frame(void) {"))
        reset = body("static void frame_far_level_reset(void) {")
        for term in ("framefar_reset(&ff_ctl);", "frame_far_seen = 0; frame_far_arms_low = frame_far_sat = frame_far_hands_shed = 0;"):
            self.assertIn(term, reset)
        apply = body("static void video_apply_options(const video_t *video) {")
        self.assertIn("frame_far_on = video && video_object_dynamic(video->object_detail);", apply)
        # the tier the engine reads is never the menu value: DYNAMIC -> Balanced tier, 1..4 -> 0..3 (menu.h video_object_tier)
        self.assertIn("object_detail = &impostor_detail_levels[video_object_tier(video ? video->object_detail : -1)];", apply)
        self.assertIn("hero_tier = (unsigned)(object_detail - impostor_detail_levels);", apply)
        menu_h = (ROOT / "src" / "menu.h").read_text(encoding="utf-8")
        self.assertIn("#define VIDEO_OBJECT_DYNAMIC_STRONG 0", menu_h)
        self.assertIn("#define VIDEO_OBJECT_DYNAMIC 5", menu_h)
        self.assertIn("frame_far_hold_aim = video && video->object_detail == VIDEO_OBJECT_DYNAMIC;", apply)   # STRONG: no hold
        self.assertIn("if (video_object_dynamic(object_detail)) return VIDEO_DETAIL_BALANCED;", menu_h)

    def test_verbose_row(self):
        frame = body("static void frame_far_frame(void) {")
        self.assertIn('printf("FRAME FAR %u of %u characters far%s%s\\n", ff_ctl.n, frame_far_seen, frame_far_hands_shed ? ", hand detail off" : "", frame_far_arms_low ? ", arms low" : "");', frame)
        self.assertIn("show_stats >= 2", frame)

    def test_arms_drop_last_recover_first(self):
        """User 2026-10-28: the first person arms follow DYNAMIC too: Halo's lod0 hands once every character in view is far and frames are still slow;
        back first. Never when the arms were not drawn (zoom, cutscene, seat, third person)."""
        step = FRAMEFAR[FRAMEFAR.index("static inline int framefar_step("):]
        self.assertIn("const int arms_down = down < 0 && arms_drawn && !f->arms_low;", step)
        self.assertIn("else f->arms_low = 1;   /* every character in view already far: the arms go last */", step)
        self.assertLess(step.index("if (f->arms_low) f->arms_low = 0;"), step.index("else if (up >= 0) framefar_remove(f, (unsigned)framefar_find(f, f->seen[up].id));"))   # arms first
        self.assertIn("if (!arms_drawn) f->arms_low = 0;", step)
        frame = body("static void frame_far_frame(void) {")
        self.assertIn("framefar_step(&ff_ctl, work, dt, FRAME_FAR_ARMS_DROPPABLE, fp_arms_detail_pass && frame_far_hands_live(), !dd_on || dyndist_s1_may_recover(&dd_ctl));", frame)
        self.assertNotIn("arms_cost_us", frame)   # F85: the arms are Halo's low at every preset: no restore cost is ever set (the controller can never take a last drop that is already taken)
        self.assertIn("#define FRAME_FAR_ARMS_DROPPABLE 0", LEVEL)
        view = body("static void draw_viewmodel(int translucent) {")
        self.assertIn("fp_arms_tier = MODEL_TIER_PERFORMANCE; }", view)   # F85 (her ruling 2026-10-31): Halo's low hands at every preset, latched on the opaque pass; the last FRAME FAR drop has nothing left to take
        self.assertIn("draw_tier = fp_arms_tier;", view)
        self.assertNotIn("fp_arms_drawn", LEVEL)   # set only, never read once the arms became low at every preset
        self.assertIn("draw_tier = fp_arms_tier;", body("static void draw_hero_detail(void) {"))   # the hands' detail pass draws the geometry the opaque pass drew (restored, S1-gated)
        # nothing about the arms in the character rule: the Chief body, Cortana and vehicles stay excluded
        self.assertNotIn("armsmodel", body("static inline int frame_far_eligible("))

    def test_first_stage_of_one_budget(self):
        """Her requests B/C/D (2026-10-29): FRAME FAR is S1 of dyndist.h's one budget. It reports saturation (nothing left to drop) to dd_frame, and gives
        characters back only while DRAW DISTANCE and DETAIL DISTANCE DYNAMIC are at their top; without DRAW DISTANCE DYNAMIC it recovers as before."""
        frame = body("static void frame_far_frame(void) {")
        self.assertIn("frame_far_sat = ff_ctl.sat;", frame)
        self.assertIn("f->sat = (f->hands_shed || !hands_drawn) && down < 0 && (f->arms_low || !arms_drawn);", FRAMEFAR)   # step 0 (the hand detail) taken too, or no pass to shed
        self.assertLess(FRAMEFAR.index("f->sat = (f->hands_shed || !hands_drawn) && down < 0"), FRAMEFAR.rindex("f->seen_n = 0;"))   # read before the notes are consumed
        self.assertIn("!dd_on || dyndist_s1_may_recover(&dd_ctl)", frame)
        self.assertIn("dyndist_stages(&dd_ctl, frame_far_on, frame_far_sat, player_vehicle >= 0, ug_frame());", body("static void dd_frame(void) {"))

    def test_hand_detail_step_zero(self):
        """Her ruling 2026-10-29 (lead confirmed): the first person hands' armour detail pass (draw_hero_detail) is S1's step 0, the FIRST thing it sheds and
        the LAST it gives back (after every character and the arms). framefar.h hands_shed reaches dd_ctl through dyndist_s1_shed every frame, DRAW DISTANCE
        DYNAMIC or not; the draw side reads dyndist_s1_active(&dd_ctl). Numbers in tests/framefar_test.c."""
        step = FRAMEFAR[FRAMEFAR.index("static inline int framefar_step("):]
        self.assertIn("const int hands_down = hands_drawn && !f->hands_shed;", step)
        self.assertLess(step.index("if (hands_down) f->hands_shed = 1;"), step.index("else if (down >= 0) framefar_add(f, &f->seen[down]);"))   # before any character
        self.assertIn("const int hands_up = hands_drawn && f->hands_shed && !f->arms_low && up < 0 && f->n == 0;", step)   # back last: far set empty, arms back
        self.assertLess(step.index("else if (up >= 0) framefar_remove("), step.index("else f->hands_shed = 0;"))
        self.assertIn("hands_up ? (float)FF_HANDS_COST_US", step)   # the same headroom rule, its own cost
        self.assertIn("#define FF_HANDS_TRIS 990u", FRAMEFAR)
        self.assertIn("#define FF_HANDS_COST_US ((unsigned)((float)FF_HANDS_TRIS * FF_US_PER_VERT))", FRAMEFAR)
        frame = body("static void frame_far_frame(void) {")
        self.assertIn("frame_far_hands_shed = ff_ctl.hands_shed;", frame)
        dd = body("static void dd_frame(void) {")
        self.assertIn("dyndist_s1_shed(&dd_ctl, frame_far_hands_shed && frame_far_hands_live());", dd)
        self.assertIn("if (!dd_on) dyndist_stages(&dd_ctl, frame_far_on, frame_far_sat, 0, 0);", dd)
        self.assertLess(dd.index("dyndist_s1_shed(&dd_ctl, frame_far_hands_shed"), dd.index("if (!dd_on || gallery_on"))   # every frame, held or not
        self.assertNotIn("hands_shed", body("static void draw_hero_detail(void) {"))   # the draw side reads dyndist_s1_active only

    def test_hand_detail_draw_gate(self):
        """Step 0 sheds nothing unless the draw side skips the pass: draw_hero_detail's hands branch and the opaque pass's fp_arms_detail both carry
        !dyndist_s1_active(&dd_ctl) (propstrees' lane; this pin fails while the gate is missing)."""
        self.assertIn("if (fp_arms_detail && armsmodel && armsmodel->detail && !dyndist_s1_active(&dd_ctl)) {", body("static void draw_hero_detail(void) {"))
        view = body("static void draw_viewmodel(int translucent) {")
        line = next(l for l in view.splitlines() if "fp_arms_detail = armsmodel->detail" in l)
        self.assertIn("!dyndist_s1_active(&dd_ctl)", line)

    def test_hand_detail_only_when_drawn(self):
        """Step 0 is spent only while the hands' armour pass would be drawn (ARMOUR DETAIL on, arms drawn, a detail map), and only in campaign play;
        the shed reaching dd_ctl is cleared off DYNAMIC, in FIREFIGHT / OUTPOST, paused, in cutscenes and the gallery."""
        step = FRAMEFAR[FRAMEFAR.index("static inline int framefar_step("):]
        self.assertIn("int arms_drawn, int hands_drawn, int may_recover)", step)
        self.assertIn("if (!hands_drawn) f->hands_shed = f->n > 0 || f->arms_low;", step)
        self.assertLess(step.index("if (!hands_drawn) f->hands_shed"), step.index("f->sat = "))
        view = body("static void draw_viewmodel(int translucent) {")
        self.assertIn("fp_arms_detail = 0; fp_arms_detail_pass = 0;", view)   # cleared every opaque pass: hidden arms = no pass
        self.assertIn("if (!translucent) fp_arms_detail_pass = DETAIL_PASS && armsmodel->detail && armour_detail && verts_left > 6;", view)
        self.assertNotIn("dyndist_s1_active", next(l for l in view.splitlines() if "fp_arms_detail_pass = DETAIL_PASS" in l))   # the pass but for S1
        self.assertLess(view.index("return;   /* seated"), view.index("fp_arms_detail_pass = DETAIL_PASS"))
        live = body("static inline int frame_far_hands_live(void) {")
        for term in ("frame_far_on", "campaign_mode", "!firefight_mode", "!gallery_on", "!pause_active", "!cinema_mode", "!cinematic_on"):
            self.assertIn(term, live)


if __name__ == "__main__":
    unittest.main()
