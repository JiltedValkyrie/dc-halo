"""Needler needle pops (lead item list, 2026-10-29): the non-super detonation visual, the parent destroyed detach, the needle's world impact, and the
player's super combine that stays out (OpenCE game_engine_running gate). Behaviour is tested in C (tests/gameplay_test.c needle_parent_death against the
real c40 weapons.bin; tests/fx_test.c needle_detonate_cases); level.c cannot be built on the host, so its glue is pinned here as source text.
Run: python -m unittest tests.test_needle_pop"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Detonate(unittest.TestCase):
    def test_fx_api_and_body(self):
        fxh = (ROOT / "src/fx.h").read_text(encoding="utf8")
        self.assertIn("void fx_needle_detonate(fx_t *fx, const float pos[3], const float normal[3], int decal);", fxh)
        self.assertIn("void fx_needle_detonate_r(fx_t *fx, const float pos[3], const float normal[3], float decal_radius);", fxh)   # F-DECAL-SIZES: the tag's size
        self.assertIn("#define FX_NEEDLE_DECAL 0.07f", fxh)
        fx = (ROOT / "src/fx.c").read_text(encoding="utf8")
        self.assertIn("void fx_needle_detonate(fx_t *fx, const float pos[3], const float normal[3], int decal) { fx_needle_detonate_r(fx, pos, normal, decal ? FX_NEEDLE_DECAL : 0.0f); }", fx)
        self.assertIn("if (decal_radius > 0.0f) fx_decal(fx, pos, normal, decal_radius);", fx)   # the scorch lies on the surface it stuck to, not the floor
        self.assertIn("const int lowest = fx->cap <= 32;", fx)                    # the tier scale: the lowest pool makes 6 spikes, 1 puff
        self.assertIn("unsigned spikes = lowest ? 6u : 5u + (unsigned)(frand(fx) * 4.0f);", fx)
        self.assertIn("if (spikes > 8u) spikes = 8u;", fx)

    def test_gameplay_sends_the_needle_flag_only_without_an_area(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("} else if (d->render_class == WPN_RENDER_MODEL) {", gp)
        self.assertIn("float info[3] = { parent != GP_TARGET_NONE ? -1.0f : 0.0f, 0.0f, 0.0f };", gp)   # target[0] -1: stuck to a unit (no scorch)
        self.assertIn("if (parent == GP_TARGET_NONE) scorch_dir_pack(p->into, info + 1);", gp)   # else its direction, packed as a blast's
        self.assertIn("if (cutoff > 0.0f) {\n        float info[3] = { cutoff, 0.0f, 0.0f };", gp)   # the area explosions are unchanged

    def test_level_routes_the_needle_detonate(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("if(kind==GP_EVENT_EXPLOSION && target[0]<=0.0f) {", level)   # no cutoff: a needle (an area blast has target[0] > 0)
        self.assertIn("scorch_dir_unpack(target+1,into);", level)
        self.assertIn("normal[0]=-into[0];normal[1]=-into[1];normal[2]=-into[2];", level)   # the decal lies on the struck surface
        self.assertIn("fx_needle_detonate_r(&fx_pool,pos,normal,target[0]<0.0f || !fx_scorch_on_structure(pos,into) ? 0.0f : needle_decal_radius(id,pos));", level)
        self.assertIn("else if(kind==GP_EVENT_EXPLOSION) {", level)
        self.assertIn("fx_blast(pos,into,target[0]>0 ? target[0] : 2.5f);", level)   # the blast's scorch on the structure, fitted (F-DECAL-SURFACE, F-DECAL-CENTRE)


class ParentDestroyed(unittest.TestCase):
    def test_destroyed_units_detach_their_needles(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("static int destroyed_after_dying_kind(const gameplay_actor_t *a) { return a->kind == GP_CARRIER || a->kind == GP_INFECTION || a->kind == GP_SENTINEL_K; }", gp)
        self.assertIn("if (destroyed_after_dying_kind(a)) detach_destroyed_needles(g, body);", gp)   # the kill (cause_damage)
        self.assertIn("detach_destroyed_needles(g, slot);   /* a carrier:", gp)                     # the suicide swing's end
        helper = gp[gp.index("static void detach_destroyed_needles(gameplay_t *g, int unit) {"):]
        helper = helper[:helper.index("\n}\n") + 3]
        self.assertIn("p->flags = (uint8_t)((p->flags & ~GP_PF_ATTACHED) | GP_PF_COUNTING);", helper)
        self.assertIn("p->attached = GP_TARGET_NONE;", helper)
        self.assertIn("p->arming = 1.0f;", helper)                              # projectiles.c:434-435
        self.assertIn("p->timer = 1.0f;", helper)                               # projectiles.c:435

    def test_a_dead_unit_does_not_detach(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertNotIn("detach_destroyed_needles(g, a", gp)                 # the actor pointer is not a slot: only the slot callers
        self.assertEqual(gp.count("detach_destroyed_needles(g, "), 2)          # the kill (cause_damage) and the suicide swing's end

    def test_the_super_combine_still_needs_a_parent_and_skips_the_player(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        # OpenCE projectiles.c:1380 needs the parent biped to be an AI unit or a running game engine (game_engine_running is false in campaign:
        # game_engine_list.c index 0 is NULL); the port keeps the skip of the player (parent -1).
        self.assertIn("if ((d->flags & 8u) && !(p->flags & GP_PF_SUPER_DONE) && parent >= 0) {", gp)


class Impact(unittest.TestCase):
    def test_bodies_are_marked_on_the_impact_event(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("emit(g, world, GP_EVENT_PROJECTILE_IMPACT, p->def | (hit_unit ? 1u << 13 : 0u) | (hit->kind == HIT_MEDIA ? 1u << 14 : 0u) | (hit_surface(hit) & 63u) << 15, hit->point, info);", gp)   # bit 14: water; bits 15-20 the material (F-DECAL-SIZES)

    def test_a_needle_on_the_world_gets_the_spark(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("const wpn_projectile_def_t *d=weapon_projectile(id&8191u);", level)
        self.assertIn("} else if(d->render_class==WPN_RENDER_MODEL && d->area_cutoff<=0.0f && !(id>>13&1u)) {", level)


if __name__ == "__main__":
    unittest.main()
