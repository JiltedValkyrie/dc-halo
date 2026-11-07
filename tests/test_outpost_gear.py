"""#80 OUTPOST GEAR (her order 2026-11-07): the buy terminal's third tab, BIOFOAM (code name ADRENALINE; 250, three a run, auto revive with the over shield) and OVERSHIELD (150, the pickup's state at once).
The rules are host tested by tests/ff_terminal_test.c (test_ff_terminal.py runs it); level.c cannot be built on the host, so these are the source rules of its wiring."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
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

    def test_revive_comes_before_the_downed_state(self):
        frame = body("static void firefight_allies_frame(float dt) {")
        hook = frame.index("fft_adrenaline_revive(gameplay.player.dead, ff_allies.player_state == FFA_ALIVE,")
        self.assertLess(hook, frame.index("ffa_frame(&gameplay, &ff_allies, dt"))   # before ffa_frame downs or loses him
        step = frame[hook:frame.index("ffa_frame(&gameplay")]
        self.assertLess(step.index("ff_term.adren_used++;"), step.index("firefight_player_up();"))
        self.assertIn("gameplay_debug_give(&gameplay, 1, 0);", step)   # the over shield pickup's own state
        self.assertNotIn("ffa_event", step)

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
        self.assertIn("uint8_t adren_bought, adren_used, adren_block;", LEVEL)
        self.assertIn("memset(&ff_term, 0, sizeof(ff_term));", LEVEL)   # level_firefight's run reset zeroes them; nothing in the save
        award = body("static void firefight_outpost_award(uint32_t score, int won) {")
        self.assertIn("ff_term.adren_bought = ff_term.adren_used = ff_term.adren_block = 0;", award[award.index("#endif"):])   # Parity S3: the run's end too, every build, as loot_spent

    def test_biofoam_text(self):   # Gouache final 2026-11-07: the player-visible name and the GEAR notes
        self.assertIn('{ FFT_G_ADRENALINE, FFT_COST_ADRENALINE, "BIOFOAM" }', FFT)
        self.assertNotIn('"ADRENALINE', LEVEL + FFT)
        self.assertIn('"BIOFOAM  %u LEFT"', LEVEL)
        draw = body("static void firefight_terminal_draw(void) {")
        self.assertIn('"Get back up where you fell. One charge each time, 3 a run." : "A full overshield, at once."', draw)
        self.assertLess(draw.index("ff_term.note, MW_WARN"), draw.index("Get back up"))   # the warn note wins while shown


if __name__ == "__main__":
    unittest.main()
