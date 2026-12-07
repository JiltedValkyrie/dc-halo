"""F-AI-HENS-EYES: AI-only hens-eyes look-ahead (1 ray ahead + 2 feelers) + 2D clearance grid + corridor safe-ball.
Default ON (her order 2026-12-07); a dev image's session-only, unsaved DEBUG > AI > AI HENS EYES bit turns it OFF (campaign + Firefight AI only, user ruling 2026-11-27;
player mover and all multiplayer stay untouched and exact)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class AiHensEyesPins(unittest.TestCase):
    def test_debug_row_is_ai_only_unsaved_and_off_in_mp(self):
        mh = read("src/menu.h")
        mc = read("src/menu.c")
        md = read("src/menu_draw.c")
        lv = read("src/level.c")
        st = read("src/settings.c")
        self.assertIn("MENU_DBG_AI_HENS_EYES = 16777216u", mh)
        self.assertIn("VROW_DEBUG_AI_HENS_EYES", mh)
        self.assertNotIn("AI_HENS_EYES", st)
        self.assertIn("const int hens_on = ai_base && !(menu_dev_image && (dbg_bits & MENU_DBG_AI_HENS_EYES));", lv)   # default ON (her order 2026-12-07); ai_base = campaign / Firefight, no MP, no cinema
        self.assertIn("amove_set_hens_ai(hens_on);", lv)
        self.assertIn('v->debug_bits & MENU_DBG_AI_HENS_EYES ? "OFF" : "ON"', md)
        self.assertIn('*label = "AI HENS EYES";', md)
        note = "Enemies look ahead on flat floors. Not saved."
        self.assertIn('*note = "%s";' % note, md)
        self.assertLessEqual(len(note), 100)
        self.assertIn("{ VROW_DEBUG_AI_HENS_EYES, MENU_DBG_AI_HENS_EYES }", mc)

    def test_player_never_calls_hens_ai(self):
        am = read("src/actor_mover.c")
        self.assertIn("static int hens_ai_on;", am)   # bss: 0 = OFF at boot
        idx = am.index("int amove_player_step")
        player_part = am[idx:]
        self.assertNotIn("hens_try_fast_step", player_part)
        self.assertNotIn("hens_refresh_corridor", player_part)
        self.assertNotIn("hens_ai_on", player_part)


if __name__ == "__main__":
    unittest.main()
