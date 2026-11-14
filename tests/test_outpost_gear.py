"""#80 OUTPOST GEAR (her order 2026-11-07): the buy terminal's third tab, BIOFOAM (code name ADRENALINE; 250, three a run, #117: the action key gets you up while down, EASY one free, with the over shield) and OVERSHIELD (150, the pickup's state at once).
The rules are host tested by tests/ff_terminal_test.c (test_ff_terminal.py runs it); level.c cannot be built on the host, so these are the source rules of its wiring."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings  # noqa: E402  (D2: source() is the English view of a hooked file)
LEVEL = lang_strings.source(ROOT / "src/level.c").replace("\r\n", "\n")
FFT = (ROOT / "src/ff_terminal.h").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Gear(unittest.TestCase):
    def test_prices_and_tab(self):
        self.assertIn("#define FFT_COST_ADRENALINE 250", FFT)
        self.assertIn("#define FFT_COST_OVERSHIELD 150", FFT)
        self.assertIn("#define FFT_ADRENALINE_MAX 3", FFT)
        self.assertIn('{ "WEAPONS", "VEHICLES", "GEAR" }', FFT)

    def test_a_charge_downs_him_before_ffa_frame(self):
        """#117 (her ruling 2026-11-08): no auto revive; a charge held keeps him DOWNED (friends or not) and the run on."""
        frame = body("static void firefight_allies_frame(float dt) {")
        self.assertNotIn("fft_adrenaline_revive", LEVEL + FFT)
        hook = frame.index("if (gameplay.player.dead && ff_allies.player_state == FFA_ALIVE && fft_adrenaline_hold(firefight_biofoam_held(), ff_term.adren_block)) {")
        self.assertLess(hook, frame.index("ffa_frame(&gameplay, &ff_allies, dt"))   # before ffa_frame would lose him with no friend standing
        step = frame[hook:frame.index("ffa_frame(&gameplay")]
        self.assertIn("ff_allies.player_state = FFA_DOWNED;", step)
        self.assertIn("ffv_start(&ff_allies.player_v, gameplay.player_pos);", step)
        self.assertNotIn("adren_used", step)
        self.assertIn("ffa_all_lost(&ff_allies) && !fft_adrenaline_hold(firefight_biofoam_held(), ff_term.adren_block)", frame)

    def test_the_action_key_gets_him_up(self):
        use = body("static void firefight_biofoam_use(int pressed) {")
        self.assertIn("fft_adrenaline_use(ff_allies.player_state == FFA_DOWNED && gameplay.player.dead, firefight_biofoam_held(), ff_term.adren_block, pressed)", use)
        self.assertLess(use.index("ff_term.adren_used++;"), use.index("firefight_player_up();"))
        self.assertLess(use.index("ff_allies.player_state = FFA_ALIVE;"), use.index("firefight_player_up();"))
        self.assertIn("ffv_reset(&ff_allies.player_v);", use)
        self.assertIn("gameplay_debug_give(&gameplay, 1, 0);", use)   # the over shield pickup's own state
        self.assertNotIn("ffa_event", use)
        call = "firefight_biofoam_use((int)((co.pressed>>ACT_RELOAD)&1));"
        self.assertLess(LEVEL.index(call), LEVEL.index("if(campaign_mode && gameplay.player.dead) { zoom_level=-1;"))   # before the dead frame skips the input
        self.assertLess(LEVEL.index("static void firefight_biofoam_use(int pressed) {"), LEVEL.index(call))

    def test_easy_free_charge(self):
        self.assertIn("#define FFT_ADRENALINE_FREE_EASY 1", FFT)
        self.assertIn("ff_term.adren_free = (uint8_t)((cc ? contract_diff : ff_match_level) == FF_DIFF_EASY ? FFT_ADRENALINE_FREE_EASY : 0);", LEVEL)
        self.assertLess(LEVEL.index("memset(&ff_term, 0, sizeof(ff_term));"), LEVEL.index("ff_term.adren_free = (uint8_t)("))
        self.assertIn("return fft_adrenaline_held(ff_term.adren_bought, ff_term.adren_free, ff_term.adren_used);", LEVEL)

    def test_kill_floor_and_volume_block_the_revive(self):
        killz = body("static void firefight_killz(void) {")
        self.assertIn("else ff_term.adren_block = 1;", killz)
        vol = body("static void firefight_kill_volumes(void) {")
        self.assertIn("ff_term.adren_block = 1;", vol)
        self.assertIn("ff_term.adren_block = 0;", body("static void firefight_player_up(void) {"))   # a friend's revive clears it

    def test_buy_and_state(self):
        buy = body("static void firefight_terminal_buy(void) {")
        self.assertIn("if (st == FFT_MAX || st == FFT_CHARGED)", buy)   # refused before any spend
        gear = buy[buy.index("} else if (tab == FFT_TAB_GEAR) {"):buy.index("const int type")]
        self.assertIn("fft_spend(", gear)
        self.assertIn("ff_term.adren_bought++;", gear)
        self.assertIn("gameplay_debug_give(&gameplay, 1, 0);", gear)
        charged = body("static int firefight_terminal_charged(void) {") if False else LEVEL[LEVEL.index("static int firefight_terminal_charged(void)"):][:260]
        for gate in ("shield > 100.0f", "over_charging", "shield_off", "player.dead"):
            self.assertIn(gate, charged)

    def test_counters_reset_with_the_run(self):
        self.assertIn("uint8_t adren_bought, adren_used, adren_block, adren_free;", LEVEL)
        self.assertIn("memset(&ff_term, 0, sizeof(ff_term));", LEVEL)   # level_firefight's run reset zeroes them; nothing in the save
        award = body("static void firefight_outpost_award(uint32_t score, int won) {")
        self.assertIn("ff_term.adren_bought = ff_term.adren_used = ff_term.adren_block = ff_term.adren_free = 0;", award[award.index("#endif"):])   # Parity S3: the run's end too, every build, as loot_spent

    def test_biofoam_text(self):   # Gouache final 2026-11-07: the player-visible name and the GEAR notes
        self.assertIn('{ FFT_G_ADRENALINE, FFT_COST_ADRENALINE, "BIOFOAM" }', FFT)
        self.assertNotIn('"ADRENALINE', LEVEL + FFT)
        self.assertIn('"BIOFOAM  %u LEFT"', LEVEL)
        draw = body("static void firefight_terminal_draw(void) {")
        self.assertIn('(ff_term.adren_free ? "Down? Press to get back up. One free on Easy, 3 more a run." : "Down? Press to get back up where you fell. 3 a run.") : "A full overshield, at once."', draw)   # #117, Gouache final
        self.assertLess(draw.index("ff_term.note, MW_WARN"), draw.index("Down? Press"))   # the warn note wins while shown
        for note in ("Down? Press to get back up. One free on Easy, 3 more a run.", "Down? Press to get back up where you fell. 3 a run."):
            self.assertLessEqual(len(note), 60)
        self.assertIn('snprintf(up, sizeof(up), "%s  BIOFOAM  GET UP   %u LEFT", key, firefight_biofoam_held());', LEVEL)   # #117 the downed prompt, the terminal's key token
        self.assertIn('"%s  %u HELD", it->name, firefight_biofoam_held());', LEVEL)


if __name__ == "__main__":
    unittest.main()
