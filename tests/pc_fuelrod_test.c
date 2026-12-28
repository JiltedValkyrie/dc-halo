/* Host unit tests for src/pc_fuelrod.c (Halo CE PC Fuel Rod Gun parity).
 * Covers air/water kinematics, OpenCE material responses, speed-scaled direct & AoE damage,
 * impulse/shock curves, additive green FX, 3D shock ring geometry, unscaled dynamic lights,
 * battery/heat/overheat/vent sync, OBJFUNC_BOUNDS_CLIP display gauges, and bot ballistic aim. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "pc_fuelrod.h"

static int g_fails;

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_fails++; \
    } \
} while (0)

#define CHECK_NEAR(a, b, tol) do { \
    float _a = (a), _b = (b), _t = (tol); \
    if (fabsf(_a - _b) > _t) { \
        printf("FAIL %s:%d: %.6f vs %.6f (tol %.6f)\n", __FILE__, __LINE__, _a, _b, _t); \
        g_fails++; \
    } \
} while (0)

typedef struct {
    float plane_z;
    uint16_t material;
    uint8_t hit_water;
    int ray_calls;
    int16_t last_owner;
    int det_calls;
    float det_pos[3];
    float det_speed;
    int32_t det_target;
    int16_t det_owner;
    pc_frg_pool_t *pool;
} plane_ctx_t;

static int plane_ray_cb(void *user, const float a[3], const float b[3], pc_frg_hit_t *hit) {
    plane_ctx_t *ctx = (plane_ctx_t *)user;
    ctx->ray_calls++;
    ctx->last_owner = hit->owner;
    if (a[2] >= ctx->plane_z && b[2] < ctx->plane_z) {
        float dz = a[2] - b[2];
        float f = dz > 1e-6f ? (a[2] - ctx->plane_z) / dz : 0.0f;
        hit->fraction = f;
        hit->pos[0] = a[0] + (b[0] - a[0]) * f;
        hit->pos[1] = a[1] + (b[1] - a[1]) * f;
        hit->pos[2] = ctx->plane_z;
        hit->normal[0] = 0.0f;
        hit->normal[1] = 0.0f;
        hit->normal[2] = 1.0f;
        hit->target_id = 7;
        hit->material = ctx->material;
        hit->hit_water = ctx->hit_water;
        return 1;
    }
    return 0;
}

static void plane_det_cb(void *user, const float pos[3], const float normal[3],
                         int32_t direct_target, int16_t owner, int8_t team) {
    (void)normal;
    (void)team;
    plane_ctx_t *ctx = (plane_ctx_t *)user;
    ctx->det_calls++;
    memcpy(ctx->det_pos, pos, sizeof(ctx->det_pos));
    ctx->det_speed = ctx->pool ? ctx->pool->last_det_speed : 0.0f;
    ctx->det_target = direct_target;
    ctx->det_owner = owner;
}

static void test_air_arc_and_disappear(void) {
    pc_frg_pool_t pool;
    plane_ctx_t ctx;
    const float origin0[3] = { 0.0f, 0.0f, 1.0f };
    const float dir0[3] = { 1.0f, 0.0f, 0.0f };
    int i;

    /* 0 deg shot from z=1.0 hits z=0.0 ground near ~9.40 wu with owner & speed propagated */
    pc_frg_pool_init(&pool, 0x12345678u);
    memset(&ctx, 0, sizeof(ctx));
    ctx.plane_z = 0.0f;
    ctx.pool = &pool;
    CHECK(pc_frg_spawn(&pool, origin0, dir0, 3, 1) == 0);
    for (i = 0; i < 60 && ctx.det_calls == 0; i++) {
        pc_frg_pool_step(&pool, PC_FRG_TICK_DT, plane_ray_cb, plane_det_cb, &ctx);
    }
    CHECK(ctx.det_calls == 1);
    CHECK(ctx.last_owner == 3);
    CHECK(ctx.det_owner == 3);
    CHECK(ctx.det_target == 7);
    CHECK_NEAR(ctx.det_pos[0], 11.75f, 2.75f); /* 1.0 wu drop under 1.1g + decel */
    CHECK(ctx.det_speed < PC_FRG_V0_TICK && ctx.det_speed > PC_FRG_VF_TICK);
    CHECK(pc_frg_live_projs(&pool) == 0u);

    /* 30 deg shot from z=0.0 hits z=0.0 around ~55.8 wu */
    pc_frg_pool_clear(&pool);
    memset(&ctx, 0, sizeof(ctx));
    ctx.plane_z = 0.0f;
    ctx.pool = &pool;
    const float origin30[3] = { 0.0f, 0.0f, 0.05f };
    const float dir30[3] = { 0.8660254f, 0.0f, 0.5f };
    CHECK(pc_frg_spawn(&pool, origin30, dir30, -1, 0) == 0);
    for (i = 0; i < 240 && ctx.det_calls == 0; i++) {
        pc_frg_pool_step(&pool, PC_FRG_TICK_DT, plane_ray_cb, plane_det_cb, &ctx);
    }
    CHECK(ctx.det_calls == 1);
    CHECK(ctx.det_owner == -1);
    CHECK_NEAR(ctx.det_pos[0], 55.8f, 2.0f);

    /* Open-air flight without obstacle: decelerates to vf and disappears cleanly (no blast) */
    pc_frg_pool_clear(&pool);
    memset(&ctx, 0, sizeof(ctx));
    ctx.plane_z = -9999.0f;
    ctx.pool = &pool;
    CHECK(pc_frg_spawn(&pool, origin0, dir0, -1, 0) == 0);
    for (i = 0; i < 320; i++) {
        pc_frg_pool_step(&pool, PC_FRG_TICK_DT, plane_ray_cb, plane_det_cb, &ctx);
    }
    CHECK(ctx.det_calls == 0);
    CHECK(pc_frg_live_projs(&pool) == 0u);
    CHECK(pc_frg_live_blasts(&pool) == 0u);
}

static void test_underwater_kinematics(void) {
    pc_frg_pool_t pool;
    const float origin[3] = { 0.0f, 0.0f, 0.0f };
    const float dir[3] = { 1.0f, 0.0f, 0.0f };
    int ticks = 0;
    float last_x = 0.0f;
    float last_z = 0.0f;

    pc_frg_pool_init(&pool, 0xabcdef01u);
    CHECK(pc_frg_spawn_ex(&pool, origin, dir, -1, 0, 1u) == 0);
    while (pc_frg_live_projs(&pool) > 0u && ticks < 100) {
        last_x = pool.projs[0].pos[0];
        last_z = pool.projs[0].pos[2];
        pc_frg_pool_step(&pool, PC_FRG_TICK_DT, NULL, NULL, NULL);
        ticks++;
    }
    /* Water decel = 12x air decel over 10 wu; disappears cleanly around ~23-26 ticks, ~10 wu */
    CHECK(pc_frg_live_projs(&pool) == 0u);
    CHECK(pc_frg_live_blasts(&pool) == 0u);
    CHECK(ticks >= 20 && ticks <= 30);
    CHECK_NEAR(last_x, 10.0f, 1.2f);
    /* Water gravity is 0.4g (much gentler drop than 1.1g air) */
    CHECK(last_z < 0.0f && last_z > -0.75f);
}

static void test_material_responses(void) {
    /* OpenCE projectiles.c:1603: leaves 90% overpenetrate / 10% detonate; water/shield detonate */
    CHECK(pc_frg_material_response(PC_FRG_MAT_LEAVES, 0.00f) == PC_FRG_RESP_OVERPENETRATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_LEAVES, 0.89f) == PC_FRG_RESP_OVERPENETRATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_LEAVES, 0.90f) == PC_FRG_RESP_DETONATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_LEAVES, 0.99f) == PC_FRG_RESP_DETONATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_WATER, 0.00f) == PC_FRG_RESP_DETONATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_WATER, 0.50f) == PC_FRG_RESP_DETONATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_HUNTER_SHIELD, 0.00f) == PC_FRG_RESP_DETONATE);
    CHECK(pc_frg_material_response(PC_FRG_MAT_HUNTER_SHIELD, 0.99f) == PC_FRG_RESP_DETONATE);
    CHECK(pc_frg_material_response(0u, 0.25f) == PC_FRG_RESP_DETONATE);

    /* Water hit flag forces detonation on surface contact */
    pc_frg_pool_t pool;
    plane_ctx_t ctx;
    const float origin[3] = { 0.0f, 0.0f, 0.2f };
    const float down[3] = { 0.0f, 0.0f, -1.0f };
    pc_frg_pool_init(&pool, 1u);
    memset(&ctx, 0, sizeof(ctx));
    ctx.plane_z = 0.0f;
    ctx.hit_water = 1u;
    ctx.pool = &pool;
    CHECK(pc_frg_spawn(&pool, origin, down, -1, 0) == 0);
    pc_frg_pool_step(&pool, PC_FRG_TICK_DT, plane_ray_cb, plane_det_cb, &ctx);
    CHECK(ctx.det_calls == 1);
    CHECK(pc_frg_live_projs(&pool) == 0u);
}

static void test_damage_impulse_and_shock(void) {
    /* AoE blast damage: r <= 0.5 -> [85, 90], r = 1.25 -> [72.5, 75], r >= 2.0 -> 0 */
    CHECK_NEAR(pc_frg_blast_damage(0.0f, 0.0f), 85.0f, 1e-4f);
    CHECK_NEAR(pc_frg_blast_damage(0.5f, 1.0f), 90.0f, 1e-4f);
    CHECK_NEAR(pc_frg_blast_damage(1.25f, 0.0f), 72.5f, 1e-3f);
    CHECK_NEAR(pc_frg_blast_damage(1.25f, 1.0f), 75.0f, 1e-3f);
    CHECK_NEAR(pc_frg_blast_damage(1.999f, 0.5f), 60.02f, 0.05f);
    CHECK_NEAR(pc_frg_blast_damage(2.0f, 1.0f), 0.0f, 1e-6f);

    /* Direct impact damage: speed-scaled 20..[28, 30] */
    CHECK_NEAR(pc_frg_impact_damage(PC_FRG_V0_TICK, 0.0f), 28.0f, 1e-4f);
    CHECK_NEAR(pc_frg_impact_damage(PC_FRG_V0_TICK, 1.0f), 30.0f, 1e-4f);
    CHECK_NEAR(pc_frg_impact_damage(PC_FRG_VF_TICK, 1.0f), 20.0f, 1e-4f);
    CHECK_NEAR(pc_frg_impact_damage((PC_FRG_V0_TICK + PC_FRG_VF_TICK) * 0.5f, 1.0f), 25.0f, 1e-3f);

    /* Explosion material modifiers */
    CHECK_NEAR(pc_frg_explosion_mat_mod(PC_FRG_MAT_ENGINEER_FF), 0.0f, 1e-6f);
    CHECK_NEAR(pc_frg_explosion_mat_mod(PC_FRG_MAT_HUNTER_SHIELD), 0.0f, 1e-6f);
    CHECK_NEAR(pc_frg_explosion_mat_mod(PC_FRG_MAT_FLOOD_COMBAT), 2.0f, 1e-6f);
    CHECK_NEAR(pc_frg_explosion_mat_mod(PC_FRG_MAT_FLOOD_CARRIER), 4.0f, 1e-6f);
    CHECK_NEAR(pc_frg_explosion_mat_mod(0u), 1.0f, 1e-6f);

    /* Impulse and shock-wave falloff */
    CHECK_NEAR(pc_frg_blast_impulse(0.25f), 4.0f, 1e-4f);
    CHECK_NEAR(pc_frg_blast_impulse(1.25f), 2.0f, 1e-3f);
    CHECK_NEAR(pc_frg_blast_impulse(2.0f), 0.0f, 1e-6f);
    CHECK_NEAR(pc_frg_shock_scale(0.0f), 1.0f, 1e-6f);
    CHECK_NEAR(pc_frg_shock_scale(3.5f), 1.0f, 1e-6f);
    CHECK_NEAR(pc_frg_shock_scale(5.75f), 0.5f, 1e-3f);
    CHECK_NEAR(pc_frg_shock_scale(8.0f), 0.0f, 1e-6f);
}

static void test_fx_ring_and_lights(void) {
    pc_frg_pool_t pool;
    const float pos[3] = { 2.0f, 3.0f, 1.0f };
    const float norm[3] = { 0.0f, 0.0f, 1.0f };
    const float fwd[3] = { 1.0f, 0.0f, 0.0f };
    const float cam[3] = { 0.0f, 0.0f, 1.0f };
    unsigned i;

    pc_frg_pool_init(&pool, 0x7777u);
    pc_frg_detonate_at(&pool, pos, norm);
    CHECK(pc_frg_live_blasts(&pool) == 1u);
    CHECK(pc_frg_live_puffs(&pool) == 10u);

    /* All detonation puffs must be additive neon-green (no opaque grey blotches) */
    for (i = 0u; i < PC_FRG_MAX_PUFFS; i++) {
        if (!pool.puffs[i].active) {
            continue;
        }
        pc_frg_puff_sample_t ps;
        pc_frg_puff_eval(&pool.puffs[i], &ps);
        CHECK(ps.additive == 1u);
        CHECK(ps.rgb[1] >= 0.85f);
        CHECK(ps.rgb[1] > ps.rgb[0] && ps.rgb[1] > ps.rgb[2]);
    }

    /* Retail flare h stealth cannon detonation core flash + dynamic light (no shock ring) */
    pc_frg_blast_sample_t bs;
    pc_frg_pool_step(&pool, 0.05f, NULL, NULL, NULL);
    pc_frg_blast_eval(&pool.blasts[0], &bs);
    CHECK(bs.flash_radius > 0.55f && bs.flash_alpha > 0.0f);
    CHECK(bs.light_intensity > 0.2f && bs.light_radius > 0.0f);

    /* Dynamic light outputs unscaled base RGB + separate intensity (no intensity^2) */
    CHECK(pc_frg_spawn(&pool, cam, fwd, -1, 0) == 0);
    pc_frg_light_t lights[4];
    unsigned nlights = pc_frg_collect_lights(&pool, cam, lights, 4u);
    CHECK(nlights == 2u);
    int saw_blast = 0, saw_rod = 0;
    for (i = 0u; i < nlights; i++) {
        if (lights[i].is_blast) {
            saw_blast = 1;
            CHECK_NEAR(lights[i].rgb[0], PC_FRG_BLAST_LIGHT_R, 1e-4f);
            CHECK_NEAR(lights[i].rgb[1], PC_FRG_BLAST_LIGHT_G, 1e-4f);
            CHECK_NEAR(lights[i].rgb[2], PC_FRG_BLAST_LIGHT_B, 1e-4f);
            CHECK(lights[i].intensity > 0.2f && lights[i].intensity < 1.0f);
        } else {
            saw_rod = 1;
            CHECK_NEAR(lights[i].rgb[0], PC_FRG_ROD_LIGHT_R, 1e-4f);
            CHECK_NEAR(lights[i].rgb[1], PC_FRG_ROD_LIGHT_G, 1e-4f);
            CHECK_NEAR(lights[i].rgb[2], PC_FRG_ROD_LIGHT_B, 1e-4f);
            CHECK_NEAR(lights[i].radius, PC_FRG_ROD_LIGHT_RADIUS, 1e-4f);
            CHECK_NEAR(lights[i].intensity, 1.0f, 1e-4f);
        }
    }
    CHECK(saw_blast && saw_rod);

    /* Compact additive green muzzle flash FX (single core at barrel, no stray side blobs) */
    pc_frg_pool_clear(&pool);
    pc_frg_spawn_muzzle_fx(&pool, pos, fwd);
    CHECK(pc_frg_live_puffs(&pool) == 1u);
    CHECK(pool.puffs[0].kind == PC_FRG_PUFF_MUZZLE);
    CHECK(pool.puffs[0].additive == 1u);
    CHECK_NEAR(pool.puffs[0].size0, PC_FRG_MUZZLE_FLASH_R0, 1e-4f);
    CHECK_NEAR(pool.puffs[0].size1, PC_FRG_MUZZLE_FLASH_R1, 1e-4f);
}

static void test_battery_heat_sync_and_gauges(void) {
    pc_frg_state_t st;
    int shots = 0;
    int overheats = 0;
    int dry = 0;
    int i;

    pc_frg_state_init(&st);
    CHECK(pc_frg_battery_pct(&st) == 100u);
    CHECK(pc_frg_can_fire(&st) == 1);

    /* At retail 2.2 ROF (14 ticks = 0.4667s cooldown) with 0.18/s heat loss, 4 rapid shots
     * reach ~0.92..0.95 heat and the 5th rapid shot triggers overheat (matching OpenCE). */
    for (i = 0; i < 5; i++) {
        unsigned ev = pc_frg_state_step(&st, 0.0f, 1);
        CHECK((ev & PC_FRG_EV_FIRE) != 0u);
        shots++;
        if (ev & PC_FRG_EV_OVERHEAT) {
            overheats++;
        }
        /* Latched trigger: holding trigger across cooldown does not fire again */
        CHECK((pc_frg_state_step(&st, 0.467f, 1) & PC_FRG_EV_FIRE) == 0u);
        /* Release trigger */
        pc_frg_state_step(&st, 0.01f, 0);
    }
    CHECK(shots == 5 && overheats == 1 && st.overheated == 1u);
    CHECK(pc_frg_hud_high_heat(&st) == 1);

    /* Cool down while venting, then exhaust remaining 23 shots (28 total) */
    while (st.overheated) {
        pc_frg_state_step(&st, 0.05f, 0);
    }
    for (i = 0; i < 30; i++) {
        unsigned ev = pc_frg_state_step(&st, 0.0f, 1);
        if (ev & PC_FRG_EV_FIRE) {
            shots++;
        } else if (ev & PC_FRG_EV_DRY) {
            dry++;
            break;
        }
        pc_frg_state_step(&st, 2.0f, 0); /* release + cool well below overheat */
    }
    CHECK(shots == 28);
    CHECK(dry == 1);
    CHECK(pc_frg_battery_pct(&st) == 0u);
    CHECK(pc_frg_hud_low_battery(&st) == 1);

    /* Authoritative weapon_t state sync (rising edge, 12.5 Hz vent, falling edge) */
    pc_frg_state_init(&st);
    unsigned ev1 = pc_frg_state_sync(&st, 1.0f, 0.144f, 1, 0.016f);
    CHECK((ev1 & PC_FRG_EV_OVERHEAT) != 0u);
    CHECK((ev1 & PC_FRG_EV_VENT_PUFF) != 0u);
    unsigned vent_hits = 0u;
    for (i = 0; i < 10; i++) {
        if (pc_frg_state_sync(&st, 0.7f, 0.144f, 1, 0.040f) & PC_FRG_EV_VENT_PUFF) {
            vent_hits++;
        }
    }
    CHECK(vent_hits == 5u);
    unsigned ev_cool = pc_frg_state_sync(&st, 0.25f, 0.144f, 0, 0.016f);
    CHECK((ev_cool & PC_FRG_EV_COOLED) != 0u);

    /* OBJFUNC_BOUNDS_CLIP on [0.1, 1.0] for heat display + [0.0, 1.0] for ammo display */
    CHECK_NEAR(pc_frg_heat_display_val(0.00f), 0.10f, 1e-5f);
    CHECK_NEAR(pc_frg_heat_display_val(0.05f), 0.10f, 1e-5f);
    CHECK_NEAR(pc_frg_heat_display_val(0.50f), 0.50f, 1e-5f);
    CHECK_NEAR(pc_frg_heat_display_val(1.00f), 1.00f, 1e-5f);
    CHECK_NEAR(pc_frg_heat_display_val(1.40f), 1.00f, 1e-5f);
    CHECK_NEAR(pc_frg_ammo_display_val(-0.2f), 0.00f, 1e-5f);
    CHECK_NEAR(pc_frg_ammo_display_val(0.36f), 0.36f, 1e-5f);
    CHECK_NEAR(pc_frg_ammo_display_val(1.20f), 1.00f, 1e-5f);
}

static float sim_min_miss(const float from[3], const float dir[3],
                          const float target0[3], const float tvel[3], int max_ticks) {
    pc_frg_pool_t pool;
    float best = 1e9f;
    int t;

    pc_frg_pool_init(&pool, 42u);
    pc_frg_spawn(&pool, from, dir, 1, 0);
    for (t = 0; t < max_ticks && pc_frg_live_projs(&pool) > 0u; t++) {
        pc_frg_pool_step(&pool, PC_FRG_TICK_DT, NULL, NULL, NULL);
        if (!pool.projs[0].active) {
            break;
        }
        float sec = (float)(t + 1) * PC_FRG_TICK_DT;
        float tx = target0[0] + (tvel ? tvel[0] * sec : 0.0f);
        float ty = target0[1] + (tvel ? tvel[1] * sec : 0.0f);
        float tz = target0[2] + (tvel ? tvel[2] * sec : 0.0f);
        float dx = pool.projs[0].pos[0] - tx;
        float dy = pool.projs[0].pos[1] - ty;
        float dz = pool.projs[0].pos[2] - tz;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d < best) {
            best = d;
        }
    }
    return best;
}

static void test_bot_ballistic_solver(void) {
    const float from[3] = { 0.0f, 0.0f, 1.0f };
    const float targets[4][3] = {
        { 10.0f, 0.0f, 1.0f },
        { 20.0f, 0.0f, 1.0f },
        { 30.0f, 0.0f, 1.0f },
        { 18.0f, 6.0f, 5.0f }
    };
    pc_frg_ai_aim_t aim;
    pc_frg_state_t st;
    int i;

    pc_frg_state_init(&st);
    for (i = 0; i < 4; i++) {
        CHECK(pc_frg_solve_ballistic_aim(from, targets[i], NULL, 1.0f, 0.0f, &aim) == 1);
        CHECK(aim.in_range == 1u && aim.splash_safe == 1u && aim.clamped == 0u);
        CHECK(pc_frg_bot_should_fire(&st, &aim, 1) == 1);
        float miss = sim_min_miss(from, aim.aim_dir, targets[i], NULL, 180);
        CHECK(miss < 0.50f);
    }

    /* Moving lateral target lead */
    const float mov_t[3] = { 18.0f, 0.0f, 1.0f };
    const float mov_v[3] = { 0.0f, 2.5f, 0.0f };
    CHECK(pc_frg_solve_ballistic_aim(from, mov_t, mov_v, 1.0f, 1.0f, &aim) == 1);
    CHECK(aim.aim_dir[1] > 0.05f);
    CHECK(sim_min_miss(from, aim.aim_dir, mov_t, mov_v, 180) < 0.65f);

    /* Close-range splash safety + overheat guard */
    const float close_t[3] = { 3.0f, 0.0f, 1.0f };
    CHECK(pc_frg_solve_ballistic_aim(from, close_t, NULL, 1.0f, 0.0f, &aim) == 1);
    CHECK(aim.splash_safe == 0u && aim.in_range == 0u);
    CHECK(pc_frg_bot_should_fire(&st, &aim, 0) == 0);

    CHECK(pc_frg_solve_ballistic_aim(from, targets[0], NULL, 1.0f, 0.0f, &aim) == 1);
    st.heat = 0.75f;
    CHECK(pc_frg_bot_should_fire(&st, &aim, 1) == 0);
    CHECK(pc_frg_bot_should_fire(&st, &aim, 0) == 1);
}

int main(void) {
    test_air_arc_and_disappear();
    test_underwater_kinematics();
    test_material_responses();
    test_damage_impulse_and_shock();
    test_fx_ring_and_lights();
    test_battery_heat_sync_and_gauges();
    test_bot_ballistic_solver();
    if (g_fails) {
        printf("pc_fuelrod_test: %d FAIL(s)\n", g_fails);
        return 1;
    }
    printf("pc_fuelrod_test: ok\n");
    return 0;
}
