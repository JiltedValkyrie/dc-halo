"""Campaign HUD parity pass (2026-10-30): source wiring of the fixes. The logic lives in tests/gameplay_test.c and tests/hud_test.c."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
HUDGAME = (ROOT / "src" / "hud_game.c").read_text(encoding="utf-8", errors="replace")
GAMEPLAY = (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8", errors="replace")


class UnitInterface(unittest.TestCase):
    def test_over_shield_is_not_clamped(self):   # hud_unit.c :925-990: extra bars up to 3.0
        self.assertIn("f.shield = campaign_mode ? gameplay.player.shield / 100.0f : 1.0f;", LEVEL)

    def test_over_charge_sets_charging(self):    # damage.c :2044-2062
        self.assertIn("|| gameplay.player.over_charging);", LEVEL)

    def test_ownerless_damage_shows_no_arrow(self):   # player_effects.c :1282
        self.assertIn("if (!firefight_mode && !gameplay.player.hit_ownerless) hud_game_hit(", LEVEL)
        self.assertIn("pl->hit_ownerless = source == NULL;", GAMEPLAY)

    def test_sensor_velocity_is_per_tick(self):  # motion_sensor.c :1033
        self.assertIn("/ (gap * gap) >= in.velocity_sensitivity", HUDGAME)


class WeaponHud(unittest.TestCase):
    def test_grenade_hud_hides_like_opence(self):   # hud_weapon.c:581, weapons.c:803
        self.assertIn("if (!f->grenade_hidden) hud_grenade_render(", HUDGAME)
        self.assertIn("(weapon_def((unsigned)f.weapon_kind)->flags & WPN_FLAG_PREVENTS_GRENADES)", LEVEL)
        self.assertIn("(player_vehicle >= 0 && !player_seat_fire) || f.reloading", LEVEL)

    def test_no_grenade_flash_counts_every_type(self):   # hud_weapon.c threw_with_no_grenade
        self.assertIn("f->grenades_total == 0 && !f->throw_pending", HUDGAME)

    def test_a_swap_keeps_the_crosshair_latches(self):   # hud_weapon.c:712-720
        self.assertIn("if (f->weapon_kind < 0) {\n            for (int i = 0; i < HUD_CROSSHAIR_STATES", HUDGAME.replace("\r\n", "\n"))


MENU = (ROOT / "src" / "menu.c").read_text(encoding="utf-8", errors="replace")


class PauseAndDifficulty(unittest.TestCase):
    def test_pause_is_locked_after_a_revert(self):   # main.c:1989/2008/2031, ui_widget.c:8213
        self.assertIn("pause_lock_until_ms=timer_ms_gettime64()+1000;", LEVEL)
        self.assertIn("start_edge && walk_mode && code_progress != 10 && timer_ms_gettime64() >= pause_lock_until_ms", LEVEL)

    def test_the_saved_difficulty_is_preselected_for_its_map(self):   # ui_widget_event_handler_functions.c:3219
        self.assertIn("m->level==m->save_map && m->save_difficulty>=0 && m->save_difficulty<4) m->difficulty=m->save_difficulty;", MENU)


class MotionSensor(unittest.TestCase):
    def test_vehicles_and_the_player_are_units(self):   # motion_sensor.c :387, :829-897, :849
        self.assertIn("vehicle_bounding_centre(&vehicle_defs, v, unit_pos[units]);", LEVEL)
        self.assertIn("HUD_UNIT_VALID | HUD_UNIT_SELF", LEVEL)
        self.assertIn("(v->flags & VEH_F_DEAD)) continue;", LEVEL)
        self.assertIn("u->self = (f->unit_flags[i] & HUD_UNIT_SELF) != 0;", HUDGAME)

    def test_the_firing_test_is_the_trigger_not_the_attack_state(self):   # motion_sensor.c :1019
        self.assertIn("(a->fire.state == AIF_BURSTING ? HUD_UNIT_FIRING : 0)", LEVEL)
        self.assertNotIn("a->state == GP_ATTACK ? HUD_UNIT_FIRING", LEVEL)


class SeatCrosshair(unittest.TestCase):
    def test_a_seat_without_a_weapon_in_hand_has_no_default_crosshair(self):   # hud_weapon.c :2010-2090 seat_disallows_hud
        self.assertIn("f.seat_no_crosshair = campaign_mode && campaign_armed && player_vehicle >= 0 && !player_seat_fire;", LEVEL)
        self.assertIn("&& !f->seat_no_crosshair) hud_crosshairs_draw(", HUDGAME)


WEAPON = (ROOT / "src" / "weapon.c").read_text(encoding="utf-8", errors="replace")


class WeaponPrompts(unittest.TestCase):
    def test_remind_to_switch_weapons(self):   # hud.c :610-690, weapon_state_is_depleted :217
        self.assertIn("static void update_weapon_remind(void) {", LEVEL)
        self.assertIn("update_weapon_swap(feet);" + chr(10) + "            update_weapon_remind();", LEVEL.replace(chr(13) + chr(10), chr(10)))
        self.assertIn('swap_remind ? "remind_to_switch_weapons" : "swap_weapon"', HUDGAME)

    def test_one_weapon_battery_swap(self):   # players.c :4321-4362
        self.assertIn("weapon_count(&weapon)<1) { reload_hold=0;return; }", LEVEL)
        self.assertIn("weapon_count(&weapon)<2 ? weapon_drop_last(", LEVEL)
        self.assertIn("int weapon_drop_last(weapon_t *w,", WEAPON)

    def test_the_throw_is_refused_by_a_reload_and_the_sword(self):   # units.c :4516, weapons.c :803
        self.assertIn("!(campaign_armed && (weapon.reload_t>0 || (weapon_def((unsigned)weapon.kind)->flags & WPN_FLAG_PREVENTS_GRENADES)))", LEVEL)


if __name__ == "__main__":
    unittest.main()
