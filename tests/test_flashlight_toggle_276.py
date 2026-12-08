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
        self.assertIn("f.light_battery = chief_light.battery;", level)
        self.assertIn("f.light_on = flashlight_meter(&flash);", level)
        self.assertIn("    if (campaign_mode) {   /* #276 OpenCE's unit light", level)
        for gone in ("flash_auto", "flash_sens", "flash_sensitivity", "light_auto"):   # AUTO FLASHLIGHT removed (her order 2026-11-11)
            self.assertNotIn(gone, level)
        draw = read("src/menu_draw.c")
        self.assertIn('hold ? LA(" (HOLD)") : tap ? LA(" (TAP)") : ""', read("src/controls.c"))   # #516: the BUTTON GUIDE names a button that has a hold: this one is its TAP or its HOLD
        self.assertIn("mw_text_fit(s, MW_FONT_SMALL, LIST_X + (col_w + 12), 178 + 6 * 38, wheel,", draw)
        self.assertIn("reload_light_shared=(uint8_t)controls_action_tap_deferred(scheme_map,ACT_RELOAD);", level)
        self.assertIn("return offer || reload_light_shared || swap_latched ? tap : held;", level)
        self.assertIn('"sound\\\\sfx\\\\weapons\\\\assault rifle\\\\flashlight"', level)
        self.assertIn("flashlight_unit_reset(&chief_light);", level)
        self.assertNotIn("const float head_on = head_power;", level)   # b5: the Warthog lamps are the player's switch, not the luminance switch
        self.assertIn("if (vlamps_tick(chief_light_toggle && player_vehicle >= 0)", level)   # b5: the same press while seated

    def test_the_light_survives_a_bsp_switch_300(self):
        """#300 (her b6: "the manual flashlight does not stay on between bsp chunks"): level_view's reload_scene reset the unit on every BSP switch; the switch now carries it (OpenCE keeps the unit datum)."""
        level = read("src/level.c").replace("\r\n", "\n")
        self.assertIn("static uint8_t chief_light_carry;", level)
        self.assertIn("if(!(campaign_mode && chief_light_carry)) flashlight_unit_reset(&chief_light);chief_light_carry=0;", level)
        sw = level[level.index("bsp_switch:   /* KEEP ACROSS BSP"):]
        sw = sw[:sw.index("goto cleanup;   /* the script moved on")]
        self.assertLess(sw.index("chief_light_carry=1;"), sw.index("level_bsp_switch(name)==0"))
        self.assertIn("chief_light_carry=0;", sw[sw.index("level_bsp_switch(name)==0"):])   # a refused switch carries nothing

    def test_hud_battery(self):
        hud = read("src/hud_game.c")
        self.assertIn("unit_state.light_battery = f->light_battery;", hud)
        self.assertNotIn("unit_state.light_battery = 1.0f;", hud)
        self.assertIn("case 21: return expand_action(ACT_FLASHLIGHT, out);", hud)

    def test_auto_row_gone(self):
        """Her order 2026-11-11: "We are removing autoflashlight". No row, no setting, no saved byte (325 / 344 bit 6 RETIRED)."""
        for path in ("src/menu_draw.c", "src/menu.c", "src/menu.h", "src/hud_game.c", "src/hud_game.h", "src/settings.c", "src/gallery.h"):
            text = read(path)
            for gone in ("AUTO FLASHLIGHT\"", "VROW_FLASHLIGHT_SENS", "flash_sens", "light_auto", "video_flashlight_auto"):
                self.assertNotIn(gone, text, (path, gone))
        self.assertNotIn("Flashlight turns on automatically", read("src/hud_game.c"))

    def test_docs_same_change(self):
        controls = read("docs/CONTROLS.md")
        self.assertIn("| Flashlight on / off (hold; Dual stick: press) | hold Y | hold D-pad up | D-pad up | Q |", controls)   # #292, #516: the hold of the top button
        guide = read("docs/GAME_GUIDE.md")
        self.assertNotIn("Auto flashlight", guide)   # no row in the player tables
        self.assertNotIn("| Auto flashlight", controls)
        self.assertNotIn("AUTO FLASHLIGHT", controls)
        self.assertIn("- **Auto flashlight** (was FLASHLIGHT SENSITIVITY): REMOVED 2026-11-11", controls)   # the retired bytes are said once
        self.assertIn("F-FLASH-TOGGLE-276 (#276)", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
