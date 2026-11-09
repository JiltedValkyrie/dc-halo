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
    def test_grenade_hud_hides_like_opence(self):   # hud_weapon.c:584, weapons.c:810
        self.assertIn("if (!f->grenade_hidden) hud_grenade_render(", HUDGAME)
        self.assertIn("(weapon_def((unsigned)f.weapon_kind)->flags & WPN_FLAG_PREVENTS_GRENADES)", LEVEL)
        self.assertIn("(player_vehicle >= 0 && !player_seat_fire) || f.reloading", LEVEL)

    def test_no_grenade_flash_counts_every_type(self):   # hud_weapon.c threw_with_no_grenade
        self.assertIn("f->grenades_total == 0 && !f->throw_pending", HUDGAME)

    def test_a_swap_keeps_the_crosshair_latches(self):   # hud_weapon.c:715-723
        self.assertIn("if (f->weapon_kind < 0) {\n            for (int i = 0; i < HUD_CROSSHAIR_STATES", HUDGAME.replace("\r\n", "\n"))


MENU = (ROOT / "src" / "menu.c").read_text(encoding="utf-8", errors="replace")


class PauseAndDifficulty(unittest.TestCase):
    def test_pause_is_locked_after_a_revert(self):   # main.c:2013/2008/2031, ui_widget.c:8341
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
        self.assertIn("f.seat_no_crosshair = !gunning && campaign_mode && campaign_armed && player_vehicle >= 0 && !player_seat_fire;", LEVEL)
        self.assertIn("&& !f->seat_no_crosshair) hud_crosshairs_draw(", HUDGAME)


WEAPON = (ROOT / "src" / "weapon.c").read_text(encoding="utf-8", errors="replace")


class WeaponPrompts(unittest.TestCase):
    def test_remind_to_switch_weapons(self):   # hud.c :610-690, weapon_state_is_depleted :217
        self.assertIn("static void update_weapon_remind(void) {", LEVEL)
        self.assertIn("update_weapon_swap(feet);" + chr(10) + "            update_weapon_remind();", LEVEL.replace(chr(13) + chr(10), chr(10)))
        self.assertIn('swap_remind ? "remind_to_switch_weapons" : "swap_weapon"', HUDGAME)

    def test_one_weapon_battery_swap(self):   # players.c :4321-4362
        self.assertIn("weapon_count(&weapon)<1) return 0;", LEVEL)
        self.assertIn("weapon_count(&weapon)<2 ? weapon_drop_last(", LEVEL)
        self.assertIn("int weapon_drop_last(weapon_t *w,", WEAPON)

    def test_the_throw_is_refused_by_a_reload_and_the_sword(self):   # units.c :4516, weapons.c :803
        self.assertIn("!(campaign_armed && (weapon.reload_t>0 || (weapon_def((unsigned)weapon.kind)->flags & WPN_FLAG_PREVENTS_GRENADES)))", LEVEL)


class BlipSizesAndGunnerHud(unittest.TestCase):
    def test_blips_blob_keeps_only_non_medium_units_by_model_tag(self):   # motion_sensor.c :1139-1170
        import struct
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_campaign as cc

        class Dep:
            def __init__(self, index): self.tag = type("T", (), {"index": index})()
            def __bool__(self): return True

        class Tag:
            def __init__(self, cls, size, model): self.cls, self.node = cls, {"motion sensor blip size": size, "model": Dep(model)}

        class Source: tags = [Tag("bipd", "medium", 1), Tag("bipd", "large", 2), Tag("vehi", "small", 3), Tag("scen", "large", 9), Tag("vehi", "large", 2)]
        blob = cc.blips_blob(Source())
        self.assertEqual(b"DCBL", blob[:4])
        n, = struct.unpack_from("<I", blob, 4)
        rows = {a: b for a, b in (struct.unpack_from("<II", blob, 8 + 8 * i) for i in range(n))}
        self.assertEqual({2: 2, 3: 1}, rows)   # medium units and non-units carry no row
        class Plain: tags = [Tag("bipd", "medium", 1)]
        self.assertIsNone(cc.blips_blob(Plain()))

    def test_the_level_loads_and_uses_them(self):
        self.assertIn("blips_load(map_file(\"campaign/blips.bin\"));", LEVEL)
        self.assertIn("(blip_size_of(a->model_tag) << HUD_UNIT_SIZE_SHIFT)", LEVEL)
        self.assertIn("!strncmp(vehicle_defs.seats[vt->first_seat].label, \"c_dropship\", 10)", LEVEL)
        self.assertIn("u->size = (f->unit_flags[i] >> HUD_UNIT_SIZE_SHIFT) & 3;", HUDGAME)

    def test_a_gunner_seat_shows_the_vehicle_weapon_hud(self):   # hud_weapon.c :1913-2090
        self.assertIn("static int vehicle_gun_hud(int vi, vehicle_hud_t *out) {", LEVEL)
        self.assertIn("f.veh_weapon = vh.record + 1;", LEVEL)
        self.assertIn("wphi_veh[f->veh_weapon - 1 - WPN_TYPES]", HUDGAME)
        self.assertIn("load_tag(&pak, wphi_veh[i], 1);", HUDGAME)


MENU_DRAW = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8", errors="replace")


class PauseAndPickups(unittest.TestCase):
    def test_restart_level_row(self):   # main.c main_reset_map, ui_widget_event_handler_functions.c :2003
        self.assertIn('"RESTART CHECKPOINT", "RESTART LEVEL", "SETTINGS", "SAVE"', MENU_DRAW)
        self.assertIn("if(action==14) { checkpoint_valid=0;start_section=0;paused=5;break; }", LEVEL)
        self.assertIn("row == PAUSE_ROW_RESTART_LEVEL ? 14 : 4;", MENU)   # #215: the confirm card's YES launches it

    def test_difficulty_text_and_warning_are_openence_strings(self):
        self.assertIn("Your foes cower and fall before your unstoppable onslaught", MENU_DRAW)
        self.assertIn("WARNING! This difficulty loses your saved progress on this level.", MENU_DRAW)

    def test_must_be_readied_with_a_held_trigger(self):   # players.c :4309
        self.assertIn("#define WPN_FLAG_MUST_BE_READIED (1u << 3)", (ROOT / "src" / "weapon.h").read_text(encoding="utf-8"))
        self.assertIn("!(hud_trigger && (weapon_def(k)->flags & WPN_FLAG_MUST_BE_READIED))", LEVEL)
        self.assertIn("if(hud_trigger && (weapon_def(kind)->flags & WPN_FLAG_MUST_BE_READIED)) return 0;", LEVEL)


if __name__ == "__main__":
    unittest.main()
