"""Projectile and hitscan impact sounds and particles (53 VF2b, docs/VEHICLES.md "Impact sounds and particles"). The behaviour is tested in C (tests/gameplay_test.c impact_sounds against the
real weapons.bin tables, tests/fx_test.c fx_plasma_impact); level.c cannot be built on the host, so its glue is pinned here as source text.
Run: python -m unittest tests.test_impact_fx"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Wiring(unittest.TestCase):
    def test_gameplay_emits_the_response_sound_for_every_hit(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("if (impact_velocity > 1.0f / 120.0f && d->render_class != WPN_RENDER_GRENADE) {", gp)   # projectiles.c :1731-1745: effects above 1/120
        self.assertIn("const uint32_t impact_sound = potential ? rs->potential_sound : rs->default_sound;", gp)
        self.assertIn("static void hitscan_sound(", gp)
        self.assertEqual(gp.count("hitscan_sound(g, world, d, &hit);"), 3)   # a world hit, a hull hit, a body hit
        self.assertIn("static unsigned hit_surface(const hit_t *h)", gp)
        self.assertIn("world->trace_m(world->user, from, to, radius, &m, &device);", gp)        # the struck surface's own material, for the sound only
        self.assertIn("hit->material = GP_MAT_STONE; hit->surface = GP_MAT_STONE;", gp)            # the response row (behaviour) is unchanged

    def test_the_water_splash_sound_is_not_played_twice(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertNotIn("uint32_t splash = potential", gp)   # the generic impact sound above covers the media hit

    def test_level_gates_and_draws(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("if(kind==GP_EVENT_SOUND) { if(impact_sound_ok(pos,id)) world_sound(pos,id,200);return; }", level)
        self.assertIn("if(now-any_tick<2u) return 0;", level)                                       # one sound every 2 ticks in all
        self.assertIn("now-last_tick[i]<3u", level)                                                  # the same sound once per 3 ticks
        self.assertIn("dx*dx+dy*dy+dz*dz>40.0f*40.0f", level)                                        # none past 40 wu
        self.assertIn("if(kind==GP_EVENT_PROJECTILE_IMPACT) { projectile_impact_fx(id,pos,target);return; }", level)
        self.assertIn("fx_plasma_impact(&fx_pool,pos,normal,", level)
        self.assertIn("frame_count>=4", level)                                                       # at most 4 impact effects a frame
        self.assertIn("dx*dx+dy*dy+dz*dz>25.0f*25.0f", level)

    def test_fx_api(self):
        self.assertIn("void fx_plasma_impact(fx_t *fx, const float pos[3], const float normal[3], float r, float g, float b);", (ROOT / "src/fx.h").read_text(encoding="utf8"))


if __name__ == "__main__":
    unittest.main()
