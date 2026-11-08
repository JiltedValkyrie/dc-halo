"""Projectile and hitscan impact sounds and particles (53 VF2b, docs/archive/feature/VEHICLES.md "Impact sounds and particles"). The behaviour is tested in C (tests/gameplay_test.c impact_sounds against the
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
        self.assertIn("shz_mag_sqr3f(dx,dy,dz)>40.0f*40.0f", level)                                        # none past 40 wu
        self.assertIn("if(kind==GP_EVENT_PROJECTILE_IMPACT) { projectile_impact_fx(id,pos,target);return; }", level)
        self.assertIn("fx_plasma_impact(&fx_pool,pos,normal,", level)
        self.assertIn("frame_count>=4", level)                                                       # at most 4 impact effects a frame
        self.assertIn("shz_mag_sqr3f(dx,dy,dz)>25.0f*25.0f", level)

    def test_fx_api(self):
        self.assertIn("void fx_plasma_impact(fx_t *fx, const float pos[3], const float normal[3], float r, float g, float b);", (ROOT / "src/fx.h").read_text(encoding="utf8"))


def _body(src, start, end):
    """The text of one C function: from its header to the next top-level function's header."""
    i = src.index(start)
    return src[i:src.index(end, i + len(start))]


class BodyImpactWiring(unittest.TestCase):
    """GP_EVENT_BODY_IMPACT (the blood of a body hit, gameplay.c emit_body_impact -> level.c body_impact_fx), pinned as source: the decal ray is
    structure only, the splat and the spatter go to the fx pool, and draw_decals draws the scorches then the blood in two passes."""

    def test_combat_event_dispatches_the_body_impact(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("if(kind==GP_EVENT_BODY_IMPACT) { body_impact_fx(id,pos,target);return; }", level)

    def test_body_impact_fx_traces_structure_only(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        fx = _body(level, "static void body_impact_fx(", "static void combat_event(")
        self.assertIn("coll_trace_vision(pos,to,&t);", fx)   # the BSP's solid hull: no placed scenery, no doors (CE decals.c:2305-2328 structure)
        self.assertNotIn("coll_trace(", fx)                    # coll_trace would sweep the objcoll hook too
        self.assertIn("fx_blood_decal(&fx_pool,at,t.normal,sp->decal_radius,rgb);", fx)
        self.assertIn("fx_blood_spatter(&fx_pool,pos,dir,rgb,sp->burst_count", fx)
        self.assertIn("shz_vec3_reflect(vdir,vn)", fx)         # the marker math on SH4ZAM (CE projectiles.c reflect_vector3d)
        self.assertIn("if(frame_count>=4) return;", fx)        # at most 4 hits a frame
        self.assertIn("shz_mag_sqr3f(dx,dy,dz)<=25.0f*25.0f", fx)    # particles within 25 wu

    def test_draw_decals_two_passes_one_header_switch(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        draw = _body(level, "static void draw_decals(void) {", "/* ---- object shadows")
        self.assertIn("for (int pass = 0; pass < 2; pass++)", draw)   # the scorches, then the blood
        self.assertIn("if (!d->live || d->blood != pass || !(pass ? blood_ok : scorch_ok))", draw)
        self.assertIn("verts_left > 12; i++) {", draw)                   # the vertex budget gate is kept
        self.assertIn("pvr_prim(&fx_hdr[d->blood ? FX_SHEET_SMOKE : FX_SHEET_DECAL][0], sizeof(fx_hdr[0][0]));", draw)
        self.assertIn("argb = (uint32_t)(fade * 255.0f + 0.5f) << 24", draw)   # the splat is alpha blended, not the double multiply
        # Cortana 11-07: a newer blood splat lies 0.001 wu higher (age in the ring's last 8: at most +0.007 wu over the 0.012 lift); scorches keep one lift
        self.assertIn("if (d->blood) {", draw)
        self.assertIn("lift += 0.001f * (float)(((i + cap - fx_pool.decal_next % cap) % cap) & 7u);", draw)
        self.assertLess(draw.index("lift += 0.001f"), draw.index("float cx0 = d->pos[0] + nx * lift"))

    def test_chief_armour_bleeds_red(self):
        """Halo: DCE DEPARTURE (her ruling 2026-10-29): the Chief's armour (MAT_CYBORG_ARMOR 21, the player's body material) takes the human red
        default, not the pale peach its tag's tint gives (weapons.bin row, tests/test_weapons.py). The override is by material, in the engine."""
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        fx = _body(level, "static void body_impact_fx(", "static void combat_event(")
        self.assertIn("Halo: DCE DEPARTURE (her ruling 2026-10-29): the Chief's armour bleeds red, the tag's tint is pale peach", fx)
        self.assertIn("if(sp->tint565 && (id>>14&63u)!=21u)", fx)   # the tag's tint is used for every material but the armour
        self.assertIn("float rgb[3]={0.424f,0.082f,0.09f};", fx)     # the human red default (tint 0)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("MAT_CYBORG_ARMOR = 21", gp)                   # the material the override names

    def test_splat_follows_the_row_without_a_deca_count(self):
        """The v11 row keeps the first decal part only (no count): one splat per hit, drawn when the reach is not zero and the marker is not none."""
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        fx = _body(level, "static void body_impact_fx(", "static void combat_event(")
        self.assertNotIn("decal_count", fx)
        self.assertIn("if(sp->decal_reach<=0.0f) return;", fx)
        self.assertIn("if(sp->decal_marker==WPN_MARK_NONE) return;", fx)

    def test_emit_body_impact_has_no_grenade_exception(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        emit = _body(gp, "static void emit_body_impact(", "void gameplay_impact_normal(")
        self.assertIn("if (!d || def >= 8192u || material >= WPN_MATERIALS) return;", emit)   # projectiles.c:1751-1783: every projectile
        self.assertNotIn("WPN_RENDER_GRENADE", emit)


if __name__ == "__main__":
    unittest.main()
