"""#142 shield scenery (c_field_generator, the Covenant shield walls): the bake (tools/assets/convert_object_collision.py objshield.bin + the shield-off objcoll row) and the
runtime wiring (src/level.c shield_gen_*, src/gameplay.c vehicle_cause_damage's shield step, src/objcoll.c objcoll_set_entry / objcoll_trace_entry; host test in
tests/object_collision_test.c). OpenCE objects/damage.c :658-683 object_deplete_shield, :1009-1013 stun, :2096-2142 object_damage_update, :2660-2689
object_permutation_shield_regions."""
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_object_collision as coc  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
GAMEPLAY = (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8").replace("\r\n", "\n")
MAPS = {"b30": 2, "c10": 14, "d20": 28, "b40": 10, "c40": 29, "d40": 7, "a50": 2}   # placed generators (Scholar's count, the census agrees)


class Bake(unittest.TestCase):
    def test_row_layout_and_round_trip(self):
        self.assertEqual(coc.SHIELD.size, 48)   # level.c SHIELD_ROW_BYTES
        self.assertEqual(coc.SHIELD_OFF, 0x80000000)
        self.assertIn("#define SHIELD_ROW_BYTES 48u", LEVEL)
        self.assertIn("#define OBJCOLL_SHIELD_OFF 0x80000000u", (ROOT / "src" / "objcoll.h").read_text(encoding="utf-8"))
        row = coc.SHIELD.pack(98, 100.0, 210.0, 1 / 120, 0.0, 111, 111, 16, 0, b"shield")
        self.assertEqual(coc.read_shields(coc.build_shields([row])), [coc.SHIELD.unpack(row)])
        self.assertEqual(coc.read_shields(coc.build_shields([])), [])

    def test_shield_regions(self):
        coll = {"regions": [{"flags": 16, "permutations": [1, 2]}, {"flags": 16, "permutations": [1]}, {"flags": 0, "permutations": [1, 2]}]}
        self.assertEqual(coc.shield_regions(coll), {0: 1})   # flagged `disappears when shield is off` AND a second permutation

    def test_real_maps(self):
        built = [m for m in MAPS if (ROOT / "assets_build" / m / "tags.pak").exists()]
        if not built:
            self.skipTest("no built campaign map with shield walls")
        import collision_parts as cparts
        import convert_campaign as cc
        for name in built:
            d = ROOT / "assets_build" / name
            pack = cc.Pack(d)
            scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
            shields = []
            models, census = coc.collect(pack, scenario, cparts.model_blobs(d), cc.NONE, features=True, shields=shields)
            pack.stream.close()
            rows = coc.read_shields(coc.build_shields(shields))
            self.assertEqual(len(rows), 1, name)
            tag, max_shield, stun, recharge, min_stun, deplete, recharging, material, _, region = rows[0]
            self.assertEqual((max_shield, stun, min_stun, material, region.rstrip(b"\0")), (100.0, 210.0, 0.0, 16, b"shield"), name)   # 100, 7 s, 0, jackal energy shield
            self.assertAlmostEqual(recharge, 1 / 120, places=7)   # 4 s
            self.assertEqual(deplete, recharging)   # both effects are `shield depletion`
            self.assertEqual(pack.tags[deplete].path, "sound\\sfx\\weapons\\shield fx\\deplete")
            areas = d / "sfx" / "sfx_areas.json"
            if areas.exists():   # the sound is in the map's sfx bank (common, or b30's script group: sfx.c group_stream loads any group by tag), else world_sound plays nothing
                import json
                groups = json.loads(areas.read_text(encoding="utf-8"))["groups"]
                banked = {e["tag"] for g in groups.values() for e in ((g or {}).get("entries") or [])}
                self.assertIn(deplete, banked, name)
            on = next(m for m in models if m[0] == tag)
            off = next(m for m in models if m[0] == tag | coc.SHIELD_OFF)
            self.assertEqual((len(on[1]), len(off[1])), (1, 1), name)
            self.assertEqual((off[2], off[3]), (on[2], on[3]))   # one box: the instance keeps it
            self.assertLess(len(off[1][0][1]), len(on[1][0][1]))   # the base alone (18 surfaces of 37)
            placed = sum(r["placed"] for r in census if r["object"].endswith("c_field_generator"))
            self.assertEqual(placed, MAPS[name], name)


class Wiring(unittest.TestCase):
    def test_gameplay_shield_step(self):
        self.assertIn("uint8_t shield_only;", (ROOT / "src" / "gameplay.h").read_text(encoding="utf-8"))
        at = GAMEPLAY.index("static int vehicle_cause_damage(gameplay_t *g, int vehicle, const dmg_t *d, const gameplay_hit_t *hit, const gameplay_world_t *world) {")
        body = GAMEPLAY[at:GAMEPLAY.index("\n}\n", at)]
        step = body[body.index("if (vi.shield_only) {"):body.index("float amount = vi.body_mult * total;")]
        self.assertIn("if (def && (def->flags & GP_DMGF_SKIPS_SHIELDS)) return 0;", step)
        self.assertIn("total * wpn_damage_material_modifier(def, vi.material) / vi.max_body", step)
        self.assertNotIn("team_row", step)   # scenery has no team
        self.assertLess(body.index("if (enemy_attack) {"), body.index("if (vi.shield_only) {"))   # the matg enemy damage row is in the roll (damage.c:1510)

    def test_level_wiring(self):
        for needle in ('shield_rows_load(map_file("campaign/objshield.bin"));', "shield_gens_bind();   /* #142", "shield_gens_tick();   /* #142",
                       "shield_gens_reset();   /* #142", "if (shield_gen_swap(m, pl)) return;   /* #142",
                       "return VEHICLE_MAX + DMGT_MAX + gi;", "if (vi >= VEHICLE_MAX + DMGT_MAX) return shield_gen_info(vi - VEHICLE_MAX - DMGT_MAX, out);",
                       "if (vi >= VEHICLE_MAX + DMGT_MAX) return shield_gen_damage(vi - VEHICLE_MAX - DMGT_MAX, fraction);",
                       "if (vi >= VEHICLE_MAX + DMGT_MAX) return shield_gen_distance(vi - VEHICLE_MAX - DMGT_MAX, point);"):
            self.assertIn(needle, LEVEL)
        start = LEVEL.index("static int restore_checkpoint(void) {")
        self.assertIn("shield_gens_reset();", LEVEL[start:LEVEL.index("\n}\n", start)])
        self.assertIn("typedef struct { float shield; uint16_t stun; int16_t inst; } shield_gen_t;", LEVEL)   # 8 B a generator
        self.assertIn("#define SHIELD_GEN_MAX 32", LEVEL)
        mp = LEVEL[LEVEL.index("#else   /* the MULTIPLAYER ELF plays no campaign map"):]
        self.assertIn("#define SHIELD_GEN_MAX 0", mp[:400])   # nothing resident in the MP ELF

    def test_opence_order(self):
        tick = LEVEL[LEVEL.index("static void shield_gens_tick(void) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertLess(tick.index("if (s->stun) { s->stun--; continue; }"), tick.index("objcoll_set_entry(s->inst, r->on);"))   # the stun first (:2098)
        self.assertLess(tick.index("objcoll_set_entry(s->inst, r->on);"), tick.index("s->shield = shz_fminf(s->shield + r->recharge * recharge, 1.0f);"))   # region back on the first recharging tick
        self.assertIn("wpn_difficulty_team(WPN_DIFF_ENEMY_RECHARGE, gameplay.difficulty, 0)", tick)
        dmg = LEVEL[LEVEL.index("static int shield_gen_damage(int g, float fraction) {"):]
        dmg = dmg[:dmg.index("\n}\n")]
        self.assertIn("objcoll_set_entry(s->inst, r->off);", dmg)
        self.assertIn("world_sound(c, r->sound[0], 255);", dmg)
        self.assertEqual(len(re.findall(r"objcoll_set_entry\(", LEVEL)), 3)   # deplete, recharge, reset: nothing else


if __name__ == "__main__":
    unittest.main()
