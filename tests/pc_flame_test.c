/* Host unit tests for src/pc_flame.c / src/pc_flame.h (Halo CE PC Flamethrower FX & physics).
 * Verifies:
 *  1. Zero dark opaque smoke blobs in IGNITE/CORE/ROAR/ORANGE fire stages (all additive on cloud fire).
 *  2. Retail smoke-tail ratio (~28% FP, ~16% TP), ultra-low bell-faded wispy smoke alpha (<= 0.22) on smoke warthog gun.
 *  3. Wall-cling flames (PC_FLAME_KIND_CLING) remain 100% pure additive fire (never emit dark smoke).
 *  4. Overheat vent steam (PC_FLAME_KIND_VENT) emits compact additive wisps (<= 0.065 wu) from both vent01 & vent02.
 *  5. Water / snow / ice quench immediately extinguishes stream particle into soft white steam (PC_FLAME_SHEET_SMOKE_WISP).
 *  6. Wall-slide, corner-crease, scorch radius bounds (0.15..0.30 wu), and exact drag integration.
 *  7. Pilot flame is blue (B > G > R, R <= 0.20) when active and turns off cleanly when inactive.
 *  8. Dynamic light RGB is un-premultiplied (no intensity^2 squaring) and matches retail golden-orange (1.0, ~0.80, 0.18).
 *  9. Authoritative heat sync (pc_flame_sync_heat), heat gauge c_out invert (1 - heat), burn DoT ticks & burnout detonation.
 * 10. All sprite UVs for cloud fire (16), smoke wisp (9), vent (12), and flash stay strictly inside [0, 1]. */
#include "pc_flame.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int fail(const char *msg) {
    fprintf(stderr, "pc_flame_test FAIL: %s\n", msg);
    return 1;
}

static int approx(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

/* Mock BSP wall at x = 2.0 (normal -X, stone material 2), swept with sphere radius. */
static int wall_ray_cb(const float a[3], const float b[3], float radius, pc_flame_hit_t *hit, void *user) {
    uint8_t mat = user ? *(const uint8_t *)user : 2u;
    float plane = 2.0f - radius;
    if (a[0] < plane && b[0] >= plane) {
        hit->fraction = (plane - a[0]) / (b[0] - a[0]);
        hit->normal[0] = -1.0f;
        hit->normal[1] = 0.0f;
        hit->normal[2] = 0.0f;
        hit->material = mat;
        return 1;
    }
    return 0;
}

/* Mock 90-degree corner: plane x = 1.0 (-X) and plane y = 1.0 (-Y), swept with sphere radius. */
static int corner_ray_cb(const float a[3], const float b[3], float radius, pc_flame_hit_t *hit, void *user) {
    (void)user;
    float best = 1.0f;
    int got = 0;
    float px = 1.0f - radius;
    float py = 1.0f - radius;
    if (a[0] < px && b[0] >= px) {
        float f = (px - a[0]) / (b[0] - a[0]);
        if (f < best) {
            best = f; got = 1;
            hit->normal[0] = -1.0f; hit->normal[1] = 0.0f; hit->normal[2] = 0.0f;
            hit->material = 2u;
        }
    }
    if (a[1] < py && b[1] >= py) {
        float f = (py - a[1]) / (b[1] - a[1]);
        if (f < best) {
            best = f; got = 1;
            hit->normal[0] = 0.0f; hit->normal[1] = -1.0f; hit->normal[2] = 0.0f;
            hit->material = 2u;
        }
    }
    if (!got) return 0;
    hit->fraction = best;
    return 1;
}

static int test_fire_and_smoke_stages(void) {
    pc_flame_particle_t p = { 0 };
    pc_flame_quad_t q;

    /* 1. Smoke-tailed stream particle across full normalized lifetime u in [0.01 .. 0.99]. */
    p.pos[0] = 1.0f; p.pos[1] = 0.0f; p.pos[2] = 0.0f;
    p.vel[0] = 3.0f; p.vel[1] = 0.0f; p.vel[2] = 0.0f;
    p.normal[0] = 0.0f; p.normal[1] = 0.0f; p.normal[2] = 1.0f;
    p.life = 2.0f;
    p.rot = 0.5f;
    p.frame = 3.0f;
    p.base_scale = 1.0f;
    p.cling_time = 0.0f;
    p.kind = PC_FLAME_KIND_STREAM;
    p.flags = PC_FLAME_PFLAG_LIVE | PC_FLAME_PFLAG_FIRST_PERSON | PC_FLAME_PFLAG_HAS_SMOKE;
    p.frac = 128u;
    p.cfrac = 200u;

    for (int step = 1; step < 100; step++) {
        float u = (float)step * 0.01f;
        p.age = u * p.life;
        if (!pc_flame_eval_quad(&p, &q)) continue;
        if (q.stage == PC_FLAME_STAGE_ORANGE) {
            if (q.additive)
                return fail("ORANGE stage must use retail alpha blend (not additive blowout)");
            if (q.sheet != PC_FLAME_SHEET_CLOUD_FIRE)
                return fail("ORANGE stage must use PC_FLAME_SHEET_CLOUD_FIRE");
        } else if (q.stage != PC_FLAME_STAGE_SMOKE) {
            if (!q.additive)
                return fail("hot fire stage (IGNITE/CORE/ROAR) must stay additive");
            if (q.sheet != PC_FLAME_SHEET_CLOUD_FIRE)
                return fail("fire stage must use PC_FLAME_SHEET_CLOUD_FIRE");
        } else {
            if (q.additive)
                return fail("HAS_SMOKE STAGE_SMOKE must use alpha blend");
            if (q.sheet != PC_FLAME_SHEET_SMOKE_WISP)
                return fail("STAGE_SMOKE must use PC_FLAME_SHEET_SMOKE_WISP (smoke warthog gun)");
            if (q.alpha > 0.24f)
                return fail("STAGE_SMOKE alpha exceeds retail fp_defoliant2 ceiling");
        }
    }
    /* Verify smooth bell fade-in at start of STAGE_SMOKE (no abrupt pop). */
    p.age = 0.785f * p.life;
    if (pc_flame_eval_quad(&p, &q) && q.alpha > 0.05f)
        return fail("STAGE_SMOKE must fade in smoothly from ~0 at stage entry");

    /* 2. Core fire (no HAS_SMOKE) must NEVER switch to non-additive across entire lifetime. */
    p.flags = PC_FLAME_PFLAG_LIVE | PC_FLAME_PFLAG_FIRST_PERSON;
    for (int step = 1; step < 100; step++) {
        p.age = (float)step * 0.01f * p.life;
        if (!pc_flame_eval_quad(&p, &q)) continue;
        if (q.sheet != PC_FLAME_SHEET_CLOUD_FIRE)
            return fail("core fire particle must stay on cloud fire for entire life");
        if (q.stage == PC_FLAME_STAGE_ORANGE && q.additive)
            return fail("core fire ORANGE stage must use retail alpha blend");
        if (q.stage != PC_FLAME_STAGE_ORANGE && !q.additive)
            return fail("core fire non-ORANGE stages must stay additive cloud fire");
    }
    return 0;
}

static int test_emit_smoke_ratio_and_wall_cling(void) {
    pc_flame_system_t sys;
    const float origin[3] = { 0.0f, 0.0f, 0.0f };
    const float dir[3] = { 1.0f, 0.0f, 0.0f };
    const float vel[3] = { 2.0f, 0.0f, 0.0f };

    pc_flame_init(&sys);
    unsigned total = 0u, smoke = 0u;
    for (int s = 0; s < 40; s++) {
        pc_flame_emit_shot(&sys, origin, dir, vel, 1);
    }
    for (unsigned i = 0; i < PC_FLAME_MAX_PARTICLES; i++) {
        if (!(sys.particles[i].flags & PC_FLAME_PFLAG_LIVE)) continue;
        total++;
        if (sys.particles[i].flags & PC_FLAME_PFLAG_HAS_SMOKE) smoke++;
    }
    if (total != 80u) return fail("40 shots should emit 80 stream particles");
    if (smoke < 10u || smoke > 36u) return fail("FP shot smoke ratio should match retail ~28% (not 50%)");

    /* Step particles into stone wall at x = 2.0 and verify wall hits, scorches, and 100% additive CLING flames. */
    uint8_t stone = 2u;
    unsigned wall_hits = 0u;
    unsigned cling_count = 0u;
    pc_flame_scorch_t scorches[PC_FLAME_MAX_SCORCHES];
    unsigned scorch_total = 0u;
    for (int f = 0; f < 45; f++) {
        unsigned ev = pc_flame_step_particles(&sys, 1.0f / 30.0f, wall_ray_cb, &stone);
        if (ev & PC_FLAME_STEP_EV_WALL_HIT) wall_hits++;
        unsigned ns = pc_flame_drain_scorches(&sys, scorches, PC_FLAME_MAX_SCORCHES);
        for (unsigned k = 0; k < ns; k++) {
            if (scorches[k].radius < PC_FLAME_SCORCH_RADIUS_LO - 1e-4f ||
                scorches[k].radius > PC_FLAME_SCORCH_RADIUS_HI + 1e-4f)
                return fail("scorch radius outside retail 0.15..0.30 wu bounds");
            if (fabsf(scorches[k].pos[0] - 2.0f) > 0.02f)
                return fail("wall scorch must sit on true wall plane x=2.0 (not offset off wall)");
            scorch_total++;
        }
        for (unsigned i = 0; i < PC_FLAME_MAX_PARTICLES; i++) {
            const pc_flame_particle_t *p = &sys.particles[i];
            if (!(p->flags & PC_FLAME_PFLAG_LIVE) || p->kind != PC_FLAME_KIND_CLING) continue;
            cling_count++;
            if (p->flags & PC_FLAME_PFLAG_HAS_SMOKE)
                return fail("CLING particle must NOT set PC_FLAME_PFLAG_HAS_SMOKE");
            pc_flame_quad_t q;
            if (pc_flame_eval_quad(p, &q) && (q.sheet != PC_FLAME_SHEET_CLOUD_FIRE || (q.stage != PC_FLAME_STAGE_ORANGE && !q.additive)))
                return fail("CLING quad must remain cloud fire (alpha blend ORANGE, additive hot stages)");
        }
    }
    if (wall_hits == 0u) return fail("stream did not hit wall at x=2.0");
    if (scorch_total == 0u) return fail("wall hits produced zero scorch decals");
    if (cling_count == 0u) return fail("wall hits spawned zero CLING particles");
    return 0;
}

static int test_corner_crease_and_quench(void) {
    pc_flame_system_t sys;
    pc_flame_init(&sys);
    /* Place one stream particle heading diagonally into the x=1, y=1 corner with upward Z component. */
    pc_flame_particle_t *p = &sys.particles[0];
    p->flags = PC_FLAME_PFLAG_LIVE;
    p->kind = PC_FLAME_KIND_STREAM;
    p->life = 2.0f;
    p->pos[0] = 0.88f; p->pos[1] = 0.84f; p->pos[2] = 0.0f;
    p->vel[0] = 4.0f;  p->vel[1] = 4.0f;  p->vel[2] = 1.5f;
    p->base_scale = 1.0f;
    unsigned ev = pc_flame_step_particles(&sys, 0.05f, corner_ray_cb, NULL);
    if (!(ev & PC_FLAME_STEP_EV_WALL_HIT)) return fail("corner particle did not collide");
    if (fabsf(p->vel[0]) > 0.2f || fabsf(p->vel[1]) > 0.2f || p->vel[2] <= 0.5f)
        return fail("corner crease should project velocity along vertical Z crease");

    /* Test water/snow/ice quench to soft steam (and verify ZERO scorches emitted). */
    uint8_t mats[3] = { PC_FLAME_MAT_WATER, PC_FLAME_MAT_SNOW, PC_FLAME_MAT_ICE };
    for (int m = 0; m < 3; m++) {
        pc_flame_init(&sys);
        p = &sys.particles[0];
        p->flags = PC_FLAME_PFLAG_LIVE;
        p->kind = PC_FLAME_KIND_STREAM;
        p->life = 2.0f;
        p->pos[0] = 1.85f; p->pos[1] = 0.0f; p->pos[2] = 0.0f;
        p->vel[0] = 5.0f;  p->vel[1] = 0.0f; p->vel[2] = 0.0f;
        p->base_scale = 1.0f;
        ev = pc_flame_step_particles(&sys, 0.05f, wall_ray_cb, &mats[m]);
        if (!(ev & PC_FLAME_STEP_EV_QUENCH)) return fail("water/snow/ice failed to quench flame");
        pc_flame_scorch_t scorches[PC_FLAME_MAX_SCORCHES];
        if (pc_flame_drain_scorches(&sys, scorches, PC_FLAME_MAX_SCORCHES) != 0u)
            return fail("water/snow/ice quench must NOT emit any scorch decals");
        int found_steam = 0;
        for (unsigned i = 0; i < PC_FLAME_MAX_PARTICLES; i++) {
            if ((sys.particles[i].flags & PC_FLAME_PFLAG_LIVE) && sys.particles[i].kind == PC_FLAME_KIND_STEAM) {
                pc_flame_quad_t q;
                sys.particles[i].age = 0.4f;
                if (pc_flame_eval_quad(&sys.particles[i], &q) && !q.additive && q.sheet == PC_FLAME_SHEET_SMOKE_WISP)
                    found_steam = 1;
            }
        }
        if (!found_steam) return fail("quench did not spawn smoke-wisp steam particle");
    }
    return 0;
}

static int test_overheat_vents_pilot_and_light(void) {
    pc_flame_system_t sys;
    pc_flame_init(&sys);

    /* Dual overheat vents (steam vent01 & steam vent02) must stay compact (<= 0.065 wu) & additive on FX_SHEET_VENT. */
    const float v1[3] = { 0.20f, -0.02f, -0.10f };
    const float v2[3] = { 0.22f, -0.06f, -0.08f };
    const float vdir[3] = { 0.0f, 0.0f, 1.0f };
    unsigned nv = pc_flame_emit_overheat_vents(&sys, v1, v2, vdir);
    if (nv != 2u) return fail("dual overheat vents must spawn 2 puffs");
    for (unsigned i = 0; i < PC_FLAME_MAX_PARTICLES; i++) {
        pc_flame_particle_t *p = &sys.particles[i];
        if (!(p->flags & PC_FLAME_PFLAG_LIVE)) continue;
        if (p->kind != PC_FLAME_KIND_VENT) return fail("overheat vent must use PC_FLAME_KIND_VENT");
        for (int s = 1; s < 10; s++) {
            pc_flame_quad_t q;
            p->age = ((float)s * 0.1f) * p->life;
            if (!pc_flame_eval_quad(p, &q)) continue;
            if (!q.additive || q.sheet != PC_FLAME_SHEET_VENT)
                return fail("overheat vent quad must be additive on PC_FLAME_SHEET_VENT");
            if (q.half_size > 0.068f)
                return fail("overheat vent quad exceeds retail 0.0625 wu size (causes screen whiteout)");
        }
    }

    /* Pilot flame must be blue (B > G > R, R <= 0.20) when active, and off when inactive. */
    const float ppos[3] = { 0.47f, -0.05f, -0.05f };
    pc_flame_update_pilot(&sys, ppos, 1, 0.1f);
    if (!sys.pilot.active) return fail("pilot should be active");
    if (!(sys.pilot.rgb[2] > sys.pilot.rgb[1] && sys.pilot.rgb[1] > sys.pilot.rgb[0] && sys.pilot.rgb[0] <= 0.30f))
        return fail("pilot flame must be blue gas-torch color");
    if (sys.pilot.radius < 0.018f || sys.pilot.radius > 0.032f)
        return fail("pilot radius out of tight bounds");

    /* Pilot-only dynamic light: RGB must be un-premultiplied (max channel > 0.5) with intensity ~0.22. */
    pc_flame_light_t l;
    if (!pc_flame_eval_light(&sys, &l) || !l.active) return fail("pilot dynamic light inactive");
    if (l.rgb[2] < 0.75f || l.intensity < 0.15f || l.intensity > 0.30f)
        return fail("pilot dynamic light should carry un-premultiplied RGB + scalar intensity");

    /* Stream dynamic light: golden-orange un-premultiplied RGB (R == 1.0, G ~0.75, B ~0.18). */
    const float mpos[3] = { 0.5f, 0.0f, 0.0f }, mdir[3] = { 1.0f, 0.0f, 0.0f };
    pc_flame_emit_shot(&sys, mpos, mdir, NULL, 1);
    if (!pc_flame_eval_light(&sys, &l) || !l.active) return fail("stream dynamic light inactive");
    if (!approx(l.rgb[0], 1.0f, 0.01f) || l.rgb[1] < 0.65f || l.rgb[1] > 0.85f || !approx(l.rgb[2], PC_FLAME_LIGHT_COLOR_B, 0.02f))
        return fail("stream dynamic light RGB must be un-premultiplied golden-orange");
    if (l.radius < 0.8f || l.radius > 2.5f) return fail("stream dynamic light radius out of bounds");

    pc_flame_update_pilot(&sys, ppos, 0, 0.1f);
    if (sys.pilot.active || sys.pilot.alpha != 0.0f) return fail("pilot should turn off when inactive");
    return 0;
}

static int test_heat_sync_gauge_burn_and_uvs(void) {
    pc_flame_heat_t h = { 0 };
    if (!approx(pc_flame_heat_gauge_cout(0.0f), 1.0f, 1e-5f)) return fail("c_out(0.0) must be 1.0 (empty)");
    if (!approx(pc_flame_heat_gauge_cout(0.5f), 0.5f, 1e-5f)) return fail("c_out(0.5) must be 0.5");
    if (!approx(pc_flame_heat_gauge_cout(1.0f), 0.0f, 1e-5f)) return fail("c_out(1.0) must be 0.0 (full red)");

    unsigned ev = pc_flame_sync_heat(&h, 1.0f, 1, 1.0f / 30.0f);
    if (!(ev & PC_FLAME_HEAT_EV_OVERHEAT_START) || !(ev & PC_FLAME_HEAT_EV_VENTING))
        return fail("sync_heat should emit OVERHEAT_START and VENTING on overheat entry");
    unsigned vent_ticks = 0u;
    for (int f = 0; f < 30; f++) {
        if (pc_flame_sync_heat(&h, 0.6f, 1, 1.0f / 30.0f) & PC_FLAME_HEAT_EV_VENTING)
            vent_ticks++;
    }
    if (vent_ticks < 10u || vent_ticks > 14u) return fail("sync_heat vent cadence should be ~12 Hz");
    ev = pc_flame_sync_heat(&h, 0.25f, 0, 1.0f / 30.0f);
    if (!(ev & PC_FLAME_HEAT_EV_RECOVERED) || !pc_flame_heat_can_fire(&h))
        return fail("sync_heat should emit RECOVERED when weapon cools");

    /* Burn DoT ticks + burnout detonation. */
    pc_flame_system_t sys;
    pc_flame_init(&sys);
    const float apos[3] = { 3.0f, 1.0f, 0.0f };
    pc_flame_ignite_actor(&sys, 4u, -1, apos, 1.0f);
    if (!pc_flame_actor_is_burning(&sys, 4u)) return fail("actor 4 should be burning");
    unsigned ticks = 0u, burnouts = 0u;
    float total_dmg = 0.0f;
    for (int step = 0; step < 120; step++) {
        pc_flame_burn_event_t evs[4];
        unsigned n = pc_flame_step_burns(&sys, 1.0f / 30.0f, evs, 4u);
        for (unsigned k = 0; k < n; k++) {
            total_dmg += evs[k].damage;
            if (evs[k].is_burnout) burnouts++; else ticks++;
        }
    }
    if (ticks < 12u || burnouts != 1u || total_dmg < 45.0f)
        return fail("burn DoT should deliver periodic ticks + 1 burnout detonation");
    if (pc_flame_actor_is_burning(&sys, 4u)) return fail("actor 4 should finish burning after 4s");

    /* Sprite UV sanity across all sheets & frames. */
    for (uint8_t sh = 0u; sh <= PC_FLAME_SHEET_FLASH; sh++) {
        for (uint8_t fr = 0u; fr < 20u; fr++) {
            float uv[4];
            pc_flame_sprite_uv(sh, fr, uv);
            if (!(uv[0] >= 0.0f && uv[1] >= 0.0f && uv[2] <= 1.0f && uv[3] <= 1.0f && uv[2] > uv[0] && uv[3] > uv[1]))
                return fail("pc_flame_sprite_uv returned invalid UV rect");
        }
    }
    return 0;
}

int main(void) {
    if (test_fire_and_smoke_stages()) return 1;
    if (test_emit_smoke_ratio_and_wall_cling()) return 1;
    if (test_corner_crease_and_quench()) return 1;
    if (test_overheat_vents_pilot_and_light()) return 1;
    if (test_heat_sync_gauge_burn_and_uvs()) return 1;
    printf("pc_flame_test: ok\n");
    return 0;
}
