"""The chat's hooks in level.c (83_chat_hooks: events, the allies' events, the tick, the orders into d2's bots, the HUD, the overlay's readers). The chat itself is tested by
tests/test_firefight_chat.py; the game loop is booted by hand, so this pins the wiring that a boot would miss silently. Run: python tests/test_firefight_chat_hooks.py"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def body(name):
    """The text of a function of level.c, from its signature to the next line that starts with a closing brace."""
    m = re.search(r"^static [^\n]*\b" + re.escape(name) + r"\([^\n]*\{\n(.*?)^\}", LEVEL, re.S | re.M)
    assert m, name
    return m.group(1)


class Hooks(unittest.TestCase):
    def test_the_chat_lives_in_the_run_state(self):
        self.assertIn("ffc_t chat;", LEVEL)
        self.assertIn("ffc_init(&ff.chat,", body("firefight_allies_start"))   # at the run's first tick, with the bots made
        self.assertIn("ffc_tick(&ff.chat, dt)", body("firefight_tick"))
        tick = body("firefight_tick")
        self.assertLess(tick.index("ffc_tick("), tick.index("if (ff.report_on && ff.gameover_buttons)"))   # the bots talk under the report and the overlay too

    def test_the_events_are_said(self):
        for situation, where in (("FFC_S_KILL", "firefight_kill"), ("FFC_S_HEADSHOT", "firefight_kill"), ("FFC_S_MULTIKILL", "firefight_kill"), ("FFC_S_WAVE_CLEAR", "firefight_wave_end"),
                                 ("FFC_S_GAME_OVER", "firefight_over"), ("FFC_S_WAVE_START", "firefight_tick"), ("FFC_S_WAVE_10", "firefight_tick"), ("FFC_S_VICTORY", "firefight_tick"),
                                 ("FFC_S_PLAYER_LOW", "firefight_tick"), ("FFC_S_AMMO_OUT", "firefight_tick"), ("FFC_S_CARRIER", "firefight_spawn"), ("FFC_S_BIG_ENEMY", "firefight_spawn"),
                                 ("FFC_S_PICKUP", "take_weapon_pickup")):
            self.assertIn(situation, body(where), (situation, where))
        events = body("firefight_ally_event")
        for situation in ("FFC_S_BOT_DOWN", "FFC_S_BOT_REVIVED", "FFC_S_REVIVING", "FFC_S_FRIENDLY_FIRE", "FFC_S_PLAYER_DOWN", "FFC_S_GOT_REVIVED"):
            self.assertIn(situation, events, situation)
        self.assertIn("ffc_set_bot_down", events)
        self.assertIn("ffrep_on_bot_kill", events)   # d2's report counters stay

    def test_the_orders_reach_the_bots(self):
        frame = body("firefight_allies_frame")
        self.assertIn("ff_allies.orders[i] = ff.chat.orders[i];", frame)
        self.assertIn("ff.dir.clock", frame)   # the revive-first deadline is converted from the chat's clock to the director's
        self.assertLess(frame.index("firefight_allies_start()"), frame.index("ff.chat.orders"))

    def test_the_screens_show_it(self):
        self.assertIn("ffc_draw(gallery_mw(), &ff.chat,", body("firefight_hud"))
        self.assertIn("&ff.chat", re.search(r"static const ffc_t \*ff_overlay_chat\(void\)[^\n]*", LEVEL).group(0))
        self.assertIn("firefight_report_fill(out)", LEVEL)   # the overlay's CARNAGE tab: the run so far
        self.assertIn("static void firefight_report_fill(ffrep_t *r) {", LEVEL)
        self.assertIn("firefight_report_fill(&ff.rep);", body("firefight_report_open"))


class Discoverable(unittest.TestCase):
    def test_the_wheel_names_its_input(self):   # her first playtest: she held START, got the menu, never found the wheel
        level = LEVEL
        self.assertIn("static void firefight_chat_hint_draw(void) {", level)
        self.assertIn("ffc_chat_hint_line(hud_controls,", level)
        self.assertIn("ffc_chat_help_line(map, line, sizeof(line));", level)   # the overlay's first tab: the exact input
        self.assertIn("ff.chat_hint_n < 3 && ff.chat.bots_present", level)     # the first three waves
        self.assertIn("ff_chat_hold = in->start && !consumed && c->bots_present", level)   # the hold bar
        self.assertIn('printf("FIREFIGHT chat: START held', level)             # the serial line for the next boot
        hud = body("firefight_hud")
        self.assertLess(hud.index("if (ff.report_on) {"), hud.index("firefight_chat_hint_draw();"))
        readme = " ".join((ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8").split())
        self.assertIn("a small CHAT WHEEL bar fills for a third of a second", readme)
        self.assertIn("CHAT WHEEL bar fills over 0.35 s", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))
        threshold = re.search(r"#define FF_WHEEL_HOLD_S ([\d.]+)f", level).group(1)
        self.assertEqual(threshold, "0.35")   # the text says 0.35 s


class Docs(unittest.TestCase):
    def test_the_player_texts_agree(self):
        flat = lambda path: " ".join((ROOT / path).read_text(encoding="utf-8").split())
        readme, controls = flat("docs/GAME_GUIDE.md"), flat("docs/CONTROLS.md")
        layout = flat("docs/archive/ui/MENU_LAYOUT.md") if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else ""
        for word in ("ALLY CHAT", "40 characters", "Enter", "eight orders"):
            self.assertIn(word, readme, word)
        for word in ("Ally chat", "40 characters", "Enter", "eight orders", "0.35 s"):
            self.assertIn(word, controls, word)
        if layout:
            self.assertIn("FIREFIGHT ALLY CHAT", layout)
        for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
            for text in (readme, controls) + ((layout,) if layout else ()):
                self.assertNotIn(secret, text)
        if layout:
            header = (ROOT / "src/firefight_chat.h").read_text(encoding="utf-8")
            self.assertIn("%s wide" % re.search(r"#define FFC_PANEL_W (\d+)", header).group(1), layout)   # the documented panel width is the code's
            self.assertIn("%s s" % re.search(r"#define FFC_SHOW_S ([\d.]+)", header).group(1).rstrip("0").rstrip("."), layout)   # and the 8 s a line shows


if __name__ == "__main__":
    unittest.main()
