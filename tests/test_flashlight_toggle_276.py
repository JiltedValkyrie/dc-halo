"""#276: the flashlight is a player action switched by hand, as OpenCE (player_control.c:1479-1482, units.c:6196-6299, hud_unit.c:893-898).
The tick itself is host tested in tests/flashlight_test.c (test_unit_light), the binding in tests/controls_test.c (test_flashlight), the save in
tests/settings_test.c. These pins keep the wiring in level.c, the menu row and the docs together."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf8")


class FlashlightToggle(unittest.TestCase):
    def test_opence_constants(self):
        head = read("src/flashlight.h")
        self.assertIn("#define FLASHLIGHT_BATTERY_DRAIN (1.0f / (2.0f * 1800.0f))", head)   # 1 / (2 x TICKS_PER_MINUTE)
        self.assertIn("#define FLASHLIGHT_BATTERY_FILL (1.0f / 900.0f)", head)
        self.assertIn("#define FLASHLIGHT_BATTERY_MIN_ON 0.2f", head)
        self.assertIn("u->power += 1.0f / 6.0f;", head)
        self.assertIn("u->power -= 1.0f / 24.0f;", head)

    def test_level_wiring(self):
        level = read("src/level.c")
        self.assertIn("flashlight_unit_tick(&chief_light, chief_light_toggle, player_vehicle >= 0, gameplay.player.dead)", level)
        self.assertIn("flash.power = flash_active() ? chief_light.power : 0.0f;", level)
        self.assertIn("f.light_battery = flash_auto ? 1.0f : chief_light.battery;", level)
        self.assertIn("f.light_on = !flash_auto && flashlight_meter(&flash);", level)   # Gouache: no meter in AUTO
        draw = read("src/menu_draw.c")
        self.assertIn('strcat(binding, a == ACT_RELOAD ? " (TAP)" : " (HOLD)");', draw)
        self.assertIn("mw_text_fit(s, MW_FONT_SMALL, LIST_X + (col_w + 12), 178 + 6 * 38, wheel,", draw)
        self.assertIn("reload_light_shared=(uint8_t)controls_actions_share_input(scheme_map,ACT_RELOAD,ACT_FLASHLIGHT);", level)
        self.assertIn("return offer || reload_light_shared ? tap : held;", level)
        self.assertIn('"sound\\\\sfx\\\\weapons\\\\assault rifle\\\\flashlight"', level)
        self.assertIn("flashlight_unit_reset(&chief_light);", level)
        self.assertIn("const float head_on = head_power;", level)   # the headlights keep the luminance switch

    def test_hud_battery(self):
        hud = read("src/hud_game.c")
        self.assertIn("unit_state.light_battery = f->light_battery;", hud)
        self.assertNotIn("unit_state.light_battery = 1.0f;", hud)
        self.assertIn("case 21: return expand_action(ACT_FLASHLIGHT, out);", hud)

    def test_menu_row_and_notes(self):
        draw = read("src/menu_draw.c")
        self.assertIn('*label = "AUTO FLASHLIGHT";', draw)
        for note in ("Comes on by itself in the dark, no battery. Higher: sooner.", "You switch it yourself. Battery lasts 2 minutes."):
            self.assertIn(note, draw)
            self.assertLessEqual(len(note), 60)
        self.assertIn("#define VIDEO_FLASH_SENS_DEFAULT 0", read("src/menu.h"))

    def test_docs_same_change(self):
        controls = read("docs/CONTROLS.md")
        self.assertIn("| Flashlight on / off (hold the reload button) | hold X | hold D-pad left | hold X | Q |", controls)
        self.assertIn("**Auto flashlight**", controls)
        self.assertIn("| Auto flashlight | off, 50%, 75%, 100%, 125%, 150%, 200% |", read("docs/GAME_GUIDE.md"))
        self.assertIn("F-FLASH-TOGGLE-276 (#276)", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
