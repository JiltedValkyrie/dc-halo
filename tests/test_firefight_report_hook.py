"""The CARNAGE REPORT's hooks in level.c / gameplay.c / main.c (src/firefight_report.h): the counters, the report on screen, the death clock skipped in FIREFIGHT, the
FIREFIGHT page after it. Source pins: the hooks are in the game's main loop, which only a boot runs. Run: python tests/test_firefight_report_hook.py"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Hooks(unittest.TestCase):
    def test_the_hooks(self):
        level = read("src/level.c")
        for needle in ('#include "firefight_report.h"', "ffrep_t rep;", "ffrep_reset(&ff.rep);", "ffrep_on_kill(&ff.rep, flags, weapon.kind, ff.wave.run);",
                       "ffrep_on_hit(&ff.rep);", "ffrep_on_pool(&ff.rep, ff.pool_prev, pool);", "ff.rep.rank = rank;", "firefight_report_open(0, accept, back)",
                       "firefight_report_open(1, accept, back)", "ffrep_draw_full(gallery_mw(), &ff.rep, ff_place_name(), ff_side_names[ff.side], ff.report_victory, ff.gameover_buttons ? FFREP_NO_STRIP : 0u, ff_overlay_chat());",   # F38: the run's own place (a contract's, else the ARENA pick)
                       "if(!firefight_mode && !mp_mode && death_timer_expired("):   # F15: a match respawns (mp_level_tick); mp_mode is 0 off MP (level.c), campaign code unchanged
            self.assertIn(needle, level, needle)
        self.assertIn("hit && hit->source == -1 ? 1.0f : 0.0f", read("src/gameplay.c"))   # the player's hit: target[2] of GP_EVENT_ACTOR_HURT
        self.assertIn("menu.page=PAGE_FIREFIGHT;", read("src/main.c"))                      # the report leaves to the FIREFIGHT page

    def test_a_press_not_a_held_button_leaves(self):
        level = read("src/level.c")
        self.assertIn("const int ea = accept && !ff.report_a, eb = back && !ff.report_b;", level)
        self.assertIn("ff.report_age > 0.5f && (ea || eb)", level)


if __name__ == "__main__":
    unittest.main()
