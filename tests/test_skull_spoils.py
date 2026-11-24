"""#473 SPOILS (Gouache FINAL name, her rulings 2026-11-24): the campaign actors carry the other side's weapon of the same class.

The weapon rule is copied out of src/level.c (spoils tables, spoils_prepare, spoils_weapon_for, spoils_apply) into a host harness with stubbed tag data and checked case by case: the Covenant
(Elites, Jackals) take the UNSC counterpart, the UNSC allies (marines) the Covenant one, only a class the actor's graph has a stance for, only with a trigger and a definition on the map; Grunts,
a Sword Elite (an integrated weapon), the Flood, an unarmed unit, a dead unit and the skull OFF are never touched. The wiring is pinned as source rules."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="latin-1")


def spoils_source():
    start = LEVEL.index("static const uint8_t spoils_cov_to_unsc")
    end = LEVEL.index("static void populate_actors(void) {", start)
    return LEVEL[start:end]


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { WPN_PISTOL, WPN_RIFLE, WPN_PLASMA_PISTOL, WPN_PLASMA_RIFLE, WPN_SNIPER, WPN_SHOTGUN, WPN_ROCKET, WPN_NEEDLER, WPN_TYPES };
#define WPN_NONE 0u
#define WPN_NO_TRIGGER 0xFFFFu
#define GP_INVALID_ID 0xFFFFFFFFu
#define GP_NO_WEAPON 0xFFu
#define GP_WEAPON_UNKNOWN 0xFEu
enum { GP_NEUTRAL, GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL };
static int gameplay_faction_of_team(int team) { return team == 3 ? GP_COVENANT : team == 2 ? GP_HUMAN : GP_NEUTRAL; }   /* gameplay.c: game team 3 is the covenant */
enum { GP_CREW, GP_MARINE, GP_GRUNT, GP_JACKAL, GP_ELITE, GP_HUNTER, GP_FLOODCOMBAT, GP_KINDS };
enum { GP_DEAD = 9 };
typedef struct { uint32_t weapon_tag; uint16_t ai_trigger; } wpn_variant_t;   /* the harness variant: tag and trigger only */
typedef struct { uint32_t tag; } wpn_def_t;
typedef struct { uint32_t tag; int16_t stance_idle[WPN_TYPES + 1]; } model_t;
typedef struct { uint8_t occupied, kind, faction, state, weapon, grenade_type; uint16_t ai_trigger; uint32_t variant_tag; } gameplay_actor_t;
/* the stub map: variant tags 1..8 are the native weapons of kind 0..7 (trigger 100 + kind), 20 is a sword (no kind), 21 is unarmed */
static wpn_variant_t variants[9];
static unsigned wpn_variant_count(void) { return 9; }
static const wpn_variant_t *wpn_variant_at(unsigned i) { return i < 9 ? &variants[i] : 0; }
static int weapon_kind_for_tag(uint32_t tag) { return tag >= 1000u && tag < 1000u + WPN_TYPES ? (int)(tag - 1000u) : -1; }
static const wpn_variant_t *weapon_variant(uint32_t vt) {
    static wpn_variant_t sword = { 2000u, 150 }, none = { WPN_NONE, WPN_NO_TRIGGER };
    if (vt >= 1 && vt <= 8) return &variants[vt - 1];
    return vt == 20 ? &sword : vt == 21 ? &none : 0;
}
static int def_present[WPN_TYPES]; static wpn_def_t defs[WPN_TYPES];
static const wpn_def_t *weapon_def(unsigned k) { return k < WPN_TYPES && def_present[k] ? &defs[k] : 0; }
static model_t models[3]; static unsigned model_count = 3;
static int map = 5; static int map_current(void) { return map; }
static int skull_on_flag = 1;
static int skull_spoils_on(void) { return skull_on_flag; }
%s
static gameplay_actor_t mk(uint8_t kind, uint8_t faction, uint32_t variant, uint8_t weapon) {
    gameplay_actor_t a; memset(&a, 0, sizeof a);
    a.occupied = 1; a.kind = kind; a.faction = faction; a.variant_tag = variant; a.weapon = weapon; a.ai_trigger = 7; return a;
}
static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %%s\n", msg); fails++; } } while (0)
int main(void) {
    for (unsigned k = 0; k < WPN_TYPES; k++) { variants[k].weapon_tag = 1000u + k; variants[k].ai_trigger = (uint16_t)(100 + k); defs[k].tag = 1000u + k; def_present[k] = 1; }
    variants[8].weapon_tag = 2000u; variants[8].ai_trigger = 150;
    /* model 10 = elite (stances hp, pr, pp, ne), model 11 = marine (ar, sg, sr, pr, ne, hp), model 12 = grunt */
    for (unsigned m = 0; m < 3; m++) for (unsigned k = 0; k <= WPN_TYPES; k++) models[m].stance_idle[k] = -1;
    models[0].tag = 10; models[1].tag = 11; models[2].tag = 12;
    models[0].stance_idle[WPN_PISTOL] = 1; models[0].stance_idle[WPN_PLASMA_RIFLE] = 1; models[0].stance_idle[WPN_PLASMA_PISTOL] = 1; models[0].stance_idle[WPN_NEEDLER] = 1;
    models[1].stance_idle[WPN_RIFLE] = 1; models[1].stance_idle[WPN_SHOTGUN] = 1; models[1].stance_idle[WPN_SNIPER] = 1; models[1].stance_idle[WPN_PLASMA_RIFLE] = 1; models[1].stance_idle[WPN_NEEDLER] = 1; models[1].stance_idle[WPN_PISTOL] = 1;
    models[2].stance_idle[WPN_PLASMA_RIFLE] = 1; models[2].stance_idle[WPN_NEEDLER] = 1; models[2].stance_idle[WPN_PLASMA_PISTOL] = 1;
    gameplay_actor_t a;
    /* the Covenant: the elite's graph has only the pistol class, so every counterpart falls to it */
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PISTOL && a.ai_trigger == 100 + WPN_PISTOL, "elite plasma pistol -> pistol");
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_RIFLE, WPN_PLASMA_RIFLE); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PISTOL && a.ai_trigger == 100 + WPN_PISTOL, "elite plasma rifle -> no ar stance -> pistol");
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_NEEDLER, WPN_NEEDLER); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PISTOL, "elite needler -> pistol");
    a = mk(GP_JACKAL, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PISTOL, "jackal takes the same rule");
    /* ... and a graph with the class takes the first choice */
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_RIFLE, WPN_PLASMA_RIFLE); models[0].stance_idle[WPN_RIFLE] = 1; spoils_apply(&a, 10); CHECK(a.weapon == WPN_RIFLE && a.ai_trigger == 100 + WPN_RIFLE, "plasma rifle -> ar when the graph has it"); models[0].stance_idle[WPN_RIFLE] = -1;
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_NEEDLER, WPN_NEEDLER); models[0].stance_idle[WPN_SHOTGUN] = 1; spoils_apply(&a, 10); CHECK(a.weapon == WPN_SHOTGUN, "needler -> shotgun first"); models[0].stance_idle[WPN_SHOTGUN] = -1;
    /* the UNSC allies */
    a = mk(GP_MARINE, GP_HUMAN, 1 + WPN_PISTOL, WPN_PISTOL); spoils_apply(&a, 11); CHECK(a.weapon == WPN_PLASMA_RIFLE && a.ai_trigger == 100 + WPN_PLASMA_RIFLE, "marine pistol -> no pp stance -> plasma rifle");
    a = mk(GP_MARINE, GP_HUMAN, 1 + WPN_RIFLE, WPN_RIFLE); spoils_apply(&a, 11); CHECK(a.weapon == WPN_PLASMA_RIFLE, "marine ar -> plasma rifle");
    a = mk(GP_MARINE, GP_HUMAN, 1 + WPN_SHOTGUN, WPN_SHOTGUN); spoils_apply(&a, 11); CHECK(a.weapon == WPN_NEEDLER, "marine shotgun -> needler");
    a = mk(GP_MARINE, GP_HUMAN, 1 + WPN_SNIPER, WPN_SNIPER); spoils_apply(&a, 11); CHECK(a.weapon == WPN_PLASMA_RIFLE, "marine sniper -> plasma rifle");
    a = mk(GP_MARINE, GP_HUMAN, 1 + WPN_ROCKET, WPN_ROCKET); spoils_apply(&a, 11); CHECK(a.weapon == WPN_ROCKET && a.ai_trigger == 7, "rocket is not listed: kept");
    /* never touched */
    a = mk(GP_GRUNT, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 12); CHECK(a.weapon == WPN_PLASMA_PISTOL && a.ai_trigger == 7, "grunt keeps its Covenant gun");
    a = mk(GP_ELITE, GP_COVENANT, 20, GP_WEAPON_UNKNOWN); spoils_apply(&a, 10); CHECK(a.weapon == GP_WEAPON_UNKNOWN && a.ai_trigger == 7, "sword elite keeps the sword");
    a = mk(GP_ELITE, GP_COVENANT, 21, GP_NO_WEAPON); spoils_apply(&a, 10); CHECK(a.weapon == GP_NO_WEAPON, "unarmed stays unarmed");
    a = mk(GP_FLOODCOMBAT, GP_FLOOD, 1 + WPN_SHOTGUN, WPN_SHOTGUN); spoils_apply(&a, 10); CHECK(a.weapon == WPN_SHOTGUN, "flood keeps its gun");
    a = mk(GP_MARINE, GP_COVENANT, 1 + WPN_PISTOL, WPN_PISTOL); spoils_apply(&a, 11); CHECK(a.weapon == WPN_PISTOL, "a marine kind in another faction is not an ally");
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); a.state = GP_DEAD; spoils_apply(&a, 10); CHECK(a.weapon == WPN_PLASMA_PISTOL, "a dead actor is left");
    a = mk(GP_ELITE, GP_COVENANT, GP_INVALID_ID, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PLASMA_PISTOL, "no variant yet: left");
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 99); CHECK(a.weapon == WPN_PLASMA_PISTOL, "model not found: left");
    skull_on_flag = 0;
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PLASMA_PISTOL && a.ai_trigger == 7, "skull OFF: nothing changes");
    skull_on_flag = 1;
    /* idempotent, and a respawn (the weapon back to the variant's) takes it again */
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PISTOL, "twice is once");
    a.weapon = WPN_PLASMA_PISTOL; a.ai_trigger = 7; spoils_apply(&a, 10); CHECK(a.weapon == WPN_PISTOL && a.ai_trigger == 100, "a respawn takes the swap again");
    /* the map has no pistol variant: the trigger is missing, the elite keeps its gun; a new map is read again */
    map = 6; variants[WPN_PISTOL].ai_trigger = WPN_NO_TRIGGER;
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PLASMA_PISTOL && a.ai_trigger == 7, "no trigger on this map: kept");
    map = 7; variants[WPN_PISTOL].ai_trigger = 100; def_present[WPN_PISTOL] = 0;
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_PISTOL, WPN_PLASMA_PISTOL); spoils_apply(&a, 10); CHECK(a.weapon == WPN_PLASMA_PISTOL, "no definition: kept");
    /* P3: the Sword Elite throws frag, not plasma; nobody else changes */
    a = mk(GP_ELITE, GP_COVENANT, 20, GP_WEAPON_UNKNOWN); a.grenade_type = 1; skull_on_flag = 1; map = 5; spoils_apply(&a, 10); CHECK(a.grenade_type == 0 && a.weapon == GP_WEAPON_UNKNOWN, "sword elite: frag, sword kept");
    a = mk(GP_ELITE, GP_COVENANT, 20, GP_WEAPON_UNKNOWN); a.grenade_type = GP_NO_WEAPON; spoils_apply(&a, 10); CHECK(a.grenade_type == GP_NO_WEAPON, "sword elite with no grenades stays without");
    a = mk(GP_ELITE, GP_COVENANT, 1 + WPN_PLASMA_RIFLE, WPN_PLASMA_RIFLE); a.grenade_type = 1; spoils_apply(&a, 10); CHECK(a.grenade_type == 1, "a gun elite keeps plasma grenades");
    a = mk(GP_GRUNT, GP_COVENANT, 20, GP_WEAPON_UNKNOWN); a.grenade_type = 1; spoils_apply(&a, 12); CHECK(a.grenade_type == 1, "a grunt keeps plasma grenades");
    a = mk(GP_ELITE, GP_COVENANT, 20, GP_WEAPON_UNKNOWN); a.grenade_type = 1; skull_on_flag = 0; spoils_apply(&a, 10); CHECK(a.grenade_type == 1, "skull OFF: plasma stays"); skull_on_flag = 1;
    if (!fails) puts("spoils: ok");
    return fails != 0;
}
'''


class SpoilsRule(unittest.TestCase):
    def test_rule_in_host_harness(self):
        self.assertIsNotNone(CC, "gcc not found")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "h.c"
            exe = Path(tmp) / ("h.exe" if os.name == "nt" else "h")
            src.write_text(HARNESS % spoils_source())
            r = subprocess.run([CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-o", str(exe), str(src)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("spoils: ok", r.stdout)
            # #474: a silent keep says why, once a map for each (kind, gun, result); grunts, swords and the dead leave no line
            self.assertIn("SPOILS: on", r.stdout)
            self.assertIn("SPOILS: kind 4 gun 2 -> 0", r.stdout)   # an elite's plasma pistol became the pistol
            self.assertIn("kept (no gun the graph has a stance, the map a trigger and a definition for)", r.stdout)
            self.assertIn("kept (model not resident)", r.stdout)
            self.assertNotIn("SPOILS: kind 2 ", r.stdout)   # GP_GRUNT
            lines = [l for l in r.stdout.splitlines() if l.startswith("SPOILS: kind")]
            self.assertLessEqual(max(lines.count(l) for l in lines), 4)   # at most once for each of the harness's maps


class SpoilsWiring(unittest.TestCase):
    def test_gate_and_call_sites(self):
        self.assertIn("static inline int skull_spoils_on(void) { return skull_on(SKULL_SPOILS); }", LEVEL)   # campaign only: skull_on reads skull_world_ok
        self.assertIn("if(slot>=0) spoils_apply(&gameplay.actors[slot],s->model_tag);", LEVEL)   # every refresh of populate_actors, after the variant block
        self.assertIn("held_models[a->weapon] >= 0 || !skull_spoils_on() ? held_models[a->weapon] : spoils_held_alt(a->weapon)", LEVEL)   # skull OFF: the model lookup is unchanged
        self.assertEqual(LEVEL.count("spoils_apply("), 2)   # the definition and the one call
        self.assertIn("    spoils_sword_grenade(a);\n", LEVEL)   # P3 runs inside spoils_apply, behind the skull gate

    def test_grunts_and_swords_are_not_listed(self):
        src = spoils_source()
        self.assertIn("a->kind == GP_ELITE || a->kind == GP_JACKAL", src)
        self.assertIn("a->kind == GP_MARINE || a->kind == GP_CREW", src)
        self.assertNotIn("GP_GRUNT", src)
        self.assertNotIn("GP_COVENANT", src)   # the level glue compares no faction number (test_campaign_allegiance): the covenant is game team 3 through gameplay_faction_of_team
        self.assertEqual(src.count("gameplay_faction_of_team(SPOILS_TEAM_COVENANT)"), 2)
        self.assertIn("native < 0 || native >= WPN_TYPES", src)   # the integrated weapon (sword) is kept

    def test_no_new_actor_state(self):
        gp = (ROOT / "src/gameplay.h").read_text(encoding="latin-1")
        self.assertNotIn("spoils", gp.lower())   # gameplay_t is untouched (45,024 B)


if __name__ == "__main__":
    unittest.main()
