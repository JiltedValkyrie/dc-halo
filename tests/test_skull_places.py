"""GitHub #33 skull pickups and effects, source pins (the behaviour is in tests/gameplay_test.c skull_effects, weapon_test.c bandanna, profile_pages_test.c):
the places in src/skull_places.h equal tools/assets/skull_places.json, only a shipped skull with a clear found bit spawns, the pickup floats, taking it is a find (one write), and every effect sits behind
the one campaign-only gate."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class SkullPlaces(unittest.TestCase):
    def test_header_equals_the_tools_json(self):
        data = json.loads(read("tools/assets/skull_places.json"))
        header = read("src/skull_places.h")
        rows = re.findall(r'\{ "(\w+)", (\d), (\d), \{ 0, 0 \}, \{ ([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f \} \}', header)
        self.assertEqual(len(rows), len(data["places"]))
        self.assertIn("#define SKULL_PLACE_COUNT %d" % len(rows), header)
        for (name, skull, bsp, x, y, z), place in zip(rows, data["places"]):
            self.assertEqual(name, place["map"])
            self.assertEqual(data["skulls"][int(skull)], place["skull"])
            self.assertEqual(int(bsp), place["bsp"])
            self.assertEqual([float(x), float(y), float(z)], [place["x"], place["y"], place["z"]])

    def test_header_is_what_the_generator_writes(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import gen_skull_places as G
        self.assertEqual(G.expected(), read("src/skull_places.h"))
        self.assertEqual(G.main(["--check"]), 0)

    def test_shipped_skulls_have_a_place(self):
        shipped = int(re.search(r"#define PRF_SKULL_SHIPPED (0x[0-9a-fA-F]+)u", read("src/profile.h")).group(1), 16)
        header = read("src/skull_places.h")
        placed = {int(s) for s in re.findall(r'\{ "\w+", (\d), \d, \{ 0, 0 \}', header)}
        for skull in range(7):
            if shipped >> skull & 1:
                self.assertIn(skull, placed, "a shipped skull needs a place to be found")

    def test_pickup_wiring(self):
        level, gameplay = read("src/level.c"), read("src/gameplay.c")
        self.assertIn("GP_PICKUP_SKULL = GP_PICKUP_CAMO + 1", read("src/gameplay.h"))
        self.assertIn("GP_PICKUP_KINDS = GP_PICKUP_SKULL + 1", read("src/gameplay.h"))
        self.assertIn("(PRF_SKULL_SHIPPED >> p->skull & 1u) || (profile.p.skulls_found >> p->skull & 1u)", level)   # shipped and not yet found
        self.assertIn("if (!skull_world_ok() || profile.debug_cheating || cinematic_on) return;", level)
        self.assertIn("    skull_pickups_populate(feet);", level)
        self.assertIn("p->kind == GP_PICKUP_SKULL) continue;   /* a found skull floats", level)   # no drop physics
        self.assertIn("else if(k==GP_PICKUP_SKULL) skull_taken((unsigned)amount-1u);", level)   # before the ammo branch that would read weapon_def(k - AMMO)
        self.assertLess(level.index("else if(k==GP_PICKUP_SKULL) skull_taken"), level.index("else if(k>=GP_PICKUP_AMMO) hud_game_item(weapon_def(k-GP_PICKUP_AMMO)"))
        self.assertIn("pickup.kind==GP_PICKUP_CAMO || pickup.kind==GP_PICKUP_SKULL) { }", level)   # not a weapon, not ammo
        self.assertIn("const int found = prf_find(&profile, 1, skull);", level)
        self.assertIn("p->kind == GP_PICKUP_CAMO || p->kind == GP_PICKUP_SKULL) {", gameplay)   # the sphere reach, no sight test (a skull sits on a ceiling)
        self.assertIn("} else if (p->kind == GP_PICKUP_SKULL) {", gameplay)   # taken whole, before the >= AMMO branch

    def test_effects_sit_behind_the_one_gate(self):
        level, gameplay, weapon = read("src/level.c"), read("src/gameplay.c"), read("src/weapon.c")
        self.assertIn("static inline int skull_world_ok(void) { return campaign_mode && !firefight_mode && !mp_mode && !cinema_mode; }", level)
        self.assertIn("static inline int skull_on(unsigned skull) { return skull_world_ok() && (profile.p.skulls_selected & PRF_SKULL_SHIPPED) >> skull & 1u; }", level)
        self.assertIn("enum { SKULL_BANDANNA = 0, SKULL_GRUNT = 1, SKULL_MYTHIC = 3, SKULL_BOOM = 4, SKULL_FAMINE = 5, SKULL_PINATA = 6 };", level)
        self.assertIn("gameplay_set_skulls((skull_on(SKULL_MYTHIC) ? GP_SKULL_MYTHIC : 0u) | (skull_on(SKULL_BOOM) ? GP_SKULL_BOOM : 0u));", level)
        self.assertEqual(level.count("skull_frame();"), 2)   # video_apply_options (before the first spawn) and the top of each gameplay update
        self.assertIn("if (!skull_on(SKULL_BANDANNA) || gameplay.player.dead) return;", level)
        self.assertIn("weapon_bandanna_refill(&weapon);", level)
        self.assertIn("if(skull_on(SKULL_FAMINE)) { loaded/=2u; reserve/=2u; if(battery) age_q=255u-(255u-age_q)/2u; }", level)
        self.assertIn("(unsigned)dead->grenades/2u", level)
        self.assertIn("skull_mask & GP_SKULL_MYTHIC) && enemy && (a->kind == GP_GRUNT || a->kind == GP_JACKAL || a->kind == GP_ELITE)", gameplay)
        self.assertIn("if (skull_mask & GP_SKULL_BOOM) { cutoff *= 2.0f; falloff *= 2.0f; }", gameplay)
        self.assertIn("skull_mask = mask & (GP_SKULL_MYTHIC | GP_SKULL_BOOM);", gameplay)
        self.assertIn("void weapon_bandanna_refill(weapon_t *w) {", weapon)
        # a skull on never costs the match, FIREFIGHT or OUTPOST anything: skull_world_ok is the only way in
        for needle in ("skull_on(SKULL_", "skull_markers_draw();"):
            self.assertIn(needle, level)
        self.assertNotIn("skulls_selected", gameplay)   # the core never reads the profile: the level passes a mask

    def test_grunt_birthday_party_follows_the_profile(self):
        level, settings = read("src/level.c"), read("src/settings.c")
        self.assertIn("static inline int skull_party_on(void) { return skull_on(SKULL_GRUNT) || (skull_option && menu_dev_image && skull_world_ok()); }", level)
        self.assertIn("dead->kind==GP_GRUNT && (dead->death_flags&GP_HITF_KILLED_INSTANTLY) && dead->death_source==-1", level)   # headshot rule unchanged
        self.assertIn("m->video.skull_party = 0;", settings)   # HALOCFG byte 327 bit 7 retired: the reader ignores it
        self.assertNotIn("skull_party << 7", settings)

    def test_pinata_melee_drop(self):
        level = read("src/level.c")
        hook = level[level.index("if(dead && skull_on(SKULL_PINATA)"):]
        hook = hook[:hook.index(chr(10) + "    }" + chr(10))]
        self.assertIn("dead->death_kind==GP_HIT_MELEE && dead->death_source==-1", hook)   # the player's melee only
        for kind in ("GP_GRUNT", "GP_JACKAL", "GP_ELITE", "GP_HUNTER"):
            self.assertIn("dead->kind==%s" % kind, hook)
        self.assertIn("!cinematic_on", hook)
        self.assertIn("gameplay_spawn_pickup(&gameplay,0x40000u+id,0,GP_PICKUP_GRENADE+1,1,ppos);", hook)   # one plasma grenade, the existing pickup spawn

    def test_pinata_glow_is_the_cortana_rainbow(self):
        level, glow = read("src/level.c"), read("src/pinata_glow.h")
        self.assertIn('#include "pinata_glow.h"', level)
        self.assertIn("skull_on(SKULL_PINATA) ? pinata_rgb(gameplay.tick, (uint32_t)i) : energy_shot_rgb(", level)   # OFF keeps the white / blue glow
        floor = level[level.index("static void pinata_floor_glows(void) {"):]
        self.assertIn("pinata_rgb(gameplay.tick, (uint32_t)i)", floor[:floor.index(chr(10) + "}" + chr(10))])
        self.assertIn("pinata_floor_glows();", level)
        for hue in ("0xff, 0x4a, 0x4a", "0xff, 0x94, 0x38", "0xf0, 0xd8, 0x40", "0x4a, 0xde, 0x6a", "0x3a, 0xb3, 0xff", "0x52, 0x70, 0xff", "0xa4, 0x66, 0xff", "0xff, 0x52, 0xc4"):
            self.assertIn(hue, glow)
        self.assertIn("#define PINATA_CYCLE_TICKS 48u", glow)   # 1.6 s at 30 ticks

    def test_the_words_are_gouaches(self):
        draw = read("src/menu_draw.c")
        for text in ("Skulls you have found. Switch them on.", "Ammo and grenades never run out.", "Grunts, Jackals and Elites take twice as much to kill.", "Explosions reach twice as far.",
                     "Dropped weapons hold half their ammo.", "Skulls on, achievements off.", "Grunt headshots burst into confetti and cheers.", "Melee kills drop a plasma grenade that shifts colour."):
            self.assertIn('"%s"' % text, draw)
        self.assertIn("Skulls on, achievements off.", read("docs/GAME_GUIDE.md"))

    def test_marker_is_cheap_and_in_the_translucent_pass(self):
        level = read("src/level.c")
        self.assertIn("if (!skull_world_ok() || cinematic_on || verts_left <= 20 || !fx_sheet_ready(FX_SHEET_FLASH)) return;", level)
        self.assertEqual(level[level.index("static void skull_markers_draw(void) {"):level.index("The sentinels' beams (src/sentinel_beam.h;")].count("emit_glow_quad("), 2)   # a halo and a core, no arms (Gouache)
        self.assertLess(level.index("skull_markers_draw();   /* #33"), level.index("PROFILE_JOB(FP_FX, FX_TIMED(2, draw_sentinel_beams()));"))


if __name__ == "__main__":
    unittest.main()
