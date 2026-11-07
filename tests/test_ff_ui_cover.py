"""#81 (OUTPOST / FIREFIGHT): the terminal screen and START's overlay are the top layer. The HUD's text is z 2000 and the menus' panels (rect) z 1000, so a HUD line drew in
front of a panel whatever the call order; the fix is to draw no HUD under an open menu (no look change to either). Source rules of level.c / hud_game.c (level.c is not host built)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
HUDG = (ROOT / "src/hud_game.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class UiCover(unittest.TestCase):
    def test_the_cover_is_firefight_only_and_not_the_report(self):
        fn = LEVEL[LEVEL.index("static int firefight_ui_cover(void) {"):][:260]
        self.assertIn("firefight_mode && !ff.report_on && (ff_overlay.open || ff_term_menu.open)", fn)

    def test_hud_game_messages_and_pieces_are_covered(self):
        self.assertIn("if (covered) return;", body(HUDG, "static void draw_messages(int now) {"))
        self.assertIn("void hud_game_cover(int on) { covered = on != 0; }", HUDG)
        self.assertIn("f.hide = (uint8_t)(hud_hide | (firefight_ui_cover() || MP_UI_COVER() ? HUD_PIECE_ALL : 0));", LEVEL)
        at = LEVEL.index("hud_game_cover(!pause_active && (firefight_ui_cover() || MP_UI_COVER()));")
        self.assertLess(at, LEVEL.index("hud_game_messages_first();", at))   # set before the early messages are queued

    def test_firefight_hud_draws_nothing_under_a_menu(self):
        hud = body(LEVEL, "static void firefight_hud(void) {")
        self.assertLess(hud.index("if (ff.report_on) {"), hud.index("if (firefight_ui_cover()) return;"))   # the report keeps its own screen
        self.assertLess(hud.index("if (firefight_ui_cover()) return;"), hud.index("firefight_hits_draw();"))
        self.assertLess(hud.index("if (firefight_ui_cover()) return;"), hud.index("firefight_wave_plate_draw();"))

    def test_campaign_untouched(self):
        # the cover needs firefight_mode, so a campaign frame calls hud_game_cover(0) and keeps every HUD piece
        self.assertEqual(LEVEL.count("firefight_ui_cover()"), 3)   # the three calls: hud_game_cover, f.hide, firefight_hud (the declaration and the definition say (void))


class MpReportCover(unittest.TestCase):
    """#91 (Gouache): the MP carnage report / scoreboard is the top layer the same way; its title stays, the HUD text and bars go."""

    def test_the_mp_cover_is_the_report_and_zero_in_campaign(self):
        at = LEVEL.index("#define MP_UI_COVER() mp_report_up()")
        self.assertLess(LEVEL.rindex("#if DCE_MULTIPLAYER", 0, at), at)
        self.assertLess(LEVEL.index("static int mp_report_up(void);"), at)
        self.assertIn("#else\n#define MP_UI_COVER() 0\n#endif", LEVEL[at:at + 400])   # campaign ELF: firefight_ui_cover() || 0
        self.assertEqual(LEVEL.count("MP_UI_COVER()"), 4)   # the two defines, hud_game_cover, f.hide

    def test_the_report_rule_is_unchanged(self):
        fn = body(LEVEL, "static int mp_report_up(void) {")
        self.assertIn("mp_live && (mp_pause_open ? mp_carnage_open : (mp_score_held || mp_live->game.over))", fn)


if __name__ == "__main__":
    unittest.main()
