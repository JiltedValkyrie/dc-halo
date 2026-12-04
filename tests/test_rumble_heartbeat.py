"""F-RUMBLE-HEARTBEAT: the Jump Pack beats while the shield is down. The behaviour is host tested in tests/rumble_behavior_test.c (test_rumble_fire.py builds it); these pins keep the wiring, the option, the notes and the docs together."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Pins(unittest.TestCase):
    def test_hud_flag_drives_it(self):
        hud, h = read("src/hud_game.c"), read("src/hud_game.h")
        self.assertIn("float hud_game_shield_beat(void)", h)
        self.assertIn("else if (flags & ((1u << 2) | (1u << 3))) beat_on = 1;", hud)   # the shield-low and shield-empty alarm flags (hud_sound.c, OpenCE hud_unit.c:454-489)
        self.assertIn("else if (f->shield >= 1.0f) beat_on = 0;", hud)                # ends when full
        self.assertIn("if (!f->visible || f->dead || (f->hide & (HUD_PIECE_ALL | HUD_PIECE_SHIELD))) beat_on = 0;", hud)
        self.assertIn("if (!pause_menu || pause_menu->heartbeat) rumble_heartbeat(cut ? -1.0f : hud_game_shield_beat());", read("src/level.c"))   # #505: -1 in a cutscene
        self.assertIn("rumble_set_heartbeat(pause_menu ? pause_menu->heartbeat : 1);", read("src/level.c"))

    def test_nothing_runs_without_a_pack_or_the_option(self):
        r = read("src/rumble.c")
        self.assertIn("(pack_was_valid ? heartbeat_level(dt) : 0.0f)", r)
        self.assertIn("if (!hb_enabled || !finite_f32(hb_shield) || hb_shield < 0.0f) { hb_phase = 0.0f; return 0.0f; }", r)
        self.assertNotIn("printf", r[r.index("static float heartbeat_level"):r.index("void rumble_set_strength")])   # no per frame serial

    def test_option_row_and_save(self):
        h, c, d, st = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/settings.c")
        self.assertIn("CROW_RUMBLE, CROW_HEARTBEAT, CROW_REMAP", h)
        self.assertIn("int heartbeat;", h)
        self.assertIn("m->heartbeat = 1;   /* F-RUMBLE-HEARTBEAT */", c)
        self.assertIn("case CROW_HEARTBEAT: m->heartbeat ^= 1; break;", c)
        self.assertIn('"RUMBLE STRENGTH", "HEARTBEAT", "REMAP CONTROLS"', d)
        self.assertIn('"The pad beats while your shield is down."', d)
        self.assertIn("(m->heartbeat ? 0 : 0x80)", st)                                  # byte 344 bit 7, inverted: a save without it reads ON
        self.assertIn("m->heartbeat = size > SETTINGS_SIZE_OPTIONAL_SHAKE ? !(data[SETTINGS_SIZE_OPTIONAL_SHAKE] & 0x80) : 1;", st)

    def test_note_rules_and_languages(self):
        note = "The pad beats while your shield is down."
        self.assertLessEqual(len(note), 60)
        en = {e["text"] for e in json.loads(read("src/lang_en.json"))["strings"]}
        self.assertIn(note, en)
        self.assertIn("HEARTBEAT", en)
        for lang in ("de", "el", "fr", "it", "ja", "pt", "ru"):
            tr = {e["text"]: e["tr"] for e in json.loads(read("src/lang_%s.json" % lang))["strings"]}
            self.assertTrue(tr.get(note), (lang, note))
            self.assertTrue(tr.get("HEARTBEAT"), (lang, "HEARTBEAT"))

    def test_docs(self):
        self.assertIn("**Heartbeat (SETTINGS > CONTROLS > HEARTBEAT).**", read("docs/GAME_GUIDE.md"))
        controls = read("docs/CONTROLS.md")
        self.assertIn("- Controls HEARTBEAT (F-RUMBLE-HEARTBEAT)", controls)
        self.assertIn("RUMBLE STRENGTH, HEARTBEAT, REMAP CONTROLS", controls)
        self.assertIn("HALOCFG byte 344 bit 7 = OFF", controls)
        self.assertIn("F-RUMBLE-HEARTBEAT", read("docs/plans/FEATURE_GAPS.md"))

    def test_no_beat_in_a_cutscene_505(self):
        """#505: a10x10 (Chief has no shield) beat the Jump Pack: the cutscene loop's rumble_tick fed the held HUD value. A cutscene or a script cinematic feeds -1 (no beat)."""
        level = read("src/level.c")
        tick = level[level.index("static void rumble_tick(float dt) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("const int cut = cinema_mode || cinematic_on;", tick)
        self.assertIn("rumble_heartbeat(cut ? -1.0f : hud_game_shield_beat());", tick)
        self.assertIn('printf("RUMBLE: heartbeat off, cutscene %d\\n", cinema_mode);', tick)
        self.assertEqual(level.count("rumble_heartbeat("), 1)   # the only feed


if __name__ == "__main__":
    unittest.main()
