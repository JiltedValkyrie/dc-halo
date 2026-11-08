"""FIREFIGHT adversarial review fixes (03_review_fix_1): level.c cannot be built on the host, so each fix is pinned where it lives, with the state that broke it.

1. A revive's invulnerability (ff_invuln_left, 2 s) that is still running when the run ends is read by level_view on every frame of the NEXT campaign:
   leaving through the pause menu's QUIT RUN or the CARNAGE REPORT within 2 s of a revive made the next campaign immortal.
2. The overlay's SETTINGS pages set pause_menu->campaign_active (they are the pause menu); main.c's FIREFIGHT branch never reset it, so the main menu then locked
   the video presets and B on the main menu went to the pause page.
3. firefight_wave_end puts the wave's score into ff.score but ff.wave (kills, style) lives until the next wave starts: during BREAK and FINISH the HUD, the overlay,
   firefight_over and firefight_record_run added the same wave a second time.
4. VICTORY screen: START opens the overlay, B (or A on RESUME) closes it, and the same held button was an edge for the director (prev_back / prev_accept were 0
   while the overlay was open): the press that closed the overlay was FINISH (report, run ends) or ENDLESS.
5. Chat: typing with the keyboard pulled could only be left by Esc / Enter (input zeroed for the rest of the run); B cancelling the wheel while the opening D-pad
   direction was still held reopened it and the release sent the wedge; a long START with no bots (no wheel) did nothing, not even the overlay.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class RunExitState(unittest.TestCase):
    def test_the_revive_invulnerability_does_not_leave_the_run(self):
        exit_path = body("int level_firefight(")
        after_loop = exit_path[exit_path.index("firefight_mode = 0;"):]
        self.assertIn("ff_invuln_left = 0.0f;", after_loop.split("firefight_gravity(1.0f);")[0])
        # the use that leaks: level_view reads it every frame, in or out of FIREFIGHT
        self.assertIn("gameplay.player.invulnerable=god_now || !campaign_armed || ff_invuln_left>0.0f;", LEVEL)

    def test_the_menu_keeps_its_campaign_flag_over_a_run(self):
        run = body("int level_firefight(")
        self.assertIn("const int menu_campaign_active = pause_menu ? pause_menu->campaign_active : 0;", run)
        self.assertLess(run.index("const int menu_campaign_active"), run.index("level_set_map_folder((unsigned)host, host_folder);"))
        self.assertLess(run.index("level_set_map(entry_map);"), run.index("pause_menu->campaign_active = menu_campaign_active;"))
        # the writer it undoes
        self.assertIn("pause_menu->page = PAGE_MAIN; pause_menu->campaign_active = 1;", body("static int firefight_overlay_frame(void) {"))


class WaveScoreOnce(unittest.TestCase):
    def test_a_closed_wave_is_not_added_again(self):
        self.assertIn("uint8_t wave_closed;", LEVEL)
        helper = re.search(r"static int ff_open_wave_score\(int wave, float health\) \{[^\n]*\}", LEVEL).group()
        self.assertIn("ff.wave_closed || wave <= 0 ? 0 : ff_step_score(ff_wave_score(wave, ff.wave.kill_pts, health, ff.wave.style), ff.dir.step)", helper)   # DIFFICULTY: at the run's step, as a closed wave
        end = body("static void firefight_wave_end(int wave, int by_timer) {")
        self.assertLess(end.index("ff.score += gained;"), end.index("ff.wave_closed = 1;"))
        tick = body("static void firefight_tick(float dt, int accept, int back) {")
        start = tick[tick.index("if (events & FF_EV_WAVE_START) {"):]
        self.assertLess(start.index("ff_wave_reset(&ff.wave);"), start.index("ff.wave_closed = 0;"))
        # every run total goes through the helper; nothing adds ff_wave_score by hand any more
        outside = LEVEL.replace(helper, "")
        sites = [m.start() for m in re.finditer(r"ff_wave_score\(", outside)]
        self.assertEqual(len(sites), 0, "only the helper calls ff_wave_score; firefight_wave_end scores through ff_wave_close (firefight_waves.h)")
        self.assertEqual(outside.count("ff_open_wave_score("), 4)   # overlay SCORE, HUD score, firefight_over, firefight_record_run

    def test_wave_end_comes_before_wave_start_in_one_step(self):
        # a wave that is beaten with units alive starts the next one in the same step: both events, closed then reopened
        tick = body("static void firefight_tick(float dt, int accept, int back) {")
        self.assertLess(tick.index("if (events & FF_EV_WAVE_END)"), tick.index("if (events & FF_EV_WAVE_START)"))


class VictoryScreenInput(unittest.TestCase):
    def test_the_press_that_closed_the_overlay_is_not_finish_or_endless(self):
        tick = body("static void firefight_tick(float dt, int accept, int back) {")
        self.assertIn("static uint8_t prev_accept, prev_back, prev_overlay;", tick)
        guard = "if (prev_overlay && !ff_overlay.open) { prev_accept = (uint8_t)accept; prev_back = (uint8_t)back; }"
        self.assertIn(guard, tick)
        self.assertLess(tick.index(guard), tick.index("const int accept_edge"))
        self.assertIn("prev_overlay = (uint8_t)ff_overlay.open;", tick)
        self.assertLess(tick.index("prev_overlay = (uint8_t)ff_overlay.open;"), tick.index("const int accept_edge"))


class ChatInput(unittest.TestCase):
    def setUp(self):
        self.fn = body("static int firefight_chat_input(")

    def test_typing_ends_when_the_keyboard_goes(self):
        self.assertIn("if (ff_allies_ready && c->typing && !in->have_keyboard) { c->typing = 0; c->len = 0; c->text[0] = 0; }", self.fn)
        self.assertLess(self.fn.index("!in->have_keyboard"), self.fn.index("const int typed = ff_allies_ready ? ffc_type_update("))

    def test_a_cancelled_wheel_stays_shut_until_the_input_is_let_go(self):
        self.assertIn("static uint8_t was, from_start, consumed, latch;", self.fn)
        raw = self.fn.index("const int hold_raw = hold;")
        self.assertLess(raw, self.fn.index("const int wheel = ff_allies_ready ? ffc_wheel_update("))
        self.assertIn("if (!hold_raw) latch = 0;\n    if (latch) hold = 0;", self.fn)
        self.assertIn("if (wheel == FFC_WHEEL_CANCELLED && hold_raw) latch = 1;", self.fn)
        self.assertLess(self.fn.index("if (wheel == FFC_WHEEL_CANCELLED && hold_raw) latch = 1;"), self.fn.index("return typing || wheel != FFC_WHEEL_NONE;"))

    def test_a_long_start_with_no_bots_is_still_the_overlay(self):
        self.assertIn("held >= FF_WHEEL_HOLD_S && c->bots_present) from_start = 1;", self.fn)


class ReviewFix2(unittest.TestCase):
    """03_review_fix_2: the 'not fixed' items of the review that were plain bugs."""

    def test_the_player_hurting_a_bot_is_friendly_fire_not_a_shot_hit(self):
        event = body("static void combat_event(")
        hurt = event[event.index("kind==GP_EVENT_ACTOR_HURT && ((int)target[2]&1)) {"):]   # bit 0 the player's hit (bit 1 an explosion, #111)
        hurt = hurt[:hurt.index("    }") + 5]
        self.assertIn("if(ff_is_bot_id(id)) { if(ff_allies_ready) ffa_event(&ff_allies,FFA_E_FRIENDLY_FIRE,(int)(id-FF_BOT_ROW0)+1,target[1]*100.0f); }", hurt)
        self.assertIn("else ffrep_on_hit(&ff.rep);", hurt)

    def test_the_edge_statics_start_again_with_each_run(self):
        self.assertIn("static void ff_input_reset(void) { ff_chat_fresh = ff_chat_prime = ff_tick_fresh = 1; }", LEVEL)
        run = body("int level_firefight(")
        self.assertLess(run.index("ff_tp_reset();"), run.index("ff_input_reset();"))
        chat = body("static int firefight_chat_input(")
        self.assertIn("if (ff_chat_fresh) { ff_chat_fresh = 0; held = 0.0f; from_start = consumed = latch = 0; was = (uint8_t)in->start; pad_prev = in->pad; memset(&ff_bhold, 0, sizeof(ff_bhold)); key_diag = 0; }", chat)
        self.assertIn("memcpy(c->keys_prev, in->keys, sizeof(c->keys_prev));", chat)   # an Enter / T held at the run's first tick is not a press
        tick = body("static void firefight_tick(float dt, int accept, int back) {")
        self.assertIn("if (ff_tick_fresh) { ff_tick_fresh = 0; prev_accept = (uint8_t)accept; prev_back = (uint8_t)back; prev_overlay = (uint8_t)ff_overlay.open; }", tick)

    def test_the_controls_tab_types_only_with_a_keyboard(self):
        draw = body("static void firefight_overlay_draw(void) {")
        self.assertIn("if (ff_keyboard_seen || pause_menu->controls.scheme == SCHEME_KEY_MOUSE) mw_text_fit(s, MW_FONT_SMALL, 54, 378, \"TYPE: T OR ENTER", draw)
        self.assertIn("ff_keyboard_seen=cin.have_keyboard;", LEVEL)

    def test_a_bot_without_an_actor_is_asked_for_again_then_downed(self):
        frame = body("static void firefight_allies_frame(float dt) {")
        self.assertIn("const int ghost = ffa_ghost_step(&ff_ghost, &ff_allies, i, dt);", frame)
        self.assertIn("if (ghost == FFA_GHOST_RETRY) {", frame)
        self.assertIn("else if (ghost == FFA_GHOST_DOWN) ffa_bot_died(&ff_allies, i + 1, b->pos);", frame)
        self.assertLess(frame.index("const int ghost ="), frame.index("ffa_frame(&gameplay, &ff_allies"))   # before the plans: no bot without an actor is steered
        self.assertIn("memset(&ff_ghost, 0, sizeof(ff_ghost));", body("static void firefight_allies_start(void) {"))


if __name__ == "__main__":
    unittest.main()
