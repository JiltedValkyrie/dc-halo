/* Halo CE Retail PC Fuel Rod Gun projectile, plasma FX, heat/battery state, and bot ballistic
 * aim solver. Uses SH4ZAM vector/scalar ops, KOSMOS Maths ksma_expf, and dce_mem copies.
 * Avoids unsigned-to-float casts (signed int path prevents SH-4 FPSCR.PR mode switches). */
#include "pc_fuelrod.h"

#include <stddef.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_exp.h>
#include "dce_mem.h"

#define PC_FRG_TAU 6.2831853f
#define PC_FRG_VENT_INTERVAL 0.08f
#define PC_FRG_EPS 1.0e-6f
#define PC_FRG_ROLL_RATE 0.24f
#define PC_FRG_DET_FIRE_COUNT 6u
#define PC_FRG_DET_SMOKE_COUNT 4u
#define PC_FRG_LEAVES_SKIP 0.90f
#define PC_FRG_LIGHT_DIST_FLOOR 1.0f
#define PC_FRG_VF_CLAMP_SCALE 0.99f

typedef struct {
    float rgb0[3];
    float rgb1[3];
} pc_frg_palette_t;

/* Per-kind plasma puff color ramps from PC retail cont/pctl/effe tags (rodata).
 * Retail pctl plasma_cannon_explosion uses additive neon-green -> emerald across all 3 stages. */
static const pc_frg_palette_t pc_frg_puff_palette[5] = {
    { { 0.28f, 1.00f, 0.24f }, { 0.00f, 0.55f, 0.14f } }, /* PC_FRG_PUFF_TRAIL */
    { { 0.14f, 1.00f, 0.02f }, { 0.00f, 1.00f, 0.50f } }, /* PC_FRG_PUFF_FIRE */
    { { 0.14f, 1.00f, 0.02f }, { 0.00f, 0.85f, 0.42f } }, /* PC_FRG_PUFF_SMOKE (energy cloud) */
    { { 0.00f, 0.95f, 0.05f }, { 0.00f, 0.45f, 0.04f } }, /* PC_FRG_PUFF_VENT */
    { { 0.16f, 1.00f, 0.14f }, { 0.04f, 0.80f, 0.06f } }  /* PC_FRG_PUFF_MUZZLE */
};

static inline float pc_frg_u2f(unsigned u) {
    return (float)(int)u;
}

static inline unsigned pc_frg_f2u(float f) {
    return (unsigned)(int)f;
}

static float pc_frg_rand01(uint32_t *rng) {
    uint32_t x = *rng ? *rng : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *rng = x;
    return pc_frg_u2f((x >> 9) & 0x7fffffu) * (1.0f / 8388608.0f);
}

static float pc_frg_rand_range(uint32_t *rng, float lo, float hi) {
    return shz_lerpf(lo, hi, pc_frg_rand01(rng));
}

static shz_vec3_t pc_frg_v3(const float p[3]) {
    return shz_vec3_init(p[0], p[1], p[2]);
}

static void pc_frg_store3(float dst[3], shz_vec3_t v) {
    dst[0] = v.x;
    dst[1] = v.y;
    dst[2] = v.z;
}

/* Allocate a puff slot (prefers inactive slots, else overwrites round-robin cursor). */
static pc_frg_puff_t *pc_frg_alloc_puff(pc_frg_pool_t *pool) {
    unsigned i;
    for (i = 0u; i < PC_FRG_MAX_PUFFS; i++) {
        const unsigned idx = (pool->puff_cursor + i) % PC_FRG_MAX_PUFFS;
        if (!pool->puffs[idx].active) {
            pool->puff_cursor = (uint16_t)((idx + 1u) % PC_FRG_MAX_PUFFS);
            return &pool->puffs[idx];
        }
    }
    i = pool->puff_cursor % PC_FRG_MAX_PUFFS;
    pool->puff_cursor = (uint16_t)((i + 1u) % PC_FRG_MAX_PUFFS);
    return &pool->puffs[i];
}

/* Allocate a blast slot (prefers inactive slots, else overwrites oldest cursor). */
static pc_frg_blast_t *pc_frg_alloc_blast(pc_frg_pool_t *pool) {
    unsigned i;
    for (i = 0u; i < PC_FRG_MAX_BLASTS; i++) {
        const unsigned idx = (pool->blast_cursor + i) % PC_FRG_MAX_BLASTS;
        if (!pool->blasts[idx].active) {
            pool->blast_cursor = (uint16_t)((idx + 1u) % PC_FRG_MAX_BLASTS);
            return &pool->blasts[idx];
        }
    }
    i = pool->blast_cursor % PC_FRG_MAX_BLASTS;
    pool->blast_cursor = (uint16_t)((i + 1u) % PC_FRG_MAX_BLASTS);
    return &pool->blasts[i];
}

/* Build an orthonormal tangent pair around unit vector n (SH4ZAM cross/normalize). */
static void pc_frg_basis(shz_vec3_t n, shz_vec3_t *u_out, shz_vec3_t *v_out) {
    shz_vec3_t ref = shz_vec3_init(0.0f, 0.0f, 1.0f);
    if (shz_fabsf(n.z) > 0.9f) {
        ref = shz_vec3_init(1.0f, 0.0f, 0.0f);
    }
    *u_out = shz_vec3_normalize_safe(shz_vec3_cross(ref, n));
    *v_out = shz_vec3_cross(n, *u_out);
}

static void pc_frg_spawn_trail_puff(pc_frg_pool_t *pool, const pc_frg_proj_t *pr) {
    pc_frg_puff_t *pf = pc_frg_alloc_puff(pool);
    const shz_vec3_t pos = pc_frg_v3(pr->pos);
    const shz_vec3_t fwd = pc_frg_v3(pr->dir);
    shz_vec3_t right;
    shz_vec3_t up;
    pc_frg_basis(fwd, &right, &up);

    const float ang = pc_frg_rand_range(&pool->rng, 0.0f, PC_FRG_TAU);
    const shz_sincos_t sc = shz_sincosf(ang);
    const float spread = pc_frg_rand_range(&pool->rng, 0.004f, 0.012f);
    const float back = pc_frg_rand_range(&pool->rng, 0.12f, 0.30f);
    const shz_vec3_t radial = shz_vec3_add(shz_vec3_scale(right, sc.cos),
                                           shz_vec3_scale(up, sc.sin));
    const shz_vec3_t spawn = shz_vec3_sub(pos, shz_vec3_scale(fwd, 0.05f));
    const shz_vec3_t vel = shz_vec3_add(shz_vec3_scale(radial, spread * 2.0f),
                                        shz_vec3_scale(fwd, -back));

    dce_memset(pf, 0, sizeof(*pf));
    pc_frg_store3(pf->pos, spawn);
    pc_frg_store3(pf->vel, vel);
    pf->life = pc_frg_rand_range(&pool->rng, 0.18f, 0.30f);
    pf->size0 = pc_frg_rand_range(&pool->rng, 0.042f, 0.060f);
    pf->size1 = pf->size0 * 1.45f;
    pf->alpha = 0.44f;
    pf->rot = pc_frg_rand_range(&pool->rng, 0.0f, PC_FRG_TAU);
    pf->spin = pc_frg_rand_range(&pool->rng, -1.8f, 1.8f);
    pf->lift = 0.20f;
    pf->drag = 2.6f;
    pf->kind = PC_FRG_PUFF_TRAIL;
    pf->additive = 1u;
    pf->active = 1u;
}

static void pc_frg_push_trail(pc_frg_proj_t *pr, uint32_t tick) {
    unsigned k;
    for (k = PC_FRG_TRAIL_POINTS - 1u; k > 0u; k--) {
        dce_memcpy(pr->trail[k], pr->trail[k - 1u], sizeof(pr->trail[0]));
    }
    dce_memcpy(pr->trail[0], pr->pos, sizeof(pr->trail[0]));
    if (pr->trail_count < PC_FRG_TRAIL_POINTS) {
        pr->trail_count++;
    }
    pr->last_trail_tick = tick;
}

/* ---- Pool lifecycle ---- */

void pc_frg_pool_init(pc_frg_pool_t *pool, uint32_t seed) {
    if (!pool) {
        return;
    }
    dce_memset(pool, 0, sizeof(*pool));
    pool->gravity_scale = 1.0f;
    pool->last_det_speed = PC_FRG_V0_TICK;
    pool->rng = seed ? seed : 0x51f2a71du;
}

void pc_frg_pool_clear(pc_frg_pool_t *pool) {
    if (!pool) {
        return;
    }
    const float grav = pool->gravity_scale;
    const uint32_t rng = pool->rng;
    dce_memset(pool, 0, sizeof(*pool));
    pool->gravity_scale = grav > 0.0f ? grav : 1.0f;
    pool->last_det_speed = PC_FRG_V0_TICK;
    pool->rng = rng ? rng : 0x51f2a71du;
}

void pc_frg_pool_set_gravity(pc_frg_pool_t *pool, float gravity_scale) {
    if (!pool) {
        return;
    }
    pool->gravity_scale = gravity_scale > 0.0f ? gravity_scale : 1.0f;
}

float pc_frg_next_rand01(pc_frg_pool_t *pool) {
    if (!pool) {
        return 0.5f;
    }
    return pc_frg_rand01(&pool->rng);
}

/* ---- Spawning ---- */

int pc_frg_spawn_ex(pc_frg_pool_t *pool, const float origin[3], const float dir[3],
                    int16_t owner, int8_t team, uint8_t underwater) {
    if (!pool || !origin || !dir) {
        return -1;
    }
    const shz_vec3_t n = shz_vec3_normalize_safe(pc_frg_v3(dir));
    if (shz_vec3_magnitude_sqr(n) < 0.25f) {
        return -1;
    }

    int slot = -1;
    unsigned oldest_age = 0u;
    int oldest_slot = 0;
    unsigned i;
    for (i = 0u; i < PC_FRG_MAX_PROJS; i++) {
        if (!pool->projs[i].active) {
            slot = (int)i;
            break;
        }
        if (pool->projs[i].age_ticks >= oldest_age) {
            oldest_age = pool->projs[i].age_ticks;
            oldest_slot = (int)i;
        }
    }
    if (slot < 0) {
        slot = oldest_slot;
    }

    pc_frg_proj_t *pr = &pool->projs[slot];
    dce_memset(pr, 0, sizeof(*pr));
    dce_memcpy(pr->pos, origin, sizeof(pr->pos));
    pc_frg_store3(pr->dir, n);
    pc_frg_store3(pr->vel, shz_vec3_scale(n, PC_FRG_V0_TICK));
    pr->speed = PC_FRG_V0_TICK;
    pr->spawn_tick = pool->tick;
    pr->last_trail_tick = pool->tick;
    pr->last_puff_tick = pool->tick;
    pr->owner = owner;
    pr->team = team;
    pr->underwater = underwater ? 1u : 0u;
    pr->active = 1u;

    for (i = 0u; i < PC_FRG_TRAIL_POINTS; i++) {
        dce_memcpy(pr->trail[i], origin, sizeof(pr->trail[0]));
    }
    pr->trail_count = 1u;
    return slot;
}

int pc_frg_spawn(pc_frg_pool_t *pool, const float origin[3], const float dir[3],
                 int16_t owner, int8_t team) {
    return pc_frg_spawn_ex(pool, origin, dir, owner, team, 0u);
}

void pc_frg_detonate_at(pc_frg_pool_t *pool, const float pos[3], const float normal[3]) {
    if (!pool || !pos) {
        return;
    }
    shz_vec3_t n = shz_vec3_init(0.0f, 0.0f, 1.0f);
    if (normal) {
        const shz_vec3_t cand = shz_vec3_normalize_safe(pc_frg_v3(normal));
        if (shz_vec3_magnitude_sqr(cand) > 0.25f) {
            n = cand;
        }
    }

    pc_frg_blast_t *bl = pc_frg_alloc_blast(pool);
    dce_memset(bl, 0, sizeof(*bl));
    dce_memcpy(bl->pos, pos, sizeof(bl->pos));
    pc_frg_store3(bl->normal, n);
    bl->flash_life = PC_FRG_BLAST_FLASH_LIFE;
    bl->light_life = PC_FRG_BLAST_LIGHT_LIFE;
    /* flare h stealth cannon: crisp rising neon-green detonation core flash (no shock ring) */
    bl->core_r0 = 0.55f;
    bl->core_r1 = 1.35f;
    bl->light_radius = PC_FRG_BLAST_LIGHT_RADIUS;
    bl->active = 1u;

    shz_vec3_t right;
    shz_vec3_t up;
    pc_frg_basis(n, &right, &up);
    const shz_vec3_t origin = pc_frg_v3(pos);

    /* pctl plasma_cannon_explosion: additive neon-green fire burst lifted cleanly off surface */
    unsigned i;
    for (i = 0u; i < PC_FRG_DET_FIRE_COUNT; i++) {
        pc_frg_puff_t *pf = pc_frg_alloc_puff(pool);
        const float az = pc_frg_u2f(i) * (PC_FRG_TAU / pc_frg_u2f(PC_FRG_DET_FIRE_COUNT))
                         + pc_frg_rand_range(&pool->rng, -0.35f, 0.35f);
        const shz_sincos_t sc = shz_sincosf(az);
        const float elev = pc_frg_rand_range(&pool->rng, 0.45f, 1.00f);
        const float spd = pc_frg_rand_range(&pool->rng, 1.2f, 2.6f);
        const float s0 = pc_frg_rand_range(&pool->rng, 0.22f, 0.34f);
        const shz_vec3_t tang = shz_vec3_add(shz_vec3_scale(right, sc.cos),
                                             shz_vec3_scale(up, sc.sin));
        const float rad_k = pc_frg_rand_range(&pool->rng, 0.12f, 0.65f);
        const shz_vec3_t vel = shz_vec3_add(shz_vec3_scale(tang, spd * rad_k),
                                            shz_vec3_scale(n, spd * elev));
        const shz_vec3_t p0 = shz_vec3_add(origin, shz_vec3_scale(n, s0 * 0.90f));

        dce_memset(pf, 0, sizeof(*pf));
        pc_frg_store3(pf->pos, p0);
        pc_frg_store3(pf->vel, vel);
        pf->life = pc_frg_rand_range(&pool->rng, 0.40f, 0.72f);
        pf->size0 = s0;
        pf->size1 = pc_frg_rand_range(&pool->rng, 0.65f, 0.95f);
        pf->alpha = 0.82f;
        pf->rot = pc_frg_rand_range(&pool->rng, 0.0f, PC_FRG_TAU);
        pf->spin = pc_frg_rand_range(&pool->rng, 3.49f, 6.98f);
        pf->lift = 0.85f;
        pf->drag = 3.2f;
        pf->kind = PC_FRG_PUFF_FIRE;
        pf->additive = 1u;
        pf->active = 1u;
    }

    /* Retail pctl c energy smoke stage: additive neon-green -> emerald wisps (no grey blobs) */
    for (i = 0u; i < PC_FRG_DET_SMOKE_COUNT; i++) {
        pc_frg_puff_t *pf = pc_frg_alloc_puff(pool);
        const float az = pc_frg_u2f(i) * (PC_FRG_TAU / pc_frg_u2f(PC_FRG_DET_SMOKE_COUNT))
                         + pc_frg_rand_range(&pool->rng, -0.45f, 0.45f);
        const shz_sincos_t sc = shz_sincosf(az);
        const float spd = pc_frg_rand_range(&pool->rng, 0.50f, 1.15f);
        const float s0 = pc_frg_rand_range(&pool->rng, 0.30f, 0.46f);
        const shz_vec3_t tang = shz_vec3_add(shz_vec3_scale(right, sc.cos),
                                             shz_vec3_scale(up, sc.sin));
        const float rad_k = pc_frg_rand_range(&pool->rng, 0.15f, 0.70f);
        const shz_vec3_t vel = shz_vec3_add(shz_vec3_scale(tang, spd * rad_k),
                                            shz_vec3_scale(n, spd * 1.10f));

        dce_memset(pf, 0, sizeof(*pf));
        pc_frg_store3(pf->pos, shz_vec3_add(origin, shz_vec3_scale(n, s0 * 0.95f)));
        pc_frg_store3(pf->vel, vel);
        pf->life = pc_frg_rand_range(&pool->rng, 0.80f, 1.30f);
        pf->size0 = s0;
        pf->size1 = pc_frg_rand_range(&pool->rng, 0.80f, 1.15f);
        pf->alpha = 0.55f;
        pf->rot = pc_frg_rand_range(&pool->rng, 0.0f, PC_FRG_TAU);
        pf->spin = pc_frg_rand_range(&pool->rng, 1.75f, 3.49f);
        pf->lift = 0.95f;
        pf->drag = 2.4f;
        pf->kind = PC_FRG_PUFF_SMOKE;
        pf->additive = 1u;
        pf->active = 1u;
    }
}

void pc_frg_spawn_vent_puff(pc_frg_pool_t *pool, const float pos[3], const float dir[3]) {
    if (!pool || !pos || !dir) {
        return;
    }
    pc_frg_puff_t *pf = pc_frg_alloc_puff(pool);
    const shz_vec3_t d = shz_vec3_normalize_safe(pc_frg_v3(dir));
    const float spd = pc_frg_rand_range(&pool->rng, 0.05f, 0.10f);

    dce_memset(pf, 0, sizeof(*pf));
    dce_memcpy(pf->pos, pos, sizeof(pf->pos));
    pc_frg_store3(pf->vel, shz_vec3_scale(d, spd));
    pf->life = 0.36f;
    pf->size0 = 0.016f;
    pf->size1 = 0.030f;
    pf->alpha = 0.36f;
    pf->rot = pc_frg_rand_range(&pool->rng, 0.0f, PC_FRG_TAU);
    pf->spin = pc_frg_rand_range(&pool->rng, -1.5f, 1.5f);
    pf->lift = 0.28f;
    pf->drag = 3.2f;
    pf->kind = PC_FRG_PUFF_VENT;
    pf->additive = 1u;
    pf->active = 1u;
}

/* Retail plasma_cannon_fire effe: single compact green charge core at muzzle (no stray side blobs). */
void pc_frg_spawn_muzzle_fx(pc_frg_pool_t *pool, const float pos[3], const float dir[3]) {
    if (!pool || !pos || !dir) {
        return;
    }
    const shz_vec3_t origin = pc_frg_v3(pos);
    const shz_vec3_t fwd = shz_vec3_normalize_safe(pc_frg_v3(dir));

    pc_frg_puff_t *core = pc_frg_alloc_puff(pool);
    dce_memset(core, 0, sizeof(*core));
    pc_frg_store3(core->pos, origin);
    pc_frg_store3(core->vel, shz_vec3_scale(fwd, 0.15f));
    core->life = 0.075f;
    core->size0 = PC_FRG_MUZZLE_FLASH_R0;
    core->size1 = PC_FRG_MUZZLE_FLASH_R1;
    core->alpha = 0.68f;
    core->rot = pc_frg_rand_range(&pool->rng, 0.0f, PC_FRG_TAU);
    core->spin = pc_frg_rand_range(&pool->rng, -2.5f, 2.5f);
    core->lift = 0.0f;
    core->drag = 4.0f;
    core->kind = PC_FRG_PUFF_MUZZLE;
    core->additive = 1u;
    core->active = 1u;
}

/* OpenCE items/projectiles.c:1603 material response resolution for plasma_cannon.proj:
 * leaves (29) has potential_skip_fraction=0.90 (90% overpenetrate, 10% detonate).
 * water (28) and hunter shield (32) have potential_response=detonate(1) with skip=0 and zero
 * angle/velocity bounds, so retail PC and OpenCE unconditionally detonate on both. */
unsigned pc_frg_material_response(uint16_t material, float rand01) {
    if (material == PC_FRG_MAT_LEAVES && rand01 < PC_FRG_LEAVES_SKIP) {
        return PC_FRG_RESP_OVERPENETRATE;
    }
    return PC_FRG_RESP_DETONATE;
}

/* ---- Projectile & FX simulation ---- */

/* Advance one fuel rod by `ticks` (1.0 at 30 Hz), matching OpenCE items/projectiles.c. */
static void pc_frg_step_proj(pc_frg_pool_t *pool, pc_frg_proj_t *pr, float ticks,
                             pc_frg_ray_fn ray_fn, pc_frg_detonate_cb_fn det_cb, void *user) {
    shz_vec3_t v = pc_frg_v3(pr->vel);
    const float speed = shz_vec3_magnitude(v);
    const float decel_rate = pr->underwater ? PC_FRG_WATER_DECEL_TICK2 : PC_FRG_DECEL_TICK2;
    shz_vec3_t new_v = v;
    shz_vec3_t avg_v = v;
    float final_speed = speed;

    /* OpenCE projectiles.c:830-867: decelerate v0 -> vf; once <= vf with max_range=0 and
     * timer=0, projectile disappears cleanly instead of detonating in mid-air. */
    if (speed > PC_FRG_VF_TICK && speed > PC_FRG_EPS) {
        final_speed = speed - decel_rate * ticks;
        if (final_speed <= PC_FRG_VF_TICK) {
            const float denom = decel_rate * ticks;
            const float frac = denom > PC_FRG_EPS ? shz_divf(speed - PC_FRG_VF_TICK, denom) : 1.0f;
            final_speed = PC_FRG_VF_TICK * PC_FRG_VF_CLAMP_SCALE;
            new_v = shz_vec3_scale(v, shz_divf(final_speed, speed));
            avg_v = shz_vec3_add(shz_vec3_scale(shz_vec3_add(new_v, v), frac * 0.5f),
                                 shz_vec3_scale(new_v, 1.0f - frac));
        } else {
            new_v = shz_vec3_scale(v, shz_divf(final_speed, speed));
            avg_v = shz_vec3_scale(shz_vec3_add(new_v, v), 0.5f);
        }
    } else if (pr->age_ticks > 0u) {
        pr->active = 0u;
        return;
    }

    const float grav_base = pr->underwater ? PC_FRG_WATER_GRAV_TICK2 : PC_FRG_GRAV_TICK2;
    const float grav = grav_base * pool->gravity_scale;
    new_v.z -= grav * ticks;
    avg_v.z -= grav * ticks * 0.5f;

    const shz_vec3_t from = pc_frg_v3(pr->pos);
    const shz_vec3_t to = shz_vec3_add(from, shz_vec3_scale(avg_v, ticks));
    float to_arr[3];
    pc_frg_store3(to_arr, to);

    if (ray_fn) {
        pc_frg_hit_t hit;
        dce_memset(&hit, 0, sizeof(hit));
        hit.target_id = -1;
        hit.owner = pr->owner;
        if (ray_fn(user, pr->pos, to_arr, &hit)) {
            const float f = shz_saturatef(hit.fraction);
            const shz_vec3_t hit_pos = shz_vec3_lerp(from, to, f);
            float hpos[3];
            pc_frg_store3(hpos, hit_pos);

            const uint16_t mat = hit.hit_water ? (uint16_t)PC_FRG_MAT_WATER : hit.material;
            const unsigned resp = pc_frg_material_response(mat, pc_frg_rand01(&pool->rng));
            if (resp == PC_FRG_RESP_OVERPENETRATE) {
                /* Overpenetrate leaves (90% chance per retail tag) */
            } else if (resp == PC_FRG_RESP_REFLECT) {
                const shz_vec3_t n = shz_vec3_normalize_safe(pc_frg_v3(hit.normal));
                const float vn = shz_vec3_dot(new_v, n);
                new_v = shz_vec3_sub(new_v, shz_vec3_scale(n, 2.0f * vn));
                pc_frg_store3(pr->pos, shz_vec3_add(hit_pos, shz_vec3_scale(n, 0.02f)));
                pc_frg_store3(pr->vel, new_v);
                pr->speed = shz_vec3_magnitude(new_v);
                if (pr->speed > PC_FRG_EPS) {
                    pc_frg_store3(pr->dir, shz_vec3_scale(new_v, shz_invf(pr->speed)));
                }
                pc_frg_push_trail(pr, pool->tick);
                return;
            } else {
                pool->last_det_speed = speed;
                pr->active = 0u;
                pc_frg_detonate_at(pool, hpos, hit.normal);
                if (det_cb) {
                    det_cb(user, hpos, hit.normal, hit.target_id, pr->owner, pr->team);
                }
                return;
            }
        }
    }

    pr->odometer += shz_vec3_magnitude(shz_vec3_sub(to, from));
    pc_frg_store3(pr->pos, to);
    pc_frg_store3(pr->vel, new_v);
    pr->speed = shz_vec3_magnitude(new_v);
    if (pr->speed > PC_FRG_EPS) {
        /* proj flag bit 0: oriented along velocity */
        pc_frg_store3(pr->dir, shz_vec3_scale(new_v, shz_invf(pr->speed)));
    }
    pr->roll += PC_FRG_ROLL_RATE * ticks;
    if (pr->roll > PC_FRG_TAU) {
        pr->roll -= PC_FRG_TAU;
    }

    if ((uint32_t)(pool->tick - pr->last_trail_tick) >= PC_FRG_TRAIL_STEP_TICKS) {
        pc_frg_push_trail(pr, pool->tick);
    }
    if (pr->odometer >= 0.75f && (uint32_t)(pool->tick - pr->last_puff_tick) >= PC_FRG_PUFF_STEP_TICKS) {
        pr->last_puff_tick = pool->tick;
        pc_frg_spawn_trail_puff(pool, pr);
    }

    pr->age_ticks++;
    const float max_dist = pr->underwater ? PC_FRG_WATER_RANGE_HI : PC_FRG_AIR_RANGE_HI;
    if (pr->age_ticks >= PC_FRG_MAX_LIFE_TICKS || pr->odometer >= max_dist) {
        pr->active = 0u;
    }
}

void pc_frg_pool_step(pc_frg_pool_t *pool, float dt, pc_frg_ray_fn ray_fn,
                      pc_frg_detonate_cb_fn det_cb, void *user) {
    if (!pool || dt <= 0.0f) {
        return;
    }
    const float clamped_dt = shz_fminf(dt, 0.10f);
    const float ticks = clamped_dt * PC_FRG_TICKS_PER_SEC;
    unsigned i;

    pool->tick++;

    for (i = 0u; i < PC_FRG_MAX_PROJS; i++) {
        if (pool->projs[i].active) {
            pc_frg_step_proj(pool, &pool->projs[i], ticks, ray_fn, det_cb, user);
        }
    }

    for (i = 0u; i < PC_FRG_MAX_PUFFS; i++) {
        pc_frg_puff_t *pf = &pool->puffs[i];
        if (!pf->active) {
            continue;
        }
        pf->age += clamped_dt;
        if (pf->age >= pf->life) {
            pf->active = 0u;
            continue;
        }
        const float damp = ksma_expf(-pf->drag * clamped_dt);
        shz_vec3_t vel = shz_vec3_scale(pc_frg_v3(pf->vel), damp);
        vel.z = shz_fmaf(pf->lift, clamped_dt, vel.z);
        const shz_vec3_t pos = shz_vec3_add(pc_frg_v3(pf->pos), shz_vec3_scale(vel, clamped_dt));
        pc_frg_store3(pf->vel, vel);
        pc_frg_store3(pf->pos, pos);
        pf->rot = shz_fmaf(pf->spin, clamped_dt, pf->rot);
    }

    for (i = 0u; i < PC_FRG_MAX_BLASTS; i++) {
        pc_frg_blast_t *bl = &pool->blasts[i];
        if (!bl->active) {
            continue;
        }
        bl->age += clamped_dt;
        if (bl->age >= bl->light_life && bl->age >= bl->flash_life) {
            bl->active = 0u;
        }
    }
}

/* ---- Render, lighting, and damage evaluation ---- */

void pc_frg_puff_eval(const pc_frg_puff_t *puff, pc_frg_puff_sample_t *out) {
    if (!puff || !out) {
        return;
    }
    const float inv_life = puff->life > PC_FRG_EPS ? shz_invf_fsrra(puff->life) : 1.0f;
    const float t = shz_saturatef(puff->age * inv_life);
    const float fade = 1.0f - t;
    const unsigned pal_idx = puff->kind < 5u ? puff->kind : 0u;
    const pc_frg_palette_t *pal = &pc_frg_puff_palette[pal_idx];
    out->size = shz_lerpf(puff->size0, puff->size1, t);
    out->alpha = puff->alpha * fade * fade;
    out->rgb[0] = shz_lerpf(pal->rgb0[0], pal->rgb1[0], t);
    out->rgb[1] = shz_lerpf(pal->rgb0[1], pal->rgb1[1], t);
    out->rgb[2] = shz_lerpf(pal->rgb0[2], pal->rgb1[2], t);
    out->rot = puff->rot;
    out->additive = puff->additive;
    out->kind = puff->kind;
}

void pc_frg_blast_eval(const pc_frg_blast_t *blast, pc_frg_blast_sample_t *out) {
    if (!blast || !out) {
        return;
    }
    dce_memset(out, 0, sizeof(*out));
    if (!blast->active) {
        return;
    }
    if (blast->age < blast->flash_life && blast->flash_life > PC_FRG_EPS) {
        const float tf = shz_saturatef(shz_divf(blast->age, blast->flash_life));
        const float ease = 1.0f - (1.0f - tf) * (1.0f - tf);
        out->flash_radius = shz_lerpf(blast->core_r0, blast->core_r1, ease);
        out->flash_alpha = 1.0f - tf;
    }
    if (blast->age < blast->light_life && blast->light_life > PC_FRG_EPS) {
        const float tl = shz_saturatef(shz_divf(blast->age, blast->light_life));
        /* Smooth bright-green flash decay using KOSMOS Maths ksma_expf */
        out->light_intensity = shz_saturatef(ksma_expf(-3.4f * tl) * (1.0f - tl));
        out->light_radius = shz_lerpf(blast->light_radius, blast->light_radius * 0.45f, tl);
    }
}

static void pc_frg_insert_light(pc_frg_light_t *out, float *scores, unsigned *count,
                                unsigned max_lights, const pc_frg_light_t *cand, float score) {
    unsigned pos = *count;
    if (pos < max_lights) {
        (*count)++;
    } else if (score <= scores[max_lights - 1u]) {
        return;
    } else {
        pos = max_lights - 1u;
    }
    while (pos > 0u && score > scores[pos - 1u]) {
        out[pos] = out[pos - 1u];
        scores[pos] = scores[pos - 1u];
        pos--;
    }
    out[pos] = *cand;
    scores[pos] = score;
}

/* Collect highest-priority green point lights (unscaled base rgb + separate intensity). */
unsigned pc_frg_collect_lights(const pc_frg_pool_t *pool, const float cam_pos[3],
                               pc_frg_light_t *out, unsigned max_lights) {
    if (!pool || !out || max_lights == 0u) {
        return 0u;
    }
    const unsigned cap = max_lights < PC_FRG_MAX_LIGHTS ? max_lights : PC_FRG_MAX_LIGHTS;
    float scores[PC_FRG_MAX_LIGHTS];
    unsigned count = 0u;
    const shz_vec3_t cam = cam_pos ? pc_frg_v3(cam_pos) : shz_vec3_init(0.0f, 0.0f, 0.0f);
    unsigned i;

    /* Active neon-green plasma detonations first (highest luminance priority) */
    for (i = 0u; i < PC_FRG_MAX_BLASTS; i++) {
        const pc_frg_blast_t *bl = &pool->blasts[i];
        if (!bl->active) {
            continue;
        }
        pc_frg_blast_sample_t s;
        pc_frg_blast_eval(bl, &s);
        if (s.light_intensity < 0.02f) {
            continue;
        }
        pc_frg_light_t l;
        dce_memcpy(l.pos, bl->pos, sizeof(l.pos));
        l.rgb[0] = PC_FRG_BLAST_LIGHT_R;
        l.rgb[1] = PC_FRG_BLAST_LIGHT_G;
        l.rgb[2] = PC_FRG_BLAST_LIGHT_B;
        l.radius = s.light_radius;
        l.intensity = s.light_intensity;
        l.is_blast = 1u;
        l.pad[0] = 0u;
        l.pad[1] = 0u;
        l.pad[2] = 0u;
        const float d2 = shz_vec3_distance_sqr(pc_frg_v3(bl->pos), cam) + PC_FRG_LIGHT_DIST_FLOOR;
        const float score = shz_divf(s.light_intensity * s.light_radius * 2.0f, d2);
        pc_frg_insert_light(out, scores, &count, cap, &l, score);
    }

    /* Active flying fuel rods (ligh weapons\plasma_cannon\plasma_cannon_exhaust, r=1.0 wu) */
    for (i = 0u; i < PC_FRG_MAX_PROJS; i++) {
        const pc_frg_proj_t *pr = &pool->projs[i];
        if (!pr->active) {
            continue;
        }
        pc_frg_light_t l;
        dce_memcpy(l.pos, pr->pos, sizeof(l.pos));
        l.rgb[0] = PC_FRG_ROD_LIGHT_R;
        l.rgb[1] = PC_FRG_ROD_LIGHT_G;
        l.rgb[2] = PC_FRG_ROD_LIGHT_B;
        l.radius = PC_FRG_ROD_LIGHT_RADIUS;
        l.intensity = 1.0f;
        l.is_blast = 0u;
        l.pad[0] = 0u;
        l.pad[1] = 0u;
        l.pad[2] = 0u;
        const float d2 = shz_vec3_distance_sqr(pc_frg_v3(pr->pos), cam) + PC_FRG_LIGHT_DIST_FLOOR;
        const float score = shz_divf(PC_FRG_ROD_LIGHT_RADIUS, d2);
        pc_frg_insert_light(out, scores, &count, cap, &l, score);
    }

    return count;
}

float pc_frg_blast_damage(float dist_wu, float rand01) {
    if (dist_wu >= PC_FRG_BLAST_CUTOFF_WU) {
        return 0.0f;
    }
    const float upper = shz_lerpf(PC_FRG_BLAST_DMG_LO, PC_FRG_BLAST_DMG_HI,
                                  shz_saturatef(rand01));
    if (dist_wu <= PC_FRG_BLAST_FALLOFF_WU) {
        return upper;
    }
    const float span = PC_FRG_BLAST_CUTOFF_WU - PC_FRG_BLAST_FALLOFF_WU;
    const float t = shz_saturatef(shz_divf(dist_wu - PC_FRG_BLAST_FALLOFF_WU, span));
    return shz_lerpf(upper, PC_FRG_BLAST_DMG_MIN, t);
}

/* OpenCE projectiles.c:1543 + damage.c:1486 direct impact damage scaled by impact speed. */
float pc_frg_impact_damage(float speed_tick, float rand01) {
    const float span = PC_FRG_V0_TICK - PC_FRG_VF_TICK;
    const float scale = shz_saturatef(shz_divf(speed_tick - PC_FRG_VF_TICK, span));
    const float upper = shz_lerpf(PC_FRG_IMPACT_DMG_LO, PC_FRG_IMPACT_DMG_HI,
                                  shz_saturatef(rand01));
    return shz_lerpf(PC_FRG_IMPACT_DMG_MIN, upper, scale);
}

/* Retail plasma_cannon_explosion.jpt! material modifiers (all others 1.0f). */
float pc_frg_explosion_mat_mod(uint16_t material) {
    switch (material) {
    case PC_FRG_MAT_ENGINEER_FF:
    case PC_FRG_MAT_HUNTER_SHIELD:
        return 0.0f;
    case PC_FRG_MAT_FLOOD_COMBAT:
        return 2.0f;
    case PC_FRG_MAT_FLOOD_CARRIER:
        return 4.0f;
    default:
        return 1.0f;
    }
}

float pc_frg_blast_impulse(float dist_wu) {
    if (dist_wu >= PC_FRG_BLAST_CUTOFF_WU) {
        return 0.0f;
    }
    if (dist_wu <= PC_FRG_BLAST_FALLOFF_WU) {
        return PC_FRG_BLAST_ACCEL;
    }
    const float span = PC_FRG_BLAST_CUTOFF_WU - PC_FRG_BLAST_FALLOFF_WU;
    const float t = shz_saturatef(shz_divf(dist_wu - PC_FRG_BLAST_FALLOFF_WU, span));
    return PC_FRG_BLAST_ACCEL * (1.0f - t);
}

float pc_frg_shock_scale(float dist_wu) {
    if (dist_wu >= PC_FRG_SHOCK_RADIUS_HI) {
        return 0.0f;
    }
    if (dist_wu <= PC_FRG_SHOCK_RADIUS_LO) {
        return 1.0f;
    }
    const float span = PC_FRG_SHOCK_RADIUS_HI - PC_FRG_SHOCK_RADIUS_LO;
    return shz_saturatef(1.0f - shz_divf(dist_wu - PC_FRG_SHOCK_RADIUS_LO, span));
}

unsigned pc_frg_live_projs(const pc_frg_pool_t *pool) {
    unsigned n = 0u;
    unsigned i;
    if (!pool) {
        return 0u;
    }
    for (i = 0u; i < PC_FRG_MAX_PROJS; i++) {
        n += pool->projs[i].active ? 1u : 0u;
    }
    return n;
}

unsigned pc_frg_live_puffs(const pc_frg_pool_t *pool) {
    unsigned n = 0u;
    unsigned i;
    if (!pool) {
        return 0u;
    }
    for (i = 0u; i < PC_FRG_MAX_PUFFS; i++) {
        n += pool->puffs[i].active ? 1u : 0u;
    }
    return n;
}

unsigned pc_frg_live_blasts(const pc_frg_pool_t *pool) {
    unsigned n = 0u;
    unsigned i;
    if (!pool) {
        return 0u;
    }
    for (i = 0u; i < PC_FRG_MAX_BLASTS; i++) {
        n += pool->blasts[i].active ? 1u : 0u;
    }
    return n;
}

/* ---- Battery / heat / overheat state helpers ---- */

void pc_frg_state_init(pc_frg_state_t *st) {
    if (!st) {
        return;
    }
    dce_memset(st, 0, sizeof(*st));
}

int pc_frg_can_fire(const pc_frg_state_t *st) {
    if (!st) {
        return 0;
    }
    if (st->overheated || st->age >= 1.0f || st->cooldown > 0.0f) {
        return 0;
    }
    return 1;
}

unsigned pc_frg_state_step(pc_frg_state_t *st, float dt, int trigger_held) {
    unsigned ev = PC_FRG_EV_NONE;
    if (!st || dt < 0.0f) {
        return ev;
    }

    if (st->cooldown > 0.0f) {
        st->cooldown -= dt;
        if (st->cooldown < PC_FRG_EPS) {
            st->cooldown = 0.0f;
        }
    }

    /* OpenCE weapons.c:3142 heat loss per second (0.18/s), recover when < 0.30 */
    if (st->heat > 0.0f) {
        st->heat = shz_fmaxf(shz_fmaf(-PC_FRG_HEAT_LOSS_PER_SEC, dt, st->heat), 0.0f);
    }
    if (st->overheated) {
        st->vent_timer += dt;
        if (st->vent_timer >= PC_FRG_VENT_INTERVAL) {
            st->vent_timer -= PC_FRG_VENT_INTERVAL;
            ev |= PC_FRG_EV_VENT_PUFF;
        }
        if (st->heat < PC_FRG_HEAT_RECOVERY) {
            st->overheated = 0u;
            st->vent_timer = 0.0f;
            ev |= PC_FRG_EV_COOLED;
        }
    }

    /* Error ramps up while firing/recovering (0.3333/tick), cools down (0.0333/tick) */
    const float ticks = dt * PC_FRG_TICKS_PER_SEC;
    if (trigger_held || st->cooldown > 0.0f) {
        st->error = shz_saturatef(shz_fmaf(PC_FRG_ERROR_ACCEL_TICK, ticks, st->error));
    } else {
        st->error = shz_saturatef(shz_fmaf(-PC_FRG_ERROR_DECEL_TICK, ticks, st->error));
    }

    /* Trigger flag bit 3 (WPN_TRIGGER_LATCHED): semi-auto, requires release between shots */
    if (!trigger_held) {
        st->trigger_locked = 0u;
        return ev;
    }
    if (st->trigger_locked || st->cooldown > 0.0f || st->overheated) {
        return ev;
    }

    /* Weapon flag bit 11 (WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE) */
    if (st->age >= 1.0f) {
        st->trigger_locked = 1u;
        return ev | PC_FRG_EV_DRY;
    }

    st->heat = shz_fminf(st->heat + PC_FRG_HEAT_PER_ROUND, 1.0f);
    st->age = shz_fminf(st->age + PC_FRG_AGE_PER_ROUND, 1.0f);
    if (st->shots_fired < 255u) {
        st->shots_fired++;
    }
    /* ceil(30 / 2.2) = 14 ticks = 0.4667 s */
    const float cd_ticks = shz_ceilf(shz_divf(PC_FRG_TICKS_PER_SEC, PC_FRG_ROF_INITIAL) - 0.0001f);
    st->cooldown = cd_ticks * PC_FRG_TICK_DT;
    st->trigger_locked = 1u;
    ev |= PC_FRG_EV_FIRE;

    if (st->heat >= PC_FRG_HEAT_OVERHEAT) {
        st->overheated = 1u;
        st->vent_timer = 0.0f;
        ev |= PC_FRG_EV_OVERHEAT;
    }
    return ev;
}

/* Synchronize state from authoritative weapon_t (avoids heat/vent desync on swap/pickup). */
unsigned pc_frg_state_sync(pc_frg_state_t *st, float heat, float age,
                           int overheated, float dt) {
    unsigned ev = PC_FRG_EV_NONE;
    if (!st || dt < 0.0f) {
        return ev;
    }
    const uint8_t was_over = st->overheated;
    st->heat = shz_saturatef(heat);
    st->age = shz_saturatef(age);
    st->overheated = overheated ? 1u : 0u;
    if (st->overheated) {
        if (!was_over) {
            st->vent_timer = 0.0f;
            ev |= PC_FRG_EV_OVERHEAT | PC_FRG_EV_VENT_PUFF;
        } else {
            st->vent_timer += dt;
            if (st->vent_timer >= PC_FRG_VENT_INTERVAL) {
                st->vent_timer -= PC_FRG_VENT_INTERVAL;
                ev |= PC_FRG_EV_VENT_PUFF;
            }
        }
    } else {
        st->vent_timer = 0.0f;
        if (was_over) {
            ev |= PC_FRG_EV_COOLED;
        }
    }
    return ev;
}

float pc_frg_error_rad(const pc_frg_state_t *st) {
    if (!st) {
        return 0.0f;
    }
    return shz_lerpf(PC_FRG_ERROR_LO_RAD, PC_FRG_ERROR_HI_RAD, shz_saturatef(st->error));
}

unsigned pc_frg_battery_pct(const pc_frg_state_t *st) {
    if (!st) {
        return 0u;
    }
    const float rem = shz_saturatef(1.0f - st->age);
    const unsigned pct = pc_frg_f2u(shz_fmaf(rem, 100.0f, 0.5f));
    return pct > 100u ? 100u : pct;
}

/* OpenCE objfunc.c:202 OBJFUNC_BOUNDS_CLIP on [0.1, 1.0]: clamps floor to 0.1 (no normalize). */
float pc_frg_heat_display_val(float heat) {
    return shz_clampf(heat, PC_FRG_HEAT_DISPLAY_MIN, 1.0f);
}

/* Retail weapon function 1 ("ammo display"): b in = weapon age, clipped [0.0, 1.0]. */
float pc_frg_ammo_display_val(float age) {
    return shz_saturatef(age);
}

float pc_frg_heat_display(const pc_frg_state_t *st) {
    if (!st) {
        return PC_FRG_HEAT_DISPLAY_MIN;
    }
    return pc_frg_heat_display_val(st->heat);
}

int pc_frg_hud_low_battery(const pc_frg_state_t *st) {
    return pc_frg_battery_pct(st) <= PC_FRG_HUD_AGE_CUTOFF_PCT;
}

int pc_frg_hud_high_heat(const pc_frg_state_t *st) {
    if (!st) {
        return 0;
    }
    return st->overheated || st->heat >= (pc_frg_u2f(PC_FRG_HUD_HEAT_CUTOFF_PCT) * 0.01f);
}

/* ---- Bot AI ballistic arc aim solver (SH4ZAM maths) ---- */

/* Single low-arc ballistic solve matching OpenCE projectile_aim_ballistic (items/projectiles.c). */
static int pc_frg_solve_arc_once(shz_vec3_t delta, float speed_tick, float grav_tick2,
                                 shz_vec3_t *dir_out, float *ticks_out, uint8_t *clamped_out) {
    const float c = shz_vec3_magnitude_sqr(delta);
    if (c < PC_FRG_EPS) {
        return 0;
    }
    if (grav_tick2 <= PC_FRG_EPS) {
        const float dist = shz_sqrtf(c);
        *dir_out = shz_vec3_scale(delta, shz_invf(dist));
        *ticks_out = shz_divf(dist, speed_tick);
        *clamped_out = 0u;
        return 1;
    }

    const float a = grav_tick2 * grav_tick2 * 0.25f;
    const float root_4ac = shz_sqrtf(4.0f * a * c);
    const float height = grav_tick2 * delta.z;
    const float v2 = speed_tick * speed_tick;
    float t2 = shz_divf(root_4ac, 2.0f * a);
    uint8_t clamped = 1u;

    if (height + root_4ac >= 0.0f && v2 >= height + root_4ac) {
        const float b = height - v2;
        float r1 = 0.0f;
        float r2 = 0.0f;
        if (b < 0.0f && shz_quadratic_roots(a, b, c, &r1, &r2)) {
            const float low = shz_fminf(r1, r2);
            if (low > 0.0f) {
                t2 = low;
                clamped = 0u;
            }
        }
    }

    if (t2 <= PC_FRG_EPS) {
        return 0;
    }
    const float t = shz_sqrtf(t2);
    const float inv_t = shz_invf(t);
    const shz_vec3_t arc = shz_vec3_init(delta.x * inv_t,
                                         delta.y * inv_t,
                                         shz_fmaf(t * grav_tick2, 0.5f, delta.z * inv_t));
    const shz_vec3_t unit = shz_vec3_normalize_safe(arc);
    if (shz_vec3_magnitude_sqr(unit) < 0.25f) {
        return 0;
    }
    *dir_out = unit;
    *ticks_out = t;
    *clamped_out = clamped;
    return 1;
}

int pc_frg_solve_ballistic_aim(const float from[3], const float to[3],
                               const float target_vel_wu_s[3], float gravity_scale,
                               float lead_fraction, pc_frg_ai_aim_t *out) {
    if (!from || !to || !out) {
        return 0;
    }
    dce_memset(out, 0, sizeof(*out));

    const shz_vec3_t src = pc_frg_v3(from);
    const shz_vec3_t dst = pc_frg_v3(to);
    const shz_vec3_t straight = shz_vec3_sub(dst, src);
    const float range = shz_vec3_magnitude(straight);
    if (range < PC_FRG_EPS) {
        return 0;
    }

    const float gscale = gravity_scale > 0.0f ? gravity_scale : 1.0f;
    const float grav = PC_FRG_GRAV_TICK2 * gscale;
    const float lead_k = shz_saturatef(lead_fraction);
    const shz_vec3_t tvel = target_vel_wu_s ? pc_frg_v3(target_vel_wu_s)
                                            : shz_vec3_init(0.0f, 0.0f, 0.0f);

    shz_vec3_t aim = shz_vec3_scale(straight, shz_invf(range));
    float flight_ticks = shz_divf(range, PC_FRG_V0_TICK);
    uint8_t clamped = 0u;
    shz_vec3_t delta = straight;

    /* 3 iterations: refine target lead + average deceleration speed along arc */
    unsigned iter;
    for (iter = 0u; iter < 3u; iter++) {
        const float v_eff = shz_fmaxf(shz_fmaf(-0.5f * PC_FRG_DECEL_TICK2,
                                               flight_ticks, PC_FRG_V0_TICK),
                                      PC_FRG_VF_TICK);
        const float lead_s = flight_ticks * PC_FRG_TICK_DT * lead_k;
        delta = shz_vec3_add(straight, shz_vec3_scale(tvel, lead_s));
        if (!pc_frg_solve_arc_once(delta, v_eff, grav, &aim, &flight_ticks, &clamped)) {
            return 0;
        }
    }

    const float horiz = shz_vec2_magnitude(shz_vec2_init(aim.x, aim.y));
    float pitch = shz_atan2f(aim.z, horiz);
    if (pitch > PC_FRG_BOT_MAX_PITCH_RAD) {
        const shz_sincos_t sc = shz_sincosf(PC_FRG_BOT_MAX_PITCH_RAD);
        const float inv_h = horiz > PC_FRG_EPS ? shz_invf(horiz) : 0.0f;
        aim = shz_vec3_init(aim.x * inv_h * sc.cos, aim.y * inv_h * sc.cos, sc.sin);
        pitch = PC_FRG_BOT_MAX_PITCH_RAD;
        clamped = 1u;
    }

    pc_frg_store3(out->aim_dir, aim);
    out->pitch_rad = pitch;
    out->flight_ticks = flight_ticks;
    out->range_wu = range;
    out->splash_safe = range >= PC_FRG_BOT_MIN_SAFE_WU ? 1u : 0u;
    out->in_range = (range >= PC_FRG_BOT_MIN_SAFE_WU && range <= PC_FRG_BOT_MAX_RANGE_WU)
                    ? 1u : 0u;
    out->clamped = clamped;
    return 1;
}

int pc_frg_bot_should_fire(const pc_frg_state_t *st, const pc_frg_ai_aim_t *aim,
                           int avoid_overheat) {
    if (!st || !aim) {
        return 0;
    }
    if (!pc_frg_can_fire(st)) {
        return 0;
    }
    if (!aim->in_range || !aim->splash_safe || aim->clamped) {
        return 0;
    }
    if (avoid_overheat && st->heat >= PC_FRG_BOT_OVERHEAT_GUARD) {
        return 0;
    }
    return 1;
}
