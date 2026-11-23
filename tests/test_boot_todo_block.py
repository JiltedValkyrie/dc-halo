"""Her b10 boot TODO (docs/archive/bug/TODO_BOOT_2026_10_29.md items 1, 2, 6, 7, 8), 2026-10-30: the source wiring of each fix.
The logic is tested where it lives: tests/gameplay_test.c powerups() (over shield, camo), tests/test_fall_damage.py, tests/test_weapons.py."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
GAMEPLAY = (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8", errors="replace")


def body(text, name, end="\n}\n"):
    i = text.index(name)
    return text[i:text.index(end, i)]


class Powerups(unittest.TestCase):
    """Item 1: the over shield and the active camouflage were drawn and did nothing (populate_pickups skipped them)."""

    def test_populate_makes_both(self):
        fn = body(LEVEL, "static int pickup_item_kind(")   # the scenario item -> pickup kind mapping populate_pickups calls
        self.assertIn("item->kind==WPN_ITEM_SHIELD) { *kind=GP_PICKUP_SHIELD; *amount=1; }", fn)
        self.assertIn("item->kind==WPN_ITEM_POWERUP && item->powerup==3) { *kind=GP_PICKUP_CAMO;", fn)
        self.assertIn("pickup_item_kind(", body(LEVEL, "static void populate_pickups(void) {"))

    def test_collect_follows_opence(self):
        fn = body(GAMEPLAY, "int gameplay_collect_inventory(")
        self.assertIn("g->player.camo_ticks = GP_CAMO_TICKS;", fn)
        # object_double_charge_shield: only at a vitality of 1 or less (the refusal is a braced block with a trace row, then continue)
        self.assertIn("if (g->player.shield > 100.0f || g->player.shield_off) {", fn)
        refuse = fn.index("if (g->player.shield > 100.0f || g->player.shield_off) {")
        self.assertIn("continue;", fn[refuse:fn.index("g->player.over_charging = 1;")])
        self.assertIn("g->player.over_charging = 1;", fn)
        # CAMO is tested before the kind ranges (it sits above GP_PICKUP_AMMO)
        self.assertLess(fn.index("p->kind == GP_PICKUP_CAMO) {   /* players.c :4455"), fn.index("p->kind >= GP_PICKUP_AMMO"))

    def test_the_hud_and_the_ammo_branches_skip_camo(self):
        self.assertIn("if(k==GP_PICKUP_CAMO) hud_game_item(amount,0,ticks);", LEVEL)
        self.assertIn("if(pickup.kind==GP_PICKUP_SUPPLY || pickup.kind==GP_PICKUP_CAMO", LEVEL)   # never weapon_add_ammo(kind - AMMO)

    def test_enemies_do_not_see_a_camouflaged_player(self):
        self.assertIn("g->player.camo <= 0.5f && hostile(g, a->faction, GP_PLAYER_FACTION)", GAMEPLAY)


class DeviceSounds(unittest.TestCase):
    """Items 2 and 6: world_sound played a door at 15 % to 100 % at ANY distance."""

    def test_device_sounds_use_the_opence_law(self):
        fn = body(LEVEL, "static void device_sound(const float pos[3],uint32_t sound,int volume,float min_dist,float max_dist) {")
        self.assertIn("spatial_gains(cam,aim_fwd,aim_right,pos,min_dist,&fade,&pan)", fn)
        self.assertIn("if(d>max_dist) return;", fn)
        self.assertIn("#define DEVICE_SOUND_MIN 0.9f", LEVEL)    # sound class device_door (docs/archive/audio/AUDIO.md)
        self.assertIn("#define DEVICE_SOUND_MAX 5.0f", LEVEL)
        self.assertEqual(LEVEL.count("device_sound(machine_sound.pos,machine_sound.tag,200,machine_sound.min_dist,machine_sound.max_dist);"), 2)
        self.assertNotIn("world_sound(machine_sound.pos", LEVEL)

    def test_the_boot_line_names_the_silent_case(self):
        self.assertIn('printf("DEVFX: %u device effect sounds (%u NOT resident), %u of 5 HUD sounds not resident', LEVEL)


class GrenadeDrops(unittest.TestCase):
    """Item 7: OpenCE's units drop their grenades (units.c unit_drop_grenades); the port did not."""

    def test_death_drops_the_carried_grenades(self):
        i = LEVEL.index("units.c:2849 unit_drop_grenades (unit_died)")
        block = LEVEL[i:i + 2600]
        self.assertIn("!firefight_mode && dead && v && dead->grenade_type<GP_GRENADE_TYPES && dead->grenades", block)
        self.assertIn("CAMPAIGN_SPAWN_F_NO_DROP", block)                 # unit_doesnt_drop_items
        self.assertIn("roll>=v->dont_drop_grenades", block)              # actors.c :3361-3370
        self.assertIn("GP_PICKUP_GRENADE+dead->grenade_type,gcount,gpos", block)

    def test_a_dropped_grenade_is_drawn(self):
        self.assertIn("p->kind < GP_PICKUP_GRENADE || p->kind >= GP_PICKUP_AMMO", LEVEL)
        self.assertIn("weapon_grenade(p->kind - GP_PICKUP_GRENADE)", LEVEL)


class FallingPit(unittest.TestCase):
    """Item 8: the b40 lift shaft pit (58 wu below the lift) did not hurt; OpenCE kills (tests/test_fall_damage.py)."""

    def test_hooked_into_both_landings(self):
        self.assertEqual(LEVEL.count("player_fall_damage(impact);"), 2)


if __name__ == "__main__":
    unittest.main()


class DeviceSoundDistances(unittest.TestCase):
    """The per-tag distances of a device sound (devfx.bin 'DDST'; tests/devices_test.c covers the reader)."""

    def test_the_exporter_writes_the_section(self):
        import struct
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_campaign as cc

        class Tag:
            def __init__(self, cls, node):
                self.cls, self.node = cls, node

        class Source:   # the user's map: tags indexed by tag index
            tags = [Tag("snd!", {"minimum distance": 0.0, "maximum distance": 0.0, "sound class": "device door"})] * 101 + [Tag("effe", {})] * 199 +                    [Tag("snd!", {"minimum distance": 3.0, "maximum distance": 10.0, "sound class": "device door"})] * 100 +                    [Tag("snd!", {"minimum distance": 100.0, "maximum distance": 100.0, "sound class": "device door"})]
        none = 0xFFFFFFFF
        row = struct.pack(cc.DEVFX_ROW, 5, 100, 300, none, none, none, none, none, 400, none, none, 900)
        blob = cc.devfx_blob([row], Source())
        self.assertTrue(blob.startswith(b"DCDX"))
        rows_end = 8 + 48
        self.assertEqual(blob[rows_end:rows_end + 4], b"DDST")
        n = struct.unpack_from("<I", blob, rows_end + 4)[0]
        got = {t: (a, b) for t, a, b in (struct.unpack_from("<Iff", blob, rows_end + 8 + 12 * i) for i in range(n))}
        self.assertEqual({t: (round(a, 3), b) for t, (a, b) in got.items()}, {100: (0.9, 5.0), 300: (3.0, 10.0), 400: (100.0, 100.0)})
        self.assertEqual(len(blob), rows_end + 8 + 12 * 3)
        self.assertEqual(cc.devfx_blob([row]), blob[:rows_end])   # no pack: the old file
        self.assertIsNone(cc.devfx_blob([None], Source()))

    def test_level_passes_them_on(self):
        self.assertIn("machine_sound.min_dist,machine_sound.max_dist", LEVEL)
        self.assertIn("if(!(min_dist>0.0f) || !(max_dist>0.0f)) { min_dist=DEVICE_SOUND_MIN; max_dist=DEVICE_SOUND_MAX; }", LEVEL)


class PickupSounds(unittest.TestCase):
    def test_found_by_name_preloaded_and_played(self):
        bs = chr(92) * 2   # the C source spells a backslash twice
        self.assertIn(f'"sound{bs}sfx{bs}ui{bs}pickup_health", "sound{bs}sfx{bs}ui{bs}pickup_dbl_shield", "sound{bs}sfx{bs}ui{bs}pickup_invis"', LEVEL)
        self.assertIn("if (campaign_mode) pickup_sounds_find(1);", LEVEL)   # e8ec35aa (#450): the match's metadata call passes 0; the campaign preload passes 1
        self.assertIn("if(k==GP_PICKUP_HEALTH || k==GP_PICKUP_SHIELD || k==GP_PICKUP_CAMO)", LEVEL)
        self.assertLess(LEVEL.index("if (campaign_mode) pickup_sounds_find(1);"), LEVEL.index("asset_tag_names_drop(tag_name_runtime)"))   # the names are still there
