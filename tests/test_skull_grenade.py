"""#473 F-SKULLBASHER P4a: the skull grenade, gameplay half. The numbers run in tests/gameplay_test.c (skull_grenade, with the real weapons.bin: contact detonation, 2x radius, 0.75 damage,
no danger to the AI, the blast 0.05 wu off the surface, the water plane, Boom never 4x, the slot mask); here the wiring and the memory claim are pinned as source."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


GP = read("src/gameplay.c")
GPH = read("src/gameplay.h")
LEVEL = read("src/level.c")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start) + 3]


class SkullGrenade(unittest.TestCase):
    def test_the_mask_lives_outside_gameplay_t(self):
        # gameplay_t is copied whole into the checkpoint: a byte a projectile would cost 64 x 4 B twice. 8 B of module state instead, and nothing in the struct.
        self.assertIn("static uint64_t skull_nades;", GP)
        self.assertIn('_Static_assert(GP_MAX_PROJECTILES <= 64, "skull_nades is one bit a projectile slot");', GP)
        projectile = GPH[GPH.index("typedef struct {\n    float pos[3], vel[3], prev[3];"):GPH.index("} gameplay_projectile_t;")]
        self.assertNotIn("skull", projectile)
        self.assertNotIn("skull_nades", GPH)

    def test_the_throw_sets_it_and_every_new_projectile_clears_its_slot(self):
        throw = GP[GP.index("gameplay_projectile_t *p = &g->projectiles[made];"):]
        throw = throw[:throw.index("float speed = GP_GRENADE_SPEED;")]
        self.assertIn("if ((skull_mask & GP_SKULL_GRENADE) && type == 0) { skull_nades |= 1ull << (unsigned)made; p->arming = 1.0f; }", throw)   # the frag only
        fire = function(GP, "int gameplay_fire_projectile(gameplay_t *g, unsigned def,")
        self.assertIn("skull_nades &= ~(1ull << (unsigned)slot);", fire)
        self.assertIn("skull_nades = 0;", function(GP, "void gameplay_projectiles_delete_all(gameplay_t *g) {"))
        self.assertIn("skull_nades = 0;", function(GP, "void gameplay_clear_actors(gameplay_t *g) {"))
        self.assertEqual(1, len(re.findall(r"p->active = 1;", function(GP, "int gameplay_fire_projectile(gameplay_t *g, unsigned def,"))))

    def test_contact_detonation_and_the_offset(self):
        collide = function(GP, "static void collide(gameplay_t *g, gameplay_projectile_t *p")
        block = collide[collide.index("if (skull_nade(p, g)) {"):collide.index("if (response == WPN_RESP_OVERPENETRATE) {")]
        self.assertIn("response = WPN_RESP_DETONATE;", block)   # any hit: wall, floor, body, hull, the water plane
        self.assertIn("p->pos[k] += hit->normal[k] * (d->collision_radius + 0.05f);", block)

    def test_one_condition_for_the_radius_and_the_damage(self):
        area = function(GP, "static void area_damage(gameplay_t *g, int owner, unsigned faction,")
        self.assertIn("if ((skull_mask & GP_SKULL_BOOM) || area_skull) { cutoff *= 2.0f; falloff *= 2.0f; }", area)   # Boom and a skull grenade together: 2x, never 4x
        self.assertIn("if (area_skull) { lower *= 0.75f; lo *= 0.75f; hi *= 0.75f; }", area)
        detonate = function(GP, "static void detonate(gameplay_t *g, gameplay_projectile_t *p")
        self.assertIn("area_skull = skull;", detonate)
        self.assertIn("area_skull = 0;", detonate)
        self.assertIn("p->def | (skull ? GP_EXPLOSION_SKULL : 0u)", detonate)

    def test_no_danger_to_the_ai(self):
        live = function(GP, "int gameplay_live_grenades(const gameplay_t *g, uint8_t live[GP_GREN_LIVE]) {")
        self.assertIn("&& !skull_nade(p, g)", live)

    def test_the_level_asks_for_it(self):
        self.assertIn("static inline int skull_grenade_mode(void) { return skull_world_ok() && ((skull_held && skull_two) || skull_all_on()); }", LEVEL)
        self.assertIn("(skull_grenade_mode() ? GP_SKULL_GRENADE : 0u)", function(LEVEL, "static void skull_frame(void) {"))
        self.assertIn("skull_held=checkpoint.skull_held;skull_two=0;gameplay_skull_grenades_clear();", LEVEL)   # a revert: the ones in flight are plain
        self.assertIn("blast_light_note(id & ~GP_EXPLOSION_SKULL,pos,(id & GP_EXPLOSION_SKULL)!=0u);", LEVEL)   # the light finds the frag by its definition index, the mark picks the green row
        self.assertIn("#define GP_EXPLOSION_SKULL 0x10000u", GPH)
        self.assertIn("GP_SKULL_GRENADE = 4", GPH)
        self.assertIn("mask & (GP_SKULL_MYTHIC | GP_SKULL_BOOM | GP_SKULL_GRENADE)", GP)


class SkullBlastLook(unittest.TestCase):
    """P4b: the spore green light, the 9 wu quad and the pool under the flying skull (Gouache FINAL)."""

    def test_the_third_row(self):
        self.assertIn("blast_def[3] = {", LEVEL)
        self.assertIn("{ { 0.60f, 0.95f, 0.30f }, 10.0f, 45, 0, SKULL_BLAST_HALF },", LEVEL)   # the frag's 45 ticks, linear, the same radius 10
        self.assertIn("#define SKULL_BLAST_HALF 9.0f", LEVEL)   # the fallback is 6 wu: change this one number
        self.assertIn("if (skull && kind == 0) kind = 2;", LEVEL)   # only the FRAG goes green; the plasma stays cyan
        self.assertIn("floor_quad_at(c, hit.normal, blast_def[kind].half, b->quad);", LEVEL)
        self.assertIn("floor_quad_at(c, hit.normal, BLAST_CORE_HALF, b->core);", LEVEL)   # the hot centre is the same 1.5 wu

    def test_the_green_is_one_colour(self):
        r, g, b = 0.60, 0.95, 0.30
        rgb565 = (round(r * 31) << 11) | (round(g * 63) << 5) | round(b * 31)
        self.assertEqual(0x9F89, rgb565)
        self.assertIn("#define SKULL_BLAST_RGB565 0x9F89u", LEVEL)

    def test_the_pool_under_the_flying_skull(self):
        floor = function(LEVEL, "static void draw_plasma_floor(void) {")
        self.assertIn("gameplay_projectile_is_skull(&gameplay,chosen[i]) ? SKULL_BLAST_RGB565 : lit->light_rgb565", floor)
        self.assertIn("int gameplay_projectile_is_skull(const gameplay_t *g, int slot)", GPH)
        self.assertIn("g->projectiles[slot].active && (int)((skull_nades >> (unsigned)slot) & 1u)", GP)


class SkullGrenadeModel(unittest.TestCase):
    """P4c: the held skull's model flies the frag's arc (Gouache: as is, no glow, trail, tint or HUD icon)."""

    def test_the_model_is_placed_first_and_the_card_is_left_out(self):
        sync = function(LEVEL, "static void skull_art_sync(void) {")
        self.assertTrue(sync.startswith("static void skull_art_sync(void) {\n    skull_nade_art = 0;"))   # reset before every early return
        grenade = sync[sync.index("gameplay_projectile_is_skull(&gameplay, i)"):sync.index("skull_place_next(NULL)")]
        self.assertIn("shz_lerpf(g->prev[0], g->pos[0], frac)", grenade)   # drawn between the ticks like draw_projectiles' head
        self.assertIn("gameplay.tick * 3u + (unsigned)i * 7u) * 0.35f", grenade)   # the frag card's own spin (draw_grenade_card)
        self.assertLess(sync.index("gameplay_projectile_is_skull"), sync.index("skull_place_next(NULL)"))   # first: a place or a dropped skull never takes its slot
        self.assertIn("skull_nade_art |= 1ull << (unsigned)i;", grenade)
        draw = function(LEVEL, "static void draw_projectiles(void) {")
        self.assertIn("if ((skull_nade_art >> (unsigned)i) & 1ull) continue;", draw)   # only when the model was placed: no model, the frag's card stays
        self.assertIn("static int skull_art_put(const float pos[3], float yaw) {", LEVEL)

    def test_no_memory_beyond_eight_bytes(self):
        self.assertEqual(1, LEVEL.count("static uint64_t skull_nade_art;"))
        self.assertIn("#define SKULL_ART_PLACE 4 ", LEVEL)   # the placement reserve is unchanged: no extra placement row


if __name__ == "__main__":
    unittest.main()
