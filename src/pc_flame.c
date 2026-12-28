/* Halo CE PC flamethrower stream physics, particles, burn DoT, heat, and dynamic light.
 * Uses SH4ZAM for vector/scalar ops, KOSMOS Maths ksma_expf for drag, and dce_mem for copies. */
#include "pc_flame.h"

#include <sh4zam/shz_sh4zam.h>
#include "../third_party/SH4DER-PVR/third_party/kosmaths/include/ksma_exp.h"
#include "dce_mem.h"

/* Keep heavy shz_vec3 helpers out-of-line to avoid sh-elf-gcc gen_reg_rtx ICE (see fx.c). */
#define PC_FLAME_NOINLINE __attribute__((noinline))

#define FLAME_TWO_PI 6.2831853f
#define FLAME_EPS 1.0e-5f
#define FLAME_MOVE_EPS_SQ 1.0e-8f
#define FLAME_INV_255 (1.0f / 255.0f)
#define FLAME_INV_RAND (1.0f / 8388608.0f)
#define FLAME_RNG_SEED 0x9e3779b9u

/* Nozzle stream emission rates matching retail PC fp_defoliant3 (60/s no-smoke) vs fp_defoliant2 (26/s smoke-tail)
 * and TP defoliant (80/s no-smoke) vs defoliant2 (15/s smoke-tail), scaled for Dreamcast static pool budget. */
#define FLAME_RATE_FP_CORE 36.0f
#define FLAME_RATE_FP_SMOKE 15.0f
#define FLAME_RATE_TP_CORE 36.0f
#define FLAME_RATE_TP_SMOKE 7.0f
#define FLAME_STREAM_SPREAD_FP 0.065f
#define FLAME_STREAM_SPREAD_TP 0.085f
#define FLAME_STREAM_MAX_PER_STEP 10u

/* Life bounds (seconds) matching fp_defoliant2/3, defoliant/2, burning flame, steam water flame, and flamethrower_overheated. */
#define FLAME_CORE_LIFE_LO 0.55f
#define FLAME_CORE_LIFE_HI 1.25f
#define FLAME_SMOKE_LIFE_LO 1.25f
#define FLAME_SMOKE_LIFE_HI 2.40f
#define FLAME_CLING_LIFE_LO 0.45f
#define FLAME_CLING_LIFE_HI 0.95f
#define FLAME_BURN_LIFE_LO 0.50f
#define FLAME_BURN_LIFE_HI 1.00f
#define FLAME_STEAM_LIFE_LO 1.10f
#define FLAME_STEAM_LIFE_HI 2.10f
#define FLAME_VENT_LIFE_LO 0.36f
#define FLAME_VENT_LIFE_HI 0.48f

/* Gentle buoyancy (upward wu/s^2): retail pphy tags set no_gravity, so fire flies straight while cooling smoke/steam rises. */
#define FLAME_UPDRAFT_FIRE 0.18f
#define FLAME_UPDRAFT_SMOKE 0.65f
#define FLAME_UPDRAFT_STEAM 0.90f
#define FLAME_UPDRAFT_VENT 0.55f
#define FLAME_COLLISION_RADIUS 0.06f
#define FLAME_VENT_INTERVAL_S (1.0f / 12.0f)
#define FLAME_BURN_EMIT_INTERVAL_S 0.09f

/* Stage normalized age boundaries along a stream particle. */
#define FLAME_T_CORE 0.12f
#define FLAME_T_ROAR 0.36f
#define FLAME_T_ORANGE 0.62f
#define FLAME_T_SMOKE 0.78f

/* Dynamic warm orange point light constants (weapons\flamethrower\effects\burning ligh). */
#define FLAME_LIGHT_BASE_R PC_FLAME_LIGHT_COLOR_R
#define FLAME_LIGHT_BASE_G PC_FLAME_LIGHT_COLOR_G
#define FLAME_LIGHT_BASE_B PC_FLAME_LIGHT_COLOR_B
#define FLAME_LIGHT_MIN_RADIUS 1.00f
#define FLAME_LIGHT_MAX_RADIUS 2.20f
#define FLAME_PILOT_LIGHT_RADIUS 0.45f

/* Byte-verified bitmap-0 sprite UV rects (all 49 frames in 7x7 grid, identical across all PC flamethrower maps). */
static const float flame_cloud_uv[PC_FLAME_CLOUD_BM0_SPRITES][4] = {
    { 0.70312500f, 0.84375000f, 0.84375000f, 0.98437500f },
    { 0.00000000f, 0.00000000f, 0.14062500f, 0.14062500f },
    { 0.14062500f, 0.00000000f, 0.28125000f, 0.14062500f },
    { 0.28125000f, 0.00000000f, 0.42187500f, 0.14062500f },
    { 0.14062500f, 0.14062500f, 0.28125000f, 0.28125000f },
    { 0.42187500f, 0.14062500f, 0.56250000f, 0.28125000f },
    { 0.70312500f, 0.14062500f, 0.84375000f, 0.28125000f },
    { 0.00000000f, 0.28125000f, 0.14062500f, 0.42187500f },
    { 0.28125000f, 0.28125000f, 0.42187500f, 0.42187500f },
    { 0.56250000f, 0.28125000f, 0.70312500f, 0.42187500f },
    { 0.84375000f, 0.28125000f, 0.98437500f, 0.42187500f },
    { 0.14062500f, 0.42187500f, 0.28125000f, 0.56250000f },
    { 0.42187500f, 0.42187500f, 0.56250000f, 0.56250000f },
    { 0.70312500f, 0.42187500f, 0.84375000f, 0.56250000f },
    { 0.00000000f, 0.56250000f, 0.14062500f, 0.70312500f },
    { 0.28125000f, 0.56250000f, 0.42187500f, 0.70312500f },
    { 0.56250000f, 0.56250000f, 0.70312500f, 0.70312500f },
    { 0.84375000f, 0.56250000f, 0.98437500f, 0.70312500f },
    { 0.14062500f, 0.70312500f, 0.28125000f, 0.84375000f },
    { 0.42187500f, 0.70312500f, 0.56250000f, 0.84375000f },
    { 0.70312500f, 0.70312500f, 0.84375000f, 0.84375000f },
    { 0.00000000f, 0.84375000f, 0.14062500f, 0.98437500f },
    { 0.28125000f, 0.84375000f, 0.42187500f, 0.98437500f },
    { 0.56250000f, 0.84375000f, 0.70312500f, 0.98437500f },
    { 0.84375000f, 0.84375000f, 0.98437500f, 0.98437500f },
    { 0.28125000f, 0.42187500f, 0.42187500f, 0.56250000f },
    { 0.56250000f, 0.14062500f, 0.70312500f, 0.28125000f },
    { 0.56250000f, 0.42187500f, 0.70312500f, 0.56250000f },
    { 0.84375000f, 0.00000000f, 0.98437500f, 0.14062500f },
    { 0.84375000f, 0.42187500f, 0.98437500f, 0.56250000f },
    { 0.84375000f, 0.14062500f, 0.98437500f, 0.28125000f },
    { 0.14062500f, 0.56250000f, 0.28125000f, 0.70312500f },
    { 0.00000000f, 0.14062500f, 0.14062500f, 0.28125000f },
    { 0.42187500f, 0.56250000f, 0.56250000f, 0.70312500f },
    { 0.14062500f, 0.28125000f, 0.28125000f, 0.42187500f },
    { 0.70312500f, 0.56250000f, 0.84375000f, 0.70312500f },
    { 0.42187500f, 0.00000000f, 0.56250000f, 0.14062500f },
    { 0.00000000f, 0.70312500f, 0.14062500f, 0.84375000f },
    { 0.42187500f, 0.28125000f, 0.56250000f, 0.42187500f },
    { 0.28125000f, 0.70312500f, 0.42187500f, 0.84375000f },
    { 0.56250000f, 0.00000000f, 0.70312500f, 0.14062500f },
    { 0.56250000f, 0.70312500f, 0.70312500f, 0.84375000f },
    { 0.70312500f, 0.28125000f, 0.84375000f, 0.42187500f },
    { 0.84375000f, 0.70312500f, 0.98437500f, 0.84375000f },
    { 0.28125000f, 0.14062500f, 0.42187500f, 0.28125000f },
    { 0.14062500f, 0.84375000f, 0.28125000f, 0.98437500f },
    { 0.00000000f, 0.42187500f, 0.14062500f, 0.56250000f },
    { 0.42187500f, 0.84375000f, 0.56250000f, 0.98437500f },
    { 0.70312500f, 0.00000000f, 0.84375000f, 0.14062500f }
};

static const float flame_wisp_uv[PC_FLAME_WISP_SPRITES][4] = {
    { 0.00000000f, 0.31250000f, 0.28125000f, 0.60937500f },
    { 0.00000000f, 0.00000000f, 0.31250000f, 0.29687500f },
    { 0.31250000f, 0.00000000f, 0.60937500f, 0.29687500f },
    { 0.62500000f, 0.00000000f, 0.92187500f, 0.29687500f },
    { 0.28125000f, 0.31250000f, 0.57812500f, 0.60156250f },
    { 0.00000000f, 0.62500000f, 0.29687500f, 0.89843750f },
    { 0.59375000f, 0.31250000f, 0.91406250f, 0.58593750f },
    { 0.31250000f, 0.62500000f, 0.61718750f, 0.89062500f },
    { 0.62500000f, 0.62500000f, 0.92968750f, 0.88281250f }
};

static const uint8_t flame_vent_cells[PC_FLAME_VENT_SPRITES][2] = {
    { 2u, 1u }, { 0u, 0u }, { 1u, 0u }, { 2u, 0u },
    { 2u, 2u }, { 1u, 3u }, { 2u, 3u }, { 0u, 2u },
    { 1u, 2u }, { 0u, 1u }, { 1u, 1u }, { 0u, 3u }
};

static float flame_rand01(pc_flame_system_t *sys) {
    uint32_t x = sys->rng;
    int32_t bits;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    sys->rng = x;
    bits = (int32_t)(x >> 9);
    return (float)bits * FLAME_INV_RAND;
}

static float flame_rand_range(pc_flame_system_t *sys, float lo, float hi) {
    return shz_lerpf(lo, hi, flame_rand01(sys));
}

static uint8_t flame_rand_byte(pc_flame_system_t *sys) {
    return (uint8_t)(sys->rng & 0xFFu);
}

static int flame_is_quench_material(uint8_t mat) {
    if (mat == PC_FLAME_MAT_WATER)
        return 1;
    if (mat == PC_FLAME_MAT_SNOW)
        return 1;
    if (mat == PC_FLAME_MAT_ICE)
        return 1;
    return 0;
}

static PC_FLAME_NOINLINE shz_vec3_t flame_vec_load(const float v[3]) {
    return shz_vec3_init(v[0], v[1], v[2]);
}

static void flame_vec_store(float out[3], shz_vec3_t v) {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

static PC_FLAME_NOINLINE shz_vec3_t flame_spread_dir(pc_flame_system_t *sys,
                                                     shz_vec3_t fwd,
                                                     float cone_tan) {
    shz_vec3_t ref;
    shz_vec3_t right;
    shz_vec3_t up;
    shz_sincos_t sc;
    float r;
    shz_vec3_t out;

    if (shz_fabsf(fwd.z) < 0.9f)
        ref = shz_vec3_init(0.0f, 0.0f, 1.0f);
    else
        ref = shz_vec3_init(1.0f, 0.0f, 0.0f);
    right = shz_vec3_normalize_safe(shz_vec3_cross(fwd, ref));
    up = shz_vec3_cross(right, fwd);
    sc = shz_sincosf(flame_rand01(sys) * FLAME_TWO_PI);
    r = shz_sqrtf(flame_rand01(sys)) * cone_tan;
    out = shz_vec3_add(fwd, shz_vec3_scale(right, sc.cos * r));
    out = shz_vec3_add(out, shz_vec3_scale(up, sc.sin * r));
    return shz_vec3_normalize_safe(out);
}

static pc_flame_particle_t *flame_alloc(pc_flame_system_t *sys) {
    unsigned cap;
    unsigned k;
    unsigned slot;
    pc_flame_particle_t *p;

    cap = sys->cap;
    if (cap == 0u || cap > PC_FLAME_MAX_PARTICLES)
        cap = PC_FLAME_MAX_PARTICLES;
    slot = cap;
    for (k = 0u; k < cap; k++) {
        unsigned idx = (unsigned)sys->next_slot + k;
        if (idx >= cap)
            idx -= cap;
        if (!(sys->particles[idx].flags & PC_FLAME_PFLAG_LIVE)) {
            slot = idx;
            break;
        }
    }
    if (slot == cap) {
        slot = (unsigned)sys->next_slot;
        if (slot >= cap)
            slot = 0u;
    }
    sys->next_slot = (uint16_t)(slot + 1u);
    if (sys->next_slot >= cap)
        sys->next_slot = 0u;
    p = &sys->particles[slot];
    dce_memset(p, 0, sizeof(*p));
    p->flags = (uint8_t)PC_FLAME_PFLAG_LIVE;
    p->rot = flame_rand01(sys) * FLAME_TWO_PI;
    p->frame = flame_rand01(sys) * (float)PC_FLAME_CLOUD_FRAMES;
    p->frac = flame_rand_byte(sys);
    p->cfrac = flame_rand_byte(sys);
    return p;
}

static void flame_push_scorch(pc_flame_system_t *sys,
                              const float pos[3],
                              const float normal[3],
                              float radius) {
    pc_flame_scorch_t *s;

    if (sys->scorch_count >= PC_FLAME_MAX_SCORCHES)
        return;
    s = &sys->scorches[sys->scorch_count++];
    dce_memcpy(s->pos, pos, sizeof(s->pos));
    dce_memcpy(s->normal, normal, sizeof(s->normal));
    s->radius = radius;
}

void pc_flame_init(pc_flame_system_t *sys) {
    dce_memset(sys, 0, sizeof(*sys));
    sys->rng = FLAME_RNG_SEED;
    sys->cap = (uint16_t)PC_FLAME_MAX_PARTICLES;
}

void pc_flame_set_cap(pc_flame_system_t *sys, unsigned cap) {
    unsigned i;

    if (cap < 1u)
        cap = 1u;
    if (cap > PC_FLAME_MAX_PARTICLES)
        cap = PC_FLAME_MAX_PARTICLES;
    sys->cap = (uint16_t)cap;
    for (i = cap; i < PC_FLAME_MAX_PARTICLES; i++)
        sys->particles[i].flags = 0u;
    if (sys->next_slot >= cap)
        sys->next_slot = 0u;
}

unsigned pc_flame_live_count(const pc_flame_system_t *sys) {
    unsigned i;
    unsigned n = 0u;

    for (i = 0u; i < PC_FLAME_MAX_PARTICLES; i++) {
        if (sys->particles[i].flags & PC_FLAME_PFLAG_LIVE)
            n++;
    }
    return n;
}

PC_FLAME_NOINLINE void pc_flame_advance_drag(float pos[3],
                                             float vel[3],
                                             float drag,
                                             float dt) {
    shz_vec3_t p;
    shz_vec3_t v;
    float keep;
    float travel;

    if (dt <= 0.0f)
        return;
    p = flame_vec_load(pos);
    v = flame_vec_load(vel);
    if (drag > FLAME_EPS) {
        keep = ksma_expf(-drag * dt);
        travel = shz_divf(1.0f - keep, drag);
    } else {
        keep = 1.0f;
        travel = dt;
    }
    p = shz_vec3_add(p, shz_vec3_scale(v, travel));
    v = shz_vec3_scale(v, keep);
    flame_vec_store(pos, p);
    flame_vec_store(vel, v);
}

PC_FLAME_NOINLINE void pc_flame_slide_velocity(float vel[3],
                                               const float normal[3],
                                               float surface_friction) {
    shz_vec3_t v;
    shz_vec3_t n;
    float dot;
    float len2;
    float keep_tan;

    v = flame_vec_load(vel);
    n = flame_vec_load(normal);
    len2 = shz_vec3_magnitude_sqr(n);
    if (len2 <= FLAME_EPS)
        return;
    dot = shz_vec3_dot(v, n);
    if (dot < 0.0f) {
        float scale = shz_divf(dot, len2);
        v = shz_vec3_sub(v, shz_vec3_scale(n, scale));
    }
    keep_tan = shz_saturatef(1.0f - surface_friction);
    v = shz_vec3_scale(v, keep_tan);
    flame_vec_store(vel, v);
}

static PC_FLAME_NOINLINE void flame_spawn_nozzle_one(pc_flame_system_t *sys,
                                                     shz_vec3_t origin,
                                                     shz_vec3_t fwd,
                                                     shz_vec3_t inherit,
                                                     int first_person,
                                                     int smoke_tail) {
    pc_flame_particle_t *p;
    shz_vec3_t dir;
    shz_vec3_t vel;
    float speed;
    float spread;

    p = flame_alloc(sys);
    p->kind = (uint8_t)PC_FLAME_KIND_STREAM;
    if (first_person) {
        p->flags |= (uint8_t)PC_FLAME_PFLAG_FIRST_PERSON;
        spread = FLAME_STREAM_SPREAD_FP;
        speed = smoke_tail ? PC_FLAME_JET_SPEED_FP : PC_FLAME_JET_SPEED_FP_CORE;
    } else {
        spread = FLAME_STREAM_SPREAD_TP;
        speed = smoke_tail ? PC_FLAME_JET_SPEED_FP : PC_FLAME_JET_SPEED_TP;
    }
    if (smoke_tail) {
        p->flags |= (uint8_t)PC_FLAME_PFLAG_HAS_SMOKE;
        p->life = flame_rand_range(sys, FLAME_SMOKE_LIFE_LO, FLAME_SMOKE_LIFE_HI);
        p->base_scale = flame_rand_range(sys, 0.90f, 1.15f);
    } else {
        p->flags |= (uint8_t)PC_FLAME_PFLAG_DIE_ON_GROUND;
        p->life = flame_rand_range(sys, FLAME_CORE_LIFE_LO, FLAME_CORE_LIFE_HI);
        p->base_scale = flame_rand_range(sys, 0.80f, 1.05f);
    }
    speed *= flame_rand_range(sys, 0.88f, 1.12f);
    dir = flame_spread_dir(sys, fwd, spread);
    vel = shz_vec3_add(shz_vec3_scale(dir, speed), shz_vec3_scale(inherit, 0.45f));
    flame_vec_store(p->pos, shz_vec3_add(origin, shz_vec3_scale(dir, 0.03f)));
    flame_vec_store(p->vel, vel);
}

unsigned pc_flame_emit_stream(pc_flame_system_t *sys,
                              const float muzzle_pos[3],
                              const float muzzle_dir[3],
                              const float inherited_vel[3],
                              float dt,
                              int first_person) {
    shz_vec3_t origin;
    shz_vec3_t fwd;
    shz_vec3_t inherit;
    float rate_core;
    float rate_smoke;
    float total_rate;
    unsigned spawned = 0u;

    if (dt <= 0.0f)
        return 0u;
    origin = flame_vec_load(muzzle_pos);
    fwd = shz_vec3_normalize_safe(flame_vec_load(muzzle_dir));
    if (shz_vec3_magnitude_sqr(fwd) <= FLAME_EPS)
        fwd = shz_vec3_init(1.0f, 0.0f, 0.0f);
    if (inherited_vel)
        inherit = flame_vec_load(inherited_vel);
    else
        inherit = shz_vec3_init(0.0f, 0.0f, 0.0f);

    if (first_person) {
        rate_core = FLAME_RATE_FP_CORE;
        rate_smoke = FLAME_RATE_FP_SMOKE;
    } else {
        rate_core = FLAME_RATE_TP_CORE;
        rate_smoke = FLAME_RATE_TP_SMOKE;
    }
    total_rate = rate_core + rate_smoke;
    sys->stream_accum = shz_fmaf(total_rate, dt, sys->stream_accum);
    sys->firing_active = 1u;

    while (sys->stream_accum >= 1.0f && spawned < FLAME_STREAM_MAX_PER_STEP) {
        int smoke_tail = (flame_rand01(sys) * total_rate) >= rate_core;
        sys->stream_accum -= 1.0f;
        flame_spawn_nozzle_one(sys, origin, fwd, inherit, first_person, smoke_tail);
        spawned++;
    }
    if (sys->stream_accum > 2.0f)
        sys->stream_accum = 2.0f;
    return spawned;
}

unsigned pc_flame_emit_shot(pc_flame_system_t *sys,
                            const float muzzle_pos[3],
                            const float muzzle_dir[3],
                            const float inherited_vel[3],
                            int first_person) {
    shz_vec3_t origin;
    shz_vec3_t fwd;
    shz_vec3_t inherit;
    int second_smoke;

    origin = flame_vec_load(muzzle_pos);
    fwd = shz_vec3_normalize_safe(flame_vec_load(muzzle_dir));
    if (shz_vec3_magnitude_sqr(fwd) <= FLAME_EPS)
        fwd = shz_vec3_init(1.0f, 0.0f, 0.0f);
    if (inherited_vel)
        inherit = flame_vec_load(inherited_vel);
    else
        inherit = shz_vec3_init(0.0f, 0.0f, 0.0f);
    sys->firing_active = 1u;
    /* Match retail fp_defoliant3 (60/s core) vs fp_defoliant2 (26/s smoke-tailed) ~28% FP / ~16% TP ratio. */
    second_smoke = flame_rand01(sys) < (first_person ? 0.56f : 0.32f);
    flame_spawn_nozzle_one(sys, origin, fwd, inherit, first_person, 0);
    flame_spawn_nozzle_one(sys, origin, fwd, inherit, first_person, second_smoke);
    return 2u;
}

static void flame_spawn_vent_one(pc_flame_system_t *sys,
                                 shz_vec3_t origin,
                                 shz_vec3_t fwd,
                                 float speed_lo,
                                 float speed_hi,
                                 float scale_lo,
                                 float scale_hi) {
    pc_flame_particle_t *p = flame_alloc(sys);
    shz_vec3_t dir = flame_spread_dir(sys, fwd, 0.28f);
    float speed = flame_rand_range(sys, speed_lo, speed_hi);

    p->kind = (uint8_t)PC_FLAME_KIND_VENT;
    p->flags |= (uint8_t)PC_FLAME_PFLAG_FIRST_PERSON;
    p->life = flame_rand_range(sys, FLAME_VENT_LIFE_LO, FLAME_VENT_LIFE_HI);
    p->base_scale = flame_rand_range(sys, scale_lo, scale_hi);
    p->frame = 0.0f;
    flame_vec_store(p->pos, origin);
    flame_vec_store(p->vel, shz_vec3_scale(dir, speed));
}

unsigned pc_flame_emit_overheat_steam(pc_flame_system_t *sys,
                                      const float vent_pos[3],
                                      const float vent_dir[3]) {
    shz_vec3_t origin;
    shz_vec3_t fwd;

    origin = flame_vec_load(vent_pos);
    fwd = shz_vec3_normalize_safe(flame_vec_load(vent_dir));
    if (shz_vec3_magnitude_sqr(fwd) <= FLAME_EPS)
        fwd = shz_vec3_init(0.0f, 0.0f, 1.0f);

    /* Retail flamethrower_overheated steam vent01: compact additive wisps (r=0.02..0.0325 wu, v=0.1..0.2). */
    flame_spawn_vent_one(sys, origin, fwd, 0.10f, 0.20f, 0.45f, 0.65f);
    return 1u;
}

unsigned pc_flame_emit_overheat_vents(pc_flame_system_t *sys,
                                      const float vent01_pos[3],
                                      const float vent02_pos[3],
                                      const float vent_dir[3]) {
    shz_vec3_t fwd;
    unsigned spawned = 0u;

    fwd = shz_vec3_normalize_safe(flame_vec_load(vent_dir));
    if (shz_vec3_magnitude_sqr(fwd) <= FLAME_EPS)
        fwd = shz_vec3_init(0.0f, 0.0f, 1.0f);

    if (vent01_pos) {
        /* steam vent01: v=0.10..0.20 wu/s, r=0.020..0.0325 wu */
        flame_spawn_vent_one(sys, flame_vec_load(vent01_pos), fwd, 0.10f, 0.20f, 0.40f, 0.60f);
        spawned++;
    }
    if (vent02_pos) {
        /* steam vent02: v=0.05..0.10 wu/s, r=0.0325..0.0625 wu */
        flame_spawn_vent_one(sys, flame_vec_load(vent02_pos), fwd, 0.05f, 0.10f, 0.65f, 1.05f);
        spawned++;
    }
    return spawned;
}

void pc_flame_update_pilot(pc_flame_system_t *sys,
                           const float pilot_pos[3],
                           int active,
                           float dt) {
    shz_sincos_t sc1;
    shz_sincos_t sc2;
    float pulse;

    sys->pilot.active = active ? 1u : 0u;
    if (!active) {
        sys->pilot.alpha = 0.0f;
        sys->pilot.radius = 0.0f;
        return;
    }
    dce_memcpy(sys->pilot.pos, pilot_pos, sizeof(sys->pilot.pos));
    sys->pilot.phase += dt * 19.0f;
    if (sys->pilot.phase > FLAME_TWO_PI * 16.0f)
        sys->pilot.phase -= FLAME_TWO_PI * 16.0f;
    sc1 = shz_sincosf(sys->pilot.phase);
    sc2 = shz_sincosf(sys->pilot.phase * 1.73f);
    pulse = shz_saturatef(0.5f + 0.3f * sc1.sin + 0.2f * sc2.cos);
    /* Retail effe flame thrower pilot: crisp small flickering blue gas-torch flame tongue. */
    sys->pilot.radius = shz_lerpf(0.020f, 0.028f, pulse);
    sys->pilot.alpha = shz_lerpf(0.75f, 0.95f, pulse);
    sys->pilot.rgb[0] = shz_lerpf(0.14f, 0.28f, pulse);
    sys->pilot.rgb[1] = shz_lerpf(0.52f, 0.72f, pulse);
    sys->pilot.rgb[2] = shz_lerpf(0.95f, 1.00f, pulse);
}

unsigned pc_flame_heat_step(pc_flame_heat_t *h, unsigned fired_shots, float dt) {
    unsigned ev = PC_FLAME_HEAT_EV_NONE;

    if (fired_shots > 0u && !h->overheated) {
        float add = (float)(int32_t)fired_shots * PC_FLAME_HEAT_PER_ROUND;
        h->heat = shz_clampf(h->heat + add, 0.0f, PC_FLAME_HEAT_OVERHEAT);
        if (h->heat >= PC_FLAME_HEAT_OVERHEAT) {
            h->overheated = 1u;
            h->vent_accum = FLAME_VENT_INTERVAL_S;
            ev |= PC_FLAME_HEAT_EV_OVERHEAT_START;
        }
    }
    if (dt > 0.0f && h->heat > 0.0f) {
        h->heat = shz_fmaxf(0.0f, h->heat - PC_FLAME_HEAT_LOSS_RATE * dt);
    }
    if (h->overheated) {
        if (dt > 0.0f) {
            h->vent_accum += dt;
            if (h->vent_accum >= FLAME_VENT_INTERVAL_S) {
                h->vent_accum -= FLAME_VENT_INTERVAL_S;
                ev |= PC_FLAME_HEAT_EV_VENTING;
            }
        }
        if (h->heat <= PC_FLAME_HEAT_RECOVERY) {
            h->overheated = 0u;
            h->vent_accum = 0.0f;
            ev |= PC_FLAME_HEAT_EV_RECOVERED;
        }
    }
    return ev;
}

unsigned pc_flame_sync_heat(pc_flame_heat_t *h,
                            float weapon_heat,
                            int weapon_overheated,
                            float dt) {
    unsigned ev = PC_FLAME_HEAT_EV_NONE;
    const uint8_t was_oh = h->overheated;
    const uint8_t now_oh = weapon_overheated ? 1u : 0u;

    h->heat = shz_saturatef(weapon_heat);
    h->overheated = now_oh;
    if (now_oh && !was_oh) {
        h->vent_accum = FLAME_VENT_INTERVAL_S;
        ev |= PC_FLAME_HEAT_EV_OVERHEAT_START;
    } else if (!now_oh && was_oh) {
        h->vent_accum = 0.0f;
        ev |= PC_FLAME_HEAT_EV_RECOVERED;
    }
    if (now_oh && dt > 0.0f) {
        h->vent_accum += dt;
        if (h->vent_accum >= FLAME_VENT_INTERVAL_S) {
            h->vent_accum -= FLAME_VENT_INTERVAL_S;
            if (h->vent_accum > FLAME_VENT_INTERVAL_S)
                h->vent_accum = 0.0f;
            ev |= PC_FLAME_HEAT_EV_VENTING;
        }
    }
    return ev;
}

float pc_flame_heat_gauge_cout(float heat) {
    /* Retail weap.functions[2] ('heat'): flags=5 (invert + always active), scale_by=c in, bounds=[0,1]. */
    return 1.0f - shz_saturatef(heat);
}

int pc_flame_heat_can_fire(const pc_flame_heat_t *h) {
    return h->overheated ? 0 : 1;
}

void pc_flame_sprite_uv(uint8_t sheet, uint8_t frame, float uv[4]) {
    if (sheet == PC_FLAME_SHEET_SMOKE_WISP) {
        unsigned idx = (unsigned)frame % PC_FLAME_WISP_SPRITES;
        dce_memcpy(uv, flame_wisp_uv[idx], sizeof(float) * 4u);
        return;
    }
    if (sheet == PC_FLAME_SHEET_VENT) {
        unsigned idx = (unsigned)frame < PC_FLAME_VENT_SPRITES ? (unsigned)frame : (PC_FLAME_VENT_SPRITES - 1u);
        uv[0] = (float)flame_vent_cells[idx][0] * 0.265625f;
        uv[1] = (float)flame_vent_cells[idx][1] * 0.21875f;
        uv[2] = uv[0] + 0.265625f;
        uv[3] = uv[1] + 0.2109375f;
        return;
    }
    if (sheet == PC_FLAME_SHEET_FLASH) {
        uv[0] = 0.0f;
        uv[1] = 0.40625f;
        uv[2] = 0.390625f;
        uv[3] = 0.8046875f;
        return;
    }
    {
        unsigned idx = (unsigned)frame % PC_FLAME_CLOUD_BM0_SPRITES;
        const float inset = 0.5f / 256.0f;
        uv[0] = flame_cloud_uv[idx][0] + inset;
        uv[1] = flame_cloud_uv[idx][1] + inset;
        uv[2] = flame_cloud_uv[idx][2] - inset;
        uv[3] = flame_cloud_uv[idx][3] - inset;
    }
}

static float flame_particle_drag(const pc_flame_particle_t *p, float u) {
    if (p->kind == PC_FLAME_KIND_VENT)
        return PC_FLAME_DRAG_SMOKE * 0.5f;
    if (p->kind == PC_FLAME_KIND_STEAM)
        return PC_FLAME_DRAG_SMOKE;
    if (p->kind == PC_FLAME_KIND_CLING)
        return PC_FLAME_DRAG_FIRE * 2.2f;
    if (p->kind == PC_FLAME_KIND_BURN)
        return PC_FLAME_DRAG_SMOKE * 1.4f;
    if (u < FLAME_T_ROAR)
        return PC_FLAME_DRAG_FUEL;
    if (u < FLAME_T_SMOKE)
        return PC_FLAME_DRAG_FIRE;
    return PC_FLAME_DRAG_SMOKE;
}

static float flame_particle_updraft(const pc_flame_particle_t *p, float u) {
    if (p->kind == PC_FLAME_KIND_VENT)
        return FLAME_UPDRAFT_VENT;
    if (p->kind == PC_FLAME_KIND_STEAM)
        return FLAME_UPDRAFT_STEAM;
    if (p->kind == PC_FLAME_KIND_BURN)
        return FLAME_UPDRAFT_SMOKE;
    if (p->kind == PC_FLAME_KIND_CLING)
        return FLAME_UPDRAFT_FIRE;
    if (u >= FLAME_T_ORANGE)
        return FLAME_UPDRAFT_SMOKE;
    return FLAME_UPDRAFT_FIRE * shz_saturatef(u * 2.0f);
}

static void flame_spawn_quench_steam(pc_flame_system_t *sys,
                                     const float pos[3],
                                     const float normal[3]) {
    pc_flame_particle_t *s;
    shz_vec3_t n;
    shz_vec3_t dir;

    s = flame_alloc(sys);
    n = shz_vec3_normalize_safe(flame_vec_load(normal));
    if (shz_vec3_magnitude_sqr(n) <= FLAME_EPS)
        n = shz_vec3_init(0.0f, 0.0f, 1.0f);
    dir = flame_spread_dir(sys, n, 0.55f);
    s->kind = (uint8_t)PC_FLAME_KIND_STEAM;
    s->life = flame_rand_range(sys, FLAME_STEAM_LIFE_LO, FLAME_STEAM_LIFE_HI);
    s->base_scale = flame_rand_range(sys, 0.70f, 1.10f);
    dce_memcpy(s->pos, pos, sizeof(s->pos));
    flame_vec_store(s->vel, shz_vec3_scale(dir, flame_rand_range(sys, 0.20f, 0.75f)));
}

static void flame_spawn_cling(pc_flame_system_t *sys,
                              const float pos[3],
                              const float normal[3],
                              const float slide_vel[3]) {
    pc_flame_particle_t *c;
    shz_vec3_t n;
    shz_vec3_t v;

    c = flame_alloc(sys);
    n = flame_vec_load(normal);
    v = flame_vec_load(slide_vel);
    /* Retail effe flame char spawns additive burning flame (zero dark smoke). */
    c->kind = (uint8_t)PC_FLAME_KIND_CLING;
    c->flags |= (uint8_t)PC_FLAME_PFLAG_CLINGING;
    c->life = flame_rand_range(sys, FLAME_CLING_LIFE_LO, FLAME_CLING_LIFE_HI);
    c->base_scale = flame_rand_range(sys, 0.55f, 0.90f);
    c->cling_time = c->life * 0.65f;
    dce_memcpy(c->pos, pos, sizeof(c->pos));
    flame_vec_store(c->normal, n);
    flame_vec_store(c->vel, shz_vec3_scale(v, 0.35f));
}

static PC_FLAME_NOINLINE unsigned flame_collide_step(pc_flame_system_t *sys,
                                                     pc_flame_particle_t *p,
                                                     float drag,
                                                     float dt,
                                                     pc_flame_ray_fn ray_fn,
                                                     void *ray_user) {
    float rem_dt = dt;
    unsigned ev = PC_FLAME_STEP_EV_NONE;
    shz_vec3_t prev_n[PC_FLAME_MAX_COLLISIONS];
    int hit_count = 0;
    int iter;

    for (iter = 0; iter < PC_FLAME_MAX_COLLISIONS && rem_dt > FLAME_EPS; iter++) {
        float start[3];
        float end[3];
        shz_vec3_t delta;
        pc_flame_hit_t hit;

        dce_memcpy(start, p->pos, sizeof(start));
        dce_memcpy(end, p->pos, sizeof(end));
        pc_flame_advance_drag(end, p->vel, drag, rem_dt);

        if (!ray_fn) {
            dce_memcpy(p->pos, end, sizeof(p->pos));
            break;
        }
        delta = shz_vec3_sub(flame_vec_load(end), flame_vec_load(start));
        if (shz_vec3_magnitude_sqr(delta) < FLAME_MOVE_EPS_SQ) {
            dce_memcpy(p->pos, end, sizeof(p->pos));
            break;
        }
        hit.fraction = 1.0f;
        hit.normal[0] = 0.0f;
        hit.normal[1] = 0.0f;
        hit.normal[2] = 1.0f;
        hit.material = (uint8_t)PC_FLAME_MAT_NONE;

        if (!ray_fn(start, end, FLAME_COLLISION_RADIUS, &hit, ray_user) ||
            !(hit.fraction < 1.0f)) {
            dce_memcpy(p->pos, end, sizeof(p->pos));
            break;
        }

        shz_vec3_t raw_hit = shz_vec3_add(flame_vec_load(start),
                                          shz_vec3_scale(delta, hit.fraction));
        shz_vec3_t n = shz_vec3_normalize_safe(flame_vec_load(hit.normal));
        if (shz_vec3_magnitude_sqr(n) <= FLAME_EPS)
            n = shz_vec3_init(0.0f, 0.0f, 1.0f);
        float vn = shz_vec3_dot(flame_vec_load(p->vel), n);
        shz_vec3_t contact = shz_vec3_sub(raw_hit, shz_vec3_scale(n, FLAME_COLLISION_RADIUS));
        shz_vec3_t hit_pt = shz_vec3_add(raw_hit, shz_vec3_scale(n, PC_FLAME_WALL_OFFSET));
        flame_vec_store(p->pos, hit_pt);
        flame_vec_store(p->normal, n);

        if (flame_is_quench_material(hit.material)) {
            ev |= PC_FLAME_STEP_EV_QUENCH;
            flame_spawn_quench_steam(sys, p->pos, p->normal);
            p->flags = 0u;
            return ev;
        }

        ev |= PC_FLAME_STEP_EV_WALL_HIT;
        pc_flame_slide_velocity(p->vel, p->normal, PC_FLAME_SURFACE_FRICTION);

        /* Corner crease clip: if sliding into a 2nd/3rd plane, project along their crease. */
        if (hit_count > 0) {
            shz_vec3_t v = flame_vec_load(p->vel);
            float d0 = shz_vec3_dot(v, prev_n[0]);
            if (d0 < 0.0f) {
                shz_vec3_t crease = shz_vec3_cross(prev_n[0], n);
                float c2 = shz_vec3_magnitude_sqr(crease);
                if (c2 > FLAME_EPS) {
                    float along = shz_divf(shz_vec3_dot(v, crease), c2);
                    v = shz_vec3_scale(crease, along);
                } else {
                    v = shz_vec3_init(0.0f, 0.0f, 0.0f);
                }
                flame_vec_store(p->vel, v);
            }
        }
        prev_n[hit_count++] = n;

        if (!(p->flags & PC_FLAME_PFLAG_CLINGING)) {
            p->flags |= (uint8_t)PC_FLAME_PFLAG_CLINGING;
            p->cling_time = 0.35f;
            if (p->kind == PC_FLAME_KIND_STREAM) {
                if (hit_count == 1 && vn < -0.8f && flame_rand01(sys) < 0.30f) {
                    float contact_pos[3];
                    flame_vec_store(contact_pos, contact);
                    flame_push_scorch(sys, contact_pos, p->normal,
                                      flame_rand_range(sys, PC_FLAME_SCORCH_RADIUS_LO,
                                                       PC_FLAME_SCORCH_RADIUS_HI));
                }
                if (flame_rand01(sys) < 0.45f)
                    flame_spawn_cling(sys, p->pos, p->normal, p->vel);
                if ((p->flags & PC_FLAME_PFLAG_DIE_ON_GROUND) && n.z > 0.55f) {
                    float cap_life = p->age + 0.18f;
                    if (p->life > cap_life)
                        p->life = cap_life;
                }
            }
        }
        rem_dt *= (1.0f - shz_saturatef(hit.fraction));
    }
    return ev;
}

unsigned pc_flame_step_particles(pc_flame_system_t *sys,
                                 float dt,
                                 pc_flame_ray_fn ray_fn,
                                 void *ray_user) {
    unsigned i;
    unsigned ev = PC_FLAME_STEP_EV_NONE;

    if (dt <= 0.0f)
        return PC_FLAME_STEP_EV_NONE;
    sys->clock_s += dt;
    sys->firing_active = 0u;

    for (i = 0u; i < PC_FLAME_MAX_PARTICLES; i++) {
        pc_flame_particle_t *p = &sys->particles[i];
        float u;
        float drag;
        float updraft;
        float spin;
        float anim_fps;

        if (!(p->flags & PC_FLAME_PFLAG_LIVE))
            continue;
        p->age += dt;
        if (p->age >= p->life || p->life <= FLAME_EPS) {
            p->flags = 0u;
            continue;
        }
        u = shz_saturatef(shz_divf(p->age, p->life));
        drag = flame_particle_drag(p, u);
        updraft = flame_particle_updraft(p, u);
        p->vel[2] = shz_fmaf(updraft, dt, p->vel[2]);

        if (p->flags & PC_FLAME_PFLAG_CLINGING) {
            if (p->cling_time > 0.0f) {
                p->cling_time = shz_fmaxf(0.0f, p->cling_time - dt);
                p->vel[2] *= 0.92f;
            }
        }

        if (p->kind == PC_FLAME_KIND_STREAM || p->kind == PC_FLAME_KIND_CLING) {
            ev |= flame_collide_step(sys, p, drag, dt, ray_fn, ray_user);
        } else {
            pc_flame_advance_drag(p->pos, p->vel, drag, dt);
        }

        if (!(p->flags & PC_FLAME_PFLAG_LIVE))
            continue;
        spin = shz_lerpf(4.80f, 1.25f, u);
        if (p->cfrac & 1u)
            spin = -spin;
        p->rot = shz_fmaf(spin, dt, p->rot);
        if (p->kind == PC_FLAME_KIND_VENT) {
            p->frame = shz_fmaf(28.0f, dt, p->frame);
            if (p->frame >= (float)PC_FLAME_VENT_SPRITES)
                p->frame = (float)(PC_FLAME_VENT_SPRITES - 1u);
        } else {
            anim_fps = (p->kind == PC_FLAME_KIND_STEAM) ? 4.0f : 7.5f;
            p->frame = shz_fmaf(anim_fps, dt, p->frame);
            if (p->frame >= (float)PC_FLAME_CLOUD_FRAMES)
                p->frame -= (float)PC_FLAME_CLOUD_FRAMES;
        }
    }
    return ev;
}

unsigned pc_flame_drain_scorches(pc_flame_system_t *sys,
                                 pc_flame_scorch_t *out,
                                 unsigned max_out) {
    unsigned n = sys->scorch_count;

    if (n > max_out)
        n = max_out;
    if (n > 0u && out)
        dce_memcpy(out, sys->scorches, (size_t)n * sizeof(pc_flame_scorch_t));
    sys->scorch_count = 0u;
    return n;
}

void pc_flame_ignite_actor(pc_flame_system_t *sys,
                           unsigned actor_slot,
                           int attacker_slot,
                           const float pos[3],
                           float intensity) {
    pc_flame_burn_t *b;
    float clamped;

    if (actor_slot >= PC_FLAME_MAX_ACTORS)
        return;
    b = &sys->burns[actor_slot];
    clamped = shz_clampf(intensity, 0.25f, PC_FLAME_BURN_MAX_STACK);
    dce_memcpy(b->pos, pos, sizeof(b->pos));
    b->attacker = (int16_t)attacker_slot;
    if (!b->active) {
        b->active = 1u;
        b->time_left = PC_FLAME_BURN_DURATION_S;
        b->tick_accum = 0.0f;
        b->smoke_accum = FLAME_BURN_EMIT_INTERVAL_S;
        b->intensity = clamped;
        b->burnout_pending = 1u;
    } else {
        b->time_left = shz_fminf(PC_FLAME_BURN_MAX_TIME_S, b->time_left + 1.25f);
        b->intensity = shz_fminf(PC_FLAME_BURN_MAX_STACK, b->intensity + clamped * 0.35f);
        b->burnout_pending = 1u;
    }
}

void pc_flame_burn_set_pos(pc_flame_system_t *sys,
                           unsigned actor_slot,
                           const float pos[3]) {
    if (actor_slot >= PC_FLAME_MAX_ACTORS)
        return;
    if (!sys->burns[actor_slot].active)
        return;
    dce_memcpy(sys->burns[actor_slot].pos, pos, sizeof(sys->burns[actor_slot].pos));
}

void pc_flame_extinguish_actor(pc_flame_system_t *sys, unsigned actor_slot) {
    if (actor_slot >= PC_FLAME_MAX_ACTORS)
        return;
    dce_memset(&sys->burns[actor_slot], 0, sizeof(sys->burns[actor_slot]));
}

int pc_flame_actor_is_burning(const pc_flame_system_t *sys, unsigned actor_slot) {
    if (actor_slot >= PC_FLAME_MAX_ACTORS)
        return 0;
    return sys->burns[actor_slot].active ? 1 : 0;
}

static void flame_spawn_burn_puff(pc_flame_system_t *sys, const pc_flame_burn_t *b) {
    pc_flame_particle_t *p;
    float jx;
    float jy;
    float jz;

    p = flame_alloc(sys);
    jx = flame_rand_range(sys, -0.14f, 0.14f);
    jy = flame_rand_range(sys, -0.14f, 0.14f);
    jz = flame_rand_range(sys, 0.05f, 0.55f);
    p->kind = (uint8_t)PC_FLAME_KIND_BURN;
    p->flags |= (uint8_t)PC_FLAME_PFLAG_HAS_SMOKE;
    p->life = flame_rand_range(sys, FLAME_BURN_LIFE_LO, FLAME_BURN_LIFE_HI);
    p->base_scale = flame_rand_range(sys, 0.55f, 0.90f) * shz_fminf(1.35f, b->intensity);
    p->pos[0] = b->pos[0] + jx;
    p->pos[1] = b->pos[1] + jy;
    p->pos[2] = b->pos[2] + jz;
    p->vel[0] = flame_rand_range(sys, -0.25f, 0.25f);
    p->vel[1] = flame_rand_range(sys, -0.25f, 0.25f);
    p->vel[2] = flame_rand_range(sys, 0.45f, 1.15f);
}

unsigned pc_flame_step_burns(pc_flame_system_t *sys,
                             float dt,
                             pc_flame_burn_event_t *out_events,
                             unsigned max_events) {
    unsigned i;
    unsigned emitted = 0u;

    if (dt <= 0.0f)
        return 0u;
    for (i = 0u; i < PC_FLAME_MAX_ACTORS; i++) {
        pc_flame_burn_t *b = &sys->burns[i];
        if (!b->active)
            continue;
        b->time_left -= dt;
        b->tick_accum += dt;
        b->smoke_accum += dt;

        if (b->smoke_accum >= FLAME_BURN_EMIT_INTERVAL_S) {
            b->smoke_accum -= FLAME_BURN_EMIT_INTERVAL_S;
            flame_spawn_burn_puff(sys, b);
        }
        while (b->tick_accum >= PC_FLAME_BURN_TICK_S && b->time_left > 0.0f) {
            b->tick_accum -= PC_FLAME_BURN_TICK_S;
            if (out_events && emitted < max_events) {
                pc_flame_burn_event_t *e = &out_events[emitted++];
                dce_memcpy(e->pos, b->pos, sizeof(e->pos));
                e->damage = PC_FLAME_BURN_TICK_DMG * b->intensity;
                e->actor_slot = (uint16_t)i;
                e->attacker = b->attacker;
                e->is_burnout = 0u;
                e->pad[0] = 0u;
                e->pad[1] = 0u;
                e->pad[2] = 0u;
            }
        }
        if (b->time_left <= 0.0f) {
            if (b->burnout_pending && out_events && emitted < max_events) {
                pc_flame_burn_event_t *e = &out_events[emitted++];
                dce_memcpy(e->pos, b->pos, sizeof(e->pos));
                e->damage = PC_FLAME_BURN_BURNOUT_DMG;
                e->actor_slot = (uint16_t)i;
                e->attacker = b->attacker;
                e->is_burnout = 1u;
                e->pad[0] = 0u;
                e->pad[1] = 0u;
                e->pad[2] = 0u;
            }
            dce_memset(b, 0, sizeof(*b));
        }
    }
    return emitted;
}

static void flame_lerp_rgb(float out[3],
                           const float a[3],
                           const float b[3],
                           float t) {
    out[0] = shz_lerpf(a[0], b[0], t);
    out[1] = shz_lerpf(a[1], b[1], t);
    out[2] = shz_lerpf(a[2], b[2], t);
}

int pc_flame_eval_quad(const pc_flame_particle_t *p, pc_flame_quad_t *out) {
    static const float col_ignite[3] = { 0.55f, 0.78f, 1.00f };
    static const float col_core[3] = { 1.00f, 0.92f, 0.70f };
    static const float col_roar[3] = { 1.00f, 0.66f, 0.22f };
    static const float col_orange[3] = { 1.00f, 0.48f, 0.10f };
    static const float col_ember[3] = { 0.65f, 0.18f, 0.04f };
    static const float col_steam[3] = { 0.90f, 0.93f, 0.96f };
    static const float col_vent[3] = { 0.94f, 0.96f, 1.00f };
    float u;
    float f;
    float cf;
    int frame_i;

    if (!(p->flags & PC_FLAME_PFLAG_LIVE) || p->life <= FLAME_EPS)
        return 0;
    u = shz_saturatef(shz_divf(p->age, p->life));
    f = (float)(int32_t)p->frac * FLAME_INV_255;
    cf = (float)(int32_t)p->cfrac * FLAME_INV_255;

    dce_memcpy(out->pos, p->pos, sizeof(out->pos));
    out->rot = p->rot;
    out->kind = p->kind;
    out->first_person = (p->flags & PC_FLAME_PFLAG_FIRST_PERSON) ? 1u : 0u;
    frame_i = (int)shz_floorf(p->frame);
    if (frame_i < 0)
        frame_i = 0;
    while (frame_i >= (int)PC_FLAME_CLOUD_FRAMES)
        frame_i -= (int)PC_FLAME_CLOUD_FRAMES;
    out->sprite_frame = (uint8_t)frame_i;
    out->sheet = (uint8_t)PC_FLAME_SHEET_CLOUD_FIRE;
    out->pad[0] = 0u;
    out->pad[1] = 0u;

    if (p->kind == PC_FLAME_KIND_VENT) {
        /* Retail effe flamethrower_overheated: compact additive smoke white c generic (r=0.02..0.0625 wu). */
        float fade_in = shz_saturatef(u * 5.0f);
        float fade_out = shz_saturatef(1.0f - u);
        int vf = (int)(u * (float)(int)PC_FLAME_VENT_SPRITES);
        if (vf < 0)
            vf = 0;
        if (vf >= (int)PC_FLAME_VENT_SPRITES)
            vf = (int)PC_FLAME_VENT_SPRITES - 1;
        out->sprite_frame = (uint8_t)vf;
        out->sheet = (uint8_t)PC_FLAME_SHEET_VENT;
        out->half_size = shz_lerpf(0.018f, 0.056f, u) * p->base_scale;
        out->alpha = shz_fminf(fade_in, fade_out) * shz_lerpf(0.28f, 0.46f, cf);
        dce_memcpy(out->rgb, col_vent, sizeof(out->rgb));
        out->additive = 1u;
        out->stage = (uint8_t)PC_FLAME_STAGE_SMOKE;
        return out->alpha > 0.004f ? 1 : 0;
    }

    if (p->kind == PC_FLAME_KIND_STEAM) {
        /* Retail effe steam water flame: soft translucent smoke warthog gun wisps (alpha blend). */
        float fade_in = shz_saturatef(u * 3.5f);
        float fade_out = shz_saturatef((1.0f - u) * 1.4f);
        out->sheet = (uint8_t)PC_FLAME_SHEET_SMOKE_WISP;
        out->half_size = shz_lerpf(0.14f, 0.52f, u) * p->base_scale;
        out->alpha = shz_fminf(fade_in, fade_out) * shz_lerpf(0.42f, 0.65f, cf);
        dce_memcpy(out->rgb, col_steam, sizeof(out->rgb));
        out->additive = 0u;
        out->stage = (uint8_t)PC_FLAME_STAGE_SMOKE;
        return out->alpha > 0.004f ? 1 : 0;
    }

    if (u < FLAME_T_CORE) {
        float t = shz_divf(u, FLAME_T_CORE);
        out->stage = (uint8_t)PC_FLAME_STAGE_IGNITE;
        out->half_size = shz_lerpf(0.028f, 0.095f, t) * p->base_scale;
        out->alpha = shz_lerpf(0.14f, 0.38f, t);
        flame_lerp_rgb(out->rgb, col_ignite, col_core, t);
        out->additive = 1u;
        out->sheet = (uint8_t)PC_FLAME_SHEET_CLOUD_FIRE;
    } else if (u < FLAME_T_ROAR) {
        float t = shz_divf(u - FLAME_T_CORE, FLAME_T_ROAR - FLAME_T_CORE);
        out->stage = (uint8_t)PC_FLAME_STAGE_CORE;
        out->half_size = shz_lerpf(0.095f, 0.210f, t) * p->base_scale;
        out->alpha = shz_lerpf(0.36f, 0.46f, t) * shz_lerpf(0.88f, 1.12f, f);
        flame_lerp_rgb(out->rgb, col_core, col_roar, t);
        out->additive = 1u;
        out->sheet = (uint8_t)PC_FLAME_SHEET_CLOUD_FIRE;
    } else if (u < FLAME_T_ORANGE) {
        float t = shz_divf(u - FLAME_T_ROAR, FLAME_T_ORANGE - FLAME_T_ROAR);
        out->stage = (uint8_t)PC_FLAME_STAGE_ROAR;
        out->half_size = shz_lerpf(0.210f, 0.340f, t) * p->base_scale;
        out->alpha = shz_lerpf(0.42f, 0.26f, t);
        flame_lerp_rgb(out->rgb, col_roar, col_orange, t);
        out->additive = 1u;
        out->sheet = (uint8_t)PC_FLAME_SHEET_CLOUD_FIRE;
    } else if (u < FLAME_T_SMOKE) {
        /* Retail PC defoliant / fp_defoliant2: orange fire uses alpha blend so dark soot pockets stay crisp. */
        float t = shz_divf(u - FLAME_T_ORANGE, FLAME_T_SMOKE - FLAME_T_ORANGE);
        out->stage = (uint8_t)PC_FLAME_STAGE_ORANGE;
        out->additive = 0u;
        out->sheet = (uint8_t)PC_FLAME_SHEET_CLOUD_FIRE;
        if (p->flags & PC_FLAME_PFLAG_HAS_SMOKE) {
            out->half_size = shz_lerpf(0.340f, 0.480f, t) * p->base_scale;
            out->alpha = shz_lerpf(0.62f, 0.14f, t);
            flame_lerp_rgb(out->rgb, col_orange, col_ember, t);
        } else {
            out->half_size = shz_lerpf(0.340f, 0.420f, t) * p->base_scale;
            out->alpha = shz_lerpf(0.60f, 0.18f, t);
            flame_lerp_rgb(out->rgb, col_orange, col_ember, t);
        }
    } else {
        float t = shz_divf(u - FLAME_T_SMOKE, 1.0f - FLAME_T_SMOKE);
        out->stage = (uint8_t)PC_FLAME_STAGE_SMOKE;
        if (p->flags & PC_FLAME_PFLAG_HAS_SMOKE) {
            /* Retail fp_defoliant2 smoke: soft feathered wisp (smoke warthog gun), ultra-low alpha 0.12..0.22,
             * bell-faded smoothly in and out so there is never an abrupt dark pop. */
            float grey = shz_lerpf(0.14f, 0.30f, cf);
            float rise = shz_saturatef(t * 4.0f);
            float fall = shz_saturatef((1.0f - t) * 1.35f);
            out->half_size = shz_lerpf(0.480f, 0.720f, t) * p->base_scale;
            out->alpha = shz_fminf(rise, fall) * shz_lerpf(0.12f, 0.22f, cf);
            out->rgb[0] = grey;
            out->rgb[1] = grey;
            out->rgb[2] = grey;
            out->additive = 0u;
            out->sheet = (uint8_t)PC_FLAME_SHEET_SMOKE_WISP;
        } else {
            out->half_size = shz_lerpf(0.420f, 0.480f, t) * p->base_scale;
            out->alpha = shz_lerpf(0.14f, 0.0f, t);
            dce_memcpy(out->rgb, col_ember, sizeof(out->rgb));
            out->additive = 1u;
            out->sheet = (uint8_t)PC_FLAME_SHEET_CLOUD_FIRE;
        }
    }

    out->alpha = shz_saturatef(out->alpha);
    return out->alpha > 0.004f ? 1 : 0;
}

PC_FLAME_NOINLINE int pc_flame_eval_light(const pc_flame_system_t *sys,
                                          pc_flame_light_t *out) {
    shz_vec3_t sum_pos = shz_vec3_init(0.0f, 0.0f, 0.0f);
    float sum_w = 0.0f;
    unsigned i;
    shz_sincos_t fl1;
    shz_sincos_t fl2;
    float flicker;
    float norm;

    dce_memset(out, 0, sizeof(*out));
    for (i = 0u; i < PC_FLAME_MAX_PARTICLES; i++) {
        const pc_flame_particle_t *p = &sys->particles[i];
        float u;
        float w;

        if (!(p->flags & PC_FLAME_PFLAG_LIVE) || p->life <= FLAME_EPS)
            continue;
        if (p->kind == PC_FLAME_KIND_STEAM || p->kind == PC_FLAME_KIND_VENT)
            continue;
        u = shz_saturatef(shz_divf(p->age, p->life));
        if (u >= FLAME_T_SMOKE)
            continue;
        w = shz_saturatef(1.0f - shz_divf(u, FLAME_T_SMOKE));
        if (p->kind == PC_FLAME_KIND_CLING)
            w *= 0.85f;
        sum_pos = shz_vec3_add(sum_pos, shz_vec3_scale(flame_vec_load(p->pos), w));
        sum_w += w;
    }

    for (i = 0u; i < PC_FLAME_MAX_ACTORS; i++) {
        const pc_flame_burn_t *b = &sys->burns[i];
        float w;

        if (!b->active)
            continue;
        w = 1.6f * b->intensity;
        sum_pos = shz_vec3_add(sum_pos, shz_vec3_scale(flame_vec_load(b->pos), w));
        sum_w += w;
    }

    if (sum_w <= FLAME_EPS) {
        if (!sys->pilot.active)
            return 0;
        /* Un-premultiplied normalized RGB + scalar intensity (level.c multiplies fl.rgb * fl.intensity once). */
        dce_memcpy(out->pos, sys->pilot.pos, sizeof(out->pos));
        out->rgb[0] = 0.25f;
        out->rgb[1] = 0.48f;
        out->rgb[2] = 0.92f;
        out->radius = FLAME_PILOT_LIGHT_RADIUS;
        out->intensity = 0.22f;
        out->active = 1u;
        return 1;
    }

    fl1 = shz_sincosf(sys->clock_s * 23.0f);
    fl2 = shz_sincosf(sys->clock_s * 37.0f);
    flicker = 0.88f + 0.08f * fl1.sin + 0.04f * fl2.cos;
    norm = shz_saturatef(sum_w * 0.08f);

    flame_vec_store(out->pos, shz_vec3_scale(sum_pos, shz_invf(sum_w)));
    out->intensity = shz_lerpf(0.55f, 1.00f, norm) * flicker;
    out->radius = shz_lerpf(FLAME_LIGHT_MIN_RADIUS, FLAME_LIGHT_MAX_RADIUS, norm) * flicker;
    /* Normalized warm golden-orange color (weapons\flamethrower\effects\burning ligh); caller scales by intensity. */
    out->rgb[0] = FLAME_LIGHT_BASE_R;
    out->rgb[1] = shz_lerpf(0.66f, FLAME_LIGHT_BASE_G, flicker);
    out->rgb[2] = FLAME_LIGHT_BASE_B;
    out->active = 1u;
    return 1;
}
