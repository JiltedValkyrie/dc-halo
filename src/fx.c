#include "fx.h"
#include "fx_trail.h"

#include <math.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "dce_exp.h"
#include "dce_mem.h"

static void particle_kill(fx_t *fx, fx_particle_t *p);
static int emitter_particle_step(fx_t *fx, fx_particle_t *p, float dt);

/* Sheet tags and sprite rectangles are from assets_build/a10/bitmaps.json (the first sequence of each Halo particle bitmap):
 * flash h generic muzzle, sparks impact, smoke cloud, fire cloud, plasma burn (the one black explosion scorch). */
static uint32_t sheet_tag[FX_SHEETS] = { 1323, 1254, 84, 83, 1646, 2606, 2536 };   /* a10 (the needle: a30's); tag indices differ per map: fx_set_sheet_tag */
static const float sprite_uv[FX_SHEETS][FX_VARIANTS][4] = {
    { { 0.0f, 0.40625f, 0.390625f, 0.8046875f }, { 0.0f, 0.0f, 0.390625f, 0.3984375f }, { 0.390625f, 0.0f, 0.78125f, 0.3984375f } },
    { { 0.5625f, 0.0f, 0.96875f, 0.40625f }, { 0.0f, 0.0f, 0.53125f, 0.5f }, { 0.0f, 0.5f, 0.453125f, 0.9375f } },
    { { 0.0f, 0.78125f, 0.14453125f, 0.921875f }, { 0.734375f, 0.78125f, 0.875f, 0.91796875f }, { 0.4375f, 0.78125f, 0.578125f, 0.921875f } },
    { { 0.703125f, 0.84375f, 0.84375f, 0.984375f }, { 0.0f, 0.0f, 0.140625f, 0.140625f }, { 0.140625f, 0.0f, 0.28125f, 0.140625f } },
    { { 0.0f, 0.0f, 0.5f, 0.5f }, { 0.0f, 0.0f, 0.5f, 0.5f }, { 0.0f, 0.0f, 0.5f, 0.5f } },
    { { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } },   /* needler contrail: the whole map */
};

/* VIDEO presets: visible count, life, decay (seconds). OpenCE keeps a stamp until lifetime then fades over decay_time
 * (decals.c decal_update); lifetime 0 stays forever. Dreamcast caps the pool and uses a finite life. */
static const unsigned decal_cap_by_quality[FX_DECAL_QUALITY_COUNT] = { 24, 64, 128 };
static const float decal_life_by_quality[FX_DECAL_QUALITY_COUNT] = { 8.0f, 22.0f, 45.0f };
static const float decal_decay_by_quality[FX_DECAL_QUALITY_COUNT] = { 2.0f, 5.0f, 10.0f };
#define FX_DECAL_BLAST 0.40f
#define FX_DECAL_BLAST_MIN 0.35f
#define FX_DECAL_BLAST_MAX 1.80f

static float frand(fx_t *fx) {   /* 0..1 */
    uint32_t x = fx->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    fx->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static float frange(fx_t *fx, float lo, float hi) { return shz_lerpf(lo, hi, frand(fx)); }

void fx_init(fx_t *fx) {
    dce_memset(fx, 0, sizeof(*fx));
    fx->rng = 0x9e3779b9u;
    fx->cap = FX_MAX;
    fx_set_decal_quality(fx, 1);   /* Balanced */
}

void fx_set_decal_quality(fx_t *fx, int level) {
    if (level < 0)
        level = 0;
    if (level >= FX_DECAL_QUALITY_COUNT)
        level = FX_DECAL_QUALITY_COUNT - 1;
    fx->decal_quality = (uint8_t)level;
    fx->decal_cap = decal_cap_by_quality[level];
    for (unsigned i = fx->decal_cap; i < FX_DECAL_MAX; i++)
        fx->d[i].live = 0;
    if (fx->decal_next >= fx->decal_cap)
        fx->decal_next = 0;
}

static float gravity_scale = 1.0f;
static float spark_scale = 1.0f;
void fx_set_spark_scale(float scale) { spark_scale = scale > 0.0f && scale <= 1.0f ? scale : 1.0f; }
void fx_set_gravity_scale(float scale) { gravity_scale = scale > 0.0f && scale < 16.0f ? scale : 1.0f; }

void fx_set_cap(fx_t *fx, unsigned cap) {
    fx->cap = cap < 1 ? 1 : cap > FX_MAX ? FX_MAX : cap;
    for (unsigned i = fx->cap; i < FX_MAX; i++)
        if (fx->p[i].live)
            particle_kill(fx, &fx->p[i]);
    if (fx->next >= fx->cap)
        fx->next = 0;
}

unsigned fx_live(const fx_t *fx) {
    unsigned n = 0;
    for (int i = 0; i < FX_MAX; i++)
        n += fx->p[i].live;
    return n;
}

unsigned fx_decal_live(const fx_t *fx) {
    unsigned n = 0;
    for (unsigned i = 0; i < FX_DECAL_MAX; i++)
        n += fx->d[i].live;
    return n;
}

float fx_decal_fade(const fx_decal_t *d) {
    if (!d->live)
        return 0.0f;
    if (d->life <= 0.0f)
        return 1.0f;   /* OpenCE: lifetime 0 never expires */
    float remain = d->life - d->age;
    if (remain <= 0.0f)
        return 0.0f;
    if (d->decay > 0.0f && remain < d->decay)
        return remain / d->decay;
    return 1.0f;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A new particle takes the first free slot from the ring cursor on, below cap. When every slot below cap is live, the new particle is dropped and NULL
 * comes back: OpenCE effects/particles.c particle_new :882-885 (datum_new returns NONE, the particle is not made, the old ones live out their lifetimes).
 * DEPARTURE: the pool is FX_MAX particles (the Dreamcast's memory); OpenCE's pool is larger. Every caller makes nothing through a NULL. */
#endif
static fx_particle_t *spawn(fx_t *fx, unsigned sheet, unsigned flags, const float pos[3], float life, float size0, float size1) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const unsigned cap = fx->cap ? fx->cap : 1u;   /* cap 0: a pool zeroed without fx_init, slot 0 only */
    unsigned slot = cap;
    for (unsigned k = 0; k < cap && slot == cap; k++) {
        const unsigned c = (fx->next + k) % cap;
        if (!fx->p[c].live)
            slot = c;
    }
    if (slot == cap)
        return NULL;
    fx_particle_t *p = &fx->p[slot];
    fx->next = (slot + 1) % cap;
#else
    fx_particle_t *p = &fx->p[fx->next];
    fx->next = fx->cap ? (fx->next + 1) % fx->cap : 0;   /* cap 0: a pool zeroed without fx_init, slot 0 only */
    if (p->live)
        particle_kill(fx, p);   /* the oldest is recycled: an emitter's live count drops */
#endif
    dce_memset(p, 0, sizeof(*p));
    dce_memcpy(p->pos, pos, sizeof(p->pos));
    p->life = life;
    p->size0 = size0;
    p->size1 = size1;
    p->sheet = (uint8_t)sheet;
    p->variant = (uint8_t)(frand(fx) * FX_VARIANTS) % FX_VARIANTS;
    p->flags = (uint8_t)flags;
    p->rot = frand(fx) * 6.2831853f;
    p->rgb[0] = p->rgb[1] = p->rgb[2] = 1.0f;
    p->alpha = 1.0f;
    p->live = 1;
    return p;
}

fx_particle_t *fx_spawn_sprite(fx_t *fx, uint32_t tag, unsigned bitmap, const float uv[4], unsigned flags, const float pos[3], float life,
                               float size0, float size1) {
    fx_particle_t *p = spawn(fx, 0, flags, pos, life, size0, size1);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!p)
        return NULL;
#endif
    p->tag = tag;
    p->bitmap = (uint8_t)bitmap;
    dce_memcpy(p->uv, uv, sizeof(p->uv));
    return p;
}

static void tint(fx_particle_t *p, float r, float g, float b) { p->rgb[0] = r; p->rgb[1] = g; p->rgb[2] = b; }

/* random unit-ish vector in a cone of half-width spread around axis n (not normalised exactly: it only drives particles) */
static void cone(fx_t *fx, const float n[3], float spread, float speed, float out[3]) {
    for (int k = 0; k < 3; k++)
        out[k] = (n[k] + frange(fx, -spread, spread)) * speed;
}

/* The muzzle flash (the firing effect's flash h / flash c generic muzzle): one bright flash for
 * about 3 frames at 30 Hz and a puff behind it. The 'fire bullet' effect's flashes run r 0.07 to
 * 0.185 with a centre flash r 0.05 to 0.08 (effe events 0-3): the petal is r 0.06 to 0.11 and a
 * white core r 0.022 to 0.014 sits on it, both additive; plasma keeps its core a little longer.
 * The campaign draws the petal and the core with the weapon's own flash sprite when it has one,
 * else with the resident flash sheet. */
#define FX_MUZZLE_LIFE 0.07f          /* s, the petal and a bullet's core */
#define FX_MUZZLE_PLASMA_CORE 0.15f   /* s, a plasma bolt's core */
#define FX_AI_FLASH_R0 0.047f         /* wu, an AI shot's flash: 2/3 of the first person petal */
#define FX_AI_FLASH_R1 0.067f
/* The muzzle flash's size share: 1.0 the tag's size; less while the bloom adds its own glow. */
static float flash_scale = 1.0f;
void fx_set_flash_scale(float scale) {
    flash_scale = scale > 0.0f && scale <= 1.0f ? scale : 1.0f;
}
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void fx_muzzle(fx_t *fx, const float pos[3], int plasma) {
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE | FX_FP, pos, FX_MUZZLE_LIFE,
                             FX_MUZZLE_PETAL0, FX_MUZZLE_PETAL1);
    if (f) {
        f->spin = frange(fx, -4.0f, 4.0f);
        if (plasma)
            tint(f, 0.45f, 0.7f, 1.0f);
        else
            tint(f, 1.0f, 0.85f, 0.55f);
    }
    const float core_life = plasma ? FX_MUZZLE_PLASMA_CORE : FX_MUZZLE_LIFE;
    fx_particle_t *core = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE | FX_FP, pos, core_life,
                                FX_MUZZLE_CORE, FX_MUZZLE_CORE1);
    if (core && plasma)
        tint(core, 0.85f, 0.95f, 1.0f);
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, 0.45f, 0.012f, 0.04f);
    if (s) {
        s->vel[2] = 0.08f;
        s->drag = 2.0f;
        tint(s, 0.55f, 0.55f, 0.55f);
    }
}

/* The campaign AI shot's muzzle flash: one additive flash quad, the player's flash without its
 * smoke. Warm for a hitscan gun, blue for a plasma bolt. FIREFIGHT keeps fx_enemy_flash. */
void fx_ai_flash(fx_t *fx, const float pos[3], int plasma) {
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, FX_MUZZLE_LIFE,
                             FX_AI_FLASH_R0, FX_AI_FLASH_R1);
    if (!f)
        return;
    f->spin = frange(fx, -4.0f, 4.0f);
    if (plasma)
        tint(f, 0.4f, 0.65f, 1.0f);
    else
        tint(f, 1.0f, 0.85f, 0.55f);
}
#else
/* A tag's sprite takes the place of the particle's sheet; NULL keeps the sheet. */
static void sprite_on(fx_particle_t *p, const fx_sprite_t *sprite) {
    if (!sprite)
        return;
    p->tag = sprite->tag;
    p->bitmap = sprite->bitmap;
    dce_memcpy(p->uv, sprite->uv, sizeof(p->uv));
}

void fx_muzzle_sprite(fx_t *fx, const float pos[3], int plasma, const fx_sprite_t *sprite) {
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE | FX_FP, pos, FX_MUZZLE_LIFE,
                             FX_MUZZLE_PETAL0 * flash_scale, FX_MUZZLE_PETAL1 * flash_scale);
    sprite_on(f, sprite);
    f->spin = frange(fx, -4.0f, 4.0f);
    if (plasma)
        tint(f, 0.45f, 0.7f, 1.0f);
    else
        tint(f, 1.0f, 0.85f, 0.55f);
    const float core_life = plasma ? FX_MUZZLE_PLASMA_CORE : FX_MUZZLE_LIFE;
    fx_particle_t *core = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE | FX_FP, pos, core_life,
                                FX_MUZZLE_CORE * flash_scale, FX_MUZZLE_CORE1 * flash_scale);
    sprite_on(core, sprite);
    if (plasma)
        tint(core, 0.85f, 0.95f, 1.0f);
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, 0.45f, 0.012f, 0.04f);
    s->vel[2] = 0.08f;
    s->drag = 2.0f;
    tint(s, 0.55f, 0.55f, 0.55f);
}

void fx_muzzle(fx_t *fx, const float pos[3], int plasma) {
    fx_muzzle_sprite(fx, pos, plasma, NULL);
}

void fx_ai_flash_sprite(fx_t *fx, const float pos[3], int plasma, const fx_sprite_t *sprite) {
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, FX_MUZZLE_LIFE,
                             FX_AI_FLASH_R0 * flash_scale, FX_AI_FLASH_R1 * flash_scale);
    sprite_on(f, sprite);
    f->spin = frange(fx, -4.0f, 4.0f);
    if (plasma)
        tint(f, 0.4f, 0.65f, 1.0f);
    else
        tint(f, 1.0f, 0.85f, 0.55f);
}

void fx_ai_flash(fx_t *fx, const float pos[3], int plasma) {
    fx_ai_flash_sprite(fx, pos, plasma, NULL);
}
#endif

void fx_enemy_flash(fx_t *fx, const float pos[3], int plasma) {
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.12f, 0.34f, 0.14f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (f) {
        f->spin = frange(fx, -4.0f, 4.0f);
        if (plasma) tint(f, 0.4f, 0.65f, 1.0f); else tint(f, 1.0f, 0.7f, 0.3f);
    }
#else
    f->spin = frange(fx, -4.0f, 4.0f);
    if (plasma) tint(f, 0.4f, 0.65f, 1.0f); else tint(f, 1.0f, 0.7f, 0.3f);
#endif
    fx_particle_t *core = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.08f, 0.15f, 0.05f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (core) tint(core, 1.0f, 1.0f, 1.0f);
#else
    tint(core, 1.0f, 1.0f, 1.0f);
#endif
}

void (*fx_decal_hook)(const float pos[3], const float normal[3], int blood);

void fx_decal(fx_t *fx, const float pos[3], const float normal[3], float radius) {
    fx_decal_rot(fx, pos, normal, radius, fx_decal_angle(fx));   /* OpenCE random rotation unless the tag sets no_random_rotation */
}

float fx_decal_angle(fx_t *fx) { return frand(fx) * 6.2831853f; }

float fx_blast_decal_radius(float radius) {
    float burn = radius * FX_DECAL_BLAST;
    if (burn < FX_DECAL_BLAST_MIN)
        burn = FX_DECAL_BLAST_MIN;
    if (burn > FX_DECAL_BLAST_MAX)
        burn = FX_DECAL_BLAST_MAX;
    return burn;
}

void fx_decal_rot(fx_t *fx, const float pos[3], const float normal[3], float radius, float rot) {
    if (fx_decal_hook) fx_decal_hook(pos, normal, 0);
    unsigned cap = fx->decal_cap ? fx->decal_cap : 1;
    if (cap > FX_DECAL_MAX)
        cap = FX_DECAL_MAX;
    fx_decal_t *d = &fx->d[fx->decal_next % cap];
    fx->decal_next = (fx->decal_next + 1) % cap;
    dce_memset(d, 0, sizeof(*d));
    dce_memcpy(d->pos, pos, sizeof(d->pos));
    float nx = normal[0], ny = normal[1], nz = normal[2];
    float len2 = shz_vec3_magnitude_sqr(shz_vec3_init(nx, ny, nz));
    if (len2 < 1.0e-8f) {
        nx = 0.0f; ny = 0.0f; nz = 1.0f;
    } else {
        float inv = shz_inv_sqrtf(len2);
        nx *= inv; ny *= inv; nz *= inv;
    }
    d->n[0] = nx; d->n[1] = ny; d->n[2] = nz;
    d->radius = radius > 0.01f ? radius : 0.01f;
    d->rot = rot;
    unsigned q = fx->decal_quality;
    if (q >= FX_DECAL_QUALITY_COUNT)
        q = 1;
    d->life = decal_life_by_quality[q];
    d->decay = decal_decay_by_quality[q];
    d->live = 1;
}

void fx_blood_decal(fx_t *fx, const float pos[3], const float normal[3], float radius, const float rgb[3]) {
    fx_decal(fx, pos, normal, radius);
    unsigned cap = fx->decal_cap ? fx->decal_cap : 1;
    if (cap > FX_DECAL_MAX)
        cap = FX_DECAL_MAX;
    fx_decal_t *d = &fx->d[(fx->decal_next + cap - 1) % cap];   /* the slot fx_decal just filled */
    d->blood = 1;
    for (int k = 0; k < 3; k++)
        d->rgb[k] = (uint8_t)(shz_clampf(rgb[k], 0.0f, 1.0f) * 255.0f + 0.5f);
}

void fx_flame_decal_rot(fx_t *fx, const float pos[3], const float normal[3], float radius, float rot) {
    fx_decal_rot(fx, pos, normal, radius, rot);
    unsigned cap = fx->decal_cap ? fx->decal_cap : 1;
    if (cap > FX_DECAL_MAX)
        cap = FX_DECAL_MAX;
    fx_decal_t *d = &fx->d[(fx->decal_next + cap - 1) % cap];
    d->blood = 2;
    d->life = 100.0f;
    d->decay = 20.0f;
}

void fx_impact(fx_t *fx, const float pos[3], const float normal[3]) {
    fx_impact_ex(fx, pos, normal, 1);
}

void fx_impact_ex(fx_t *fx, const float pos[3], const float normal[3], int decal) { fx_impact_r(fx, pos, normal, decal ? FX_DECAL_BULLET : 0.0f); }
void fx_impact_r(fx_t *fx, const float pos[3], const float normal[3], float decal_radius) {
    if (decal_radius > 0.0f) fx_decal(fx, pos, normal, decal_radius);
    for (int i = 0; i < 4; i++) {
        fx_particle_t *p = spawn(fx, FX_SHEET_SPARK, FX_ADDITIVE, pos, frange(fx, 0.18f, 0.32f), 0.010f * spark_scale, 0.004f * spark_scale);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, normal, 0.7f, frange(fx, 0.25f, 0.7f), p->vel);
        p->grav = 3.2f;
        p->drag = 1.0f;
        if (spark_scale < 1.0f) tint(p, 1.0f, 0.55f, 0.22f);   /* FIREFIGHT: orange-red, not the yellow of an ammo box's light shaft */
        else tint(p, 1.0f, 0.78f, 0.38f);
    }
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, 0.5f, 0.015f, 0.05f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (s) {
        cone(fx, normal, 0.2f, 0.06f, s->vel);
        s->drag = 2.5f;
        s->spin = frange(fx, -1.0f, 1.0f);
        tint(s, 0.5f, 0.46f, 0.4f);
    }
#else
    cone(fx, normal, 0.2f, 0.06f, s->vel);
    s->drag = 2.5f;
    s->spin = frange(fx, -1.0f, 1.0f);
    tint(s, 0.5f, 0.46f, 0.4f);
#endif
}

void fx_blood_spatter(fx_t *fx, const float pos[3], const float dir[3], const float rgb[3], unsigned bursts, float burst_radius,
                      unsigned trails, float trail_radius, float trail_speed, float trail_life) {
    const unsigned most = fx->cap / 8u;
    if (trails > most)
        trails = most;
    for (unsigned i = 0; i < bursts; i++) {   /* the mists: OpenCE lifespans 0.16-0.34 s, no gravity */
        fx_particle_t *p = spawn(fx, FX_SHEET_SMOKE, 0, pos, frange(fx, 0.16f, 0.34f), burst_radius * 0.6f, burst_radius);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, dir, 0.4f, frange(fx, 0.05f, 0.2f), p->vel);
        p->drag = 3.0f;
        p->spin = frange(fx, -2.0f, 2.0f);
        tint(p, rgb[0], rgb[1], rgb[2]);
    }
    for (unsigned i = 0; i < trails; i++) {   /* the drops: thrown out along the round, falling (point_physics gravity) */
        fx_particle_t *p = spawn(fx, FX_SHEET_SMOKE, 0, pos, trail_life * frange(fx, 0.8f, 1.0f), trail_radius, trail_radius * 0.5f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, dir, 0.5f, trail_speed * frange(fx, 0.5f, 1.0f), p->vel);
        p->grav = 3.2f;
        p->drag = 0.5f;
        tint(p, rgb[0] * 0.8f, rgb[1] * 0.8f, rgb[2] * 0.8f);
    }
}

void fx_trail(fx_t *fx, const float pos[3]) {
    const float life = fx_trail_life(fx->cap);   /* the PARTICLES tier: fx->cap is the pool size set by level.c fx_set_cap(particle_cap) */
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, life, 0.012f, 0.04f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!s)
        return;
#endif
    s->alpha = fx_trail_alpha(life);
    s->drag = 2.0f;
    s->spin = frange(fx, -1.0f, 1.0f);
    tint(s, 0.62f, 0.6f, 0.58f);
}

#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
void fx_trail_sprite(fx_t *fx, const float pos[3], const fx_sprite_t *sprite, int additive) {
    fx_trail(fx, pos);
    if (!sprite)
        return;
    const unsigned last = fx->cap ? (fx->next + fx->cap - 1u) % fx->cap : 0u;
    fx_particle_t *s = &fx->p[last];
    sprite_on(s, sprite);
    if (!additive)
        return;
    s->flags |= FX_ADDITIVE;
    for (int k = 0; k < 3; k++)
        s->rgb[k] *= s->alpha;   /* additive ignores alpha: the puff's opacity scales its colour */
}
#endif

void fx_weapon_vent(fx_t *fx, const float pos[3]) {
    fx_particle_t *p = spawn(fx, FX_SHEET_VENT, FX_ADDITIVE | FX_FADE_TIMES, pos, 0.433333f, 0.02f, 0.0625f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!p)
        return;
#endif
    p->fade_out = 0.866667f;
    p->variant = 0;
    p->vel[2] = 0.12f;
    tint(p, 0.8f, 0.9f, 1.0f);
}

void fx_explosion(fx_t *fx, const float pos[3], float radius) {
    fx_explosion_ex(fx, pos, radius, 1);
}

void fx_plasma_impact(fx_t *fx, const float pos[3], const float normal[3], float r, float g, float b) {
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.10f, 0.05f, 0.22f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (f)
        tint(f, r, g, b);
#else
    tint(f, r, g, b);
#endif
    for (int i = 0; i < 5; i++) {
        fx_particle_t *p = spawn(fx, FX_SHEET_SPARK, FX_ADDITIVE, pos, frange(fx, 0.18f, 0.32f), 0.02f, 0.012f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, normal, 0.9f, frange(fx, 0.8f, 1.8f), p->vel);
        p->grav = 3.2f;
        p->drag = 1.0f;
        tint(p, r, g, b);
    }
}

void fx_smoke_plume(fx_t *fx, const float pos[3], float radius) {
    static const float up[3] = { 0, 0, 1 };
    fx_particle_t *p = spawn(fx, FX_SHEET_SMOKE, 0, pos, frange(fx, 0.9f, 1.4f), radius * 0.25f, radius);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!p)
        return;
#endif
    cone(fx, up, 0.35f, 0.6f, p->vel);
    p->drag = 1.0f;
    p->spin = frange(fx, -1.0f, 1.0f);
    tint(p, 0.22f, 0.21f, 0.2f);
}

void fx_explosion_ex(fx_t *fx, const float pos[3], float radius, int decal) {
    static const float up[3] = { 0, 0, 1 };
    fx_explosion_at(fx, pos, radius, decal ? pos : NULL, up);   /* the old scorch: at the blast centre, lying flat */
}

void fx_explosion_at(fx_t *fx, const float pos[3], float radius, const float decal_at[3], const float decal_n[3]) {
    static const float up[3] = { 0, 0, 1 };
    if (decal_at) fx_decal(fx, decal_at, decal_n, fx_blast_decal_radius(radius));
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.12f, radius * 0.3f, radius * 0.7f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (f)
        tint(f, 1.0f, 0.9f, 0.7f);
#else
    tint(f, 1.0f, 0.9f, 0.7f);
#endif
    for (int i = 0; i < 6; i++) {   /* fireball puffs */
        float off[3];
        for (int k = 0; k < 3; k++)
            off[k] = pos[k] + frange(fx, -0.2f, 0.2f) * radius;
        fx_particle_t *p = spawn(fx, FX_SHEET_FIRE, FX_ADDITIVE, off, frange(fx, 0.3f, 0.55f), radius * 0.18f, radius * 0.5f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, up, 0.9f, radius * 0.5f, p->vel);
        p->drag = 3.0f;
        p->spin = frange(fx, -2.0f, 2.0f);
        tint(p, 1.0f, 0.65f, 0.3f);
    }
    for (int i = 0; i < 6; i++) {   /* smoke after the fire */
        float off[3];
        for (int k = 0; k < 3; k++)
            off[k] = pos[k] + frange(fx, -0.25f, 0.25f) * radius;
        fx_particle_t *p = spawn(fx, FX_SHEET_SMOKE, 0, off, frange(fx, 0.9f, 1.6f), radius * 0.2f, radius * 0.6f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, up, 0.6f, radius * 0.3f, p->vel);
        p->drag = 1.5f;
        p->spin = frange(fx, -1.0f, 1.0f);
        tint(p, 0.35f, 0.33f, 0.32f);
    }
}

/* OpenCE projectile_detonate :1431-1447, the `needle detonate` effect of a needler needle that goes off alone (no super combine): one flash, 5-8 spike
 * debris, smoke, and a scorch when decal (level.c: the point is on the structure). Approximation: the debris is the spark sheet in a dark teal (the CE
 * bitmap is near-black with pale cyan highlights, not in the pool); the flash and smoke take the middle of the tag's tints; the scorch is FX_NEEDLE_DECAL
 * (the tag's decal radius 2 is not read as wu). Debris speed 1-2 wu/s and the lifetimes are the tag's values. Tiers: the lowest pool (cap 32) makes 6 spikes and
 * one smoke puff, about 8 particles; the others 5-8 spikes and two puffs. Every particle takes a pool slot (fx_set_cap); a full pool drops it. */
void fx_needle_detonate(fx_t *fx, const float pos[3], const float normal[3], int decal) { fx_needle_detonate_r(fx, pos, normal, decal ? FX_NEEDLE_DECAL : 0.0f); }
void fx_needle_detonate_r(fx_t *fx, const float pos[3], const float normal[3], float decal_radius) {
    static const float up[3] = { 0, 0, 1 };
    const int lowest = fx->cap <= 32;
    if (decal_radius > 0.0f) fx_decal(fx, pos, normal, decal_radius);   /* the surface it stuck to (level.c: -the direction it struck); the debris still throws up */
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.12f, 0.05f, 0.10f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (f) {
        f->spin = frange(fx, -4.0f, 4.0f);
        tint(f, 1.0f, 0.90f, 0.17f);   /* the tag's flash: lower (1, 0.863, 0.310), upper (1, 0.929, 0.035) */
    }
#else
    f->spin = frange(fx, -4.0f, 4.0f);
    tint(f, 1.0f, 0.90f, 0.17f);   /* the tag's flash: lower (1, 0.863, 0.310), upper (1, 0.929, 0.035) */
#endif
    unsigned spikes = lowest ? 6u : 5u + (unsigned)(frand(fx) * 4.0f);
    if (spikes > 8u) spikes = 8u;
    for (unsigned i = 0; i < spikes; i++) {   /* `needler spike debris`: velocity 1 to 2, cone 90 degrees, radius 0.015 to 0.075 wu */
        const float r = frange(fx, 0.015f, 0.035f);
        fx_particle_t *p = spawn(fx, FX_SHEET_SPARK, 0, pos, frange(fx, 0.3f, 0.5f), r, r * 0.5f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!p)
            continue;
#endif
        cone(fx, up, 1.0f, frange(fx, 1.0f, 2.0f), p->vel);
        p->grav = 3.2f;
        p->drag = 1.0f;
        p->spin = frange(fx, -2.0f, 2.0f);
        tint(p, 0.2f, 0.3f, 0.33f);
    }
    const unsigned puffs = lowest ? 1u : 2u;   /* `smoke impact` 8 to 12 in the tag: a few puffs, drifting up */
    for (unsigned i = 0; i < puffs; i++) {
        fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, frange(fx, 0.9f, 1.3f), 0.02f, 0.09f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!s)
            continue;
#endif
        cone(fx, up, 0.3f, 0.15f, s->vel);
        s->drag = 1.5f;
        s->spin = frange(fx, -1.0f, 1.0f);
        tint(s, 0.25f, 0.24f, 0.26f);
    }
}

void fx_update(fx_t *fx, float dt) {
    for (int i = 0; i < FX_MAX; i++) {
        fx_particle_t *p = &fx->p[i];
        if (!p->live)
            continue;
        p->age += dt;
        if (!p->tag && p->sheet == FX_SHEET_VENT) p->variant = (uint8_t)(p->age * 30.0f);
        if (p->age >= p->life) {
            particle_kill(fx, p);
            continue;
        }
        if (p->emitter_type && !emitter_particle_step(fx, p, dt))
            continue;
        float keep;
        if (p->drag_k > 0.0f) {   /* OpenCE point_physics.c :143-176: t = dt * friction r^2 / (mass/r^3 r^3), wind 0 */
            float r = fx_size(p);
            float t = r > 1.0e-4f ? dt * p->drag_k / r : 1.0f;
            keep = 1.0f - (t > 1.0f ? 1.0f : t);
        } else {
            keep = 1.0f - p->drag * dt;
            if (keep < 0.0f)
                keep = 0.0f;
        }
        p->vel[2] -= p->grav * gravity_scale * dt;
        for (int k = 0; k < 3; k++) {
            p->vel[k] *= keep;
            p->pos[k] += p->vel[k] * dt;
        }
        p->rot += p->spin * dt;
    }
    for (unsigned i = 0; i < FX_DECAL_MAX; i++) {
        fx_decal_t *d = &fx->d[i];
        if (!d->live)
            continue;
        d->age += dt;
        if (d->life > 0.0f && d->age >= d->life)
            d->live = 0;
    }
}

void fx_set_sheet_tag(unsigned sheet, uint32_t tag) { if (sheet < FX_SHEETS) sheet_tag[sheet] = tag; }

uint32_t fx_sheet_tag(unsigned sheet) { return sheet < FX_SHEETS ? sheet_tag[sheet] : 0; }

void fx_sprite_uv(unsigned sheet, unsigned variant, float uv[4]) {
    if (sheet == FX_SHEET_VENT) {
        /* Halo smoke white c generic, sequence 0; 12 cells at 30 fps. */
        static const uint8_t cells[12][2] = {{2,1},{0,0},{1,0},{2,0},{2,2},{1,3},{2,3},{0,2},{1,2},{0,1},{1,1},{0,3}};
        unsigned frame = variant < 12 ? variant : 11;
        uv[0] = cells[frame][0] * 0.265625f; uv[1] = cells[frame][1] * 0.21875f;
        uv[2] = uv[0] + 0.265625f; uv[3] = uv[1] + 0.2109375f;
        return;
    }
    if (sheet >= FX_SHEETS) sheet = 0;
    if (variant >= FX_VARIANTS) variant = 0;
    dce_memcpy(uv, sprite_uv[sheet][variant], sizeof(float) * 4);
}

float fx_fade(const fx_particle_t *p) {
    if (p->flags & FX_FADE_TIMES) {   /* OpenCE render_particles.c :344-355 */
        float f = 1.0f, remain = p->life - p->age;
        if (remain <= 0.0f)
            return 0.0f;
        if (p->fade_in > 0.0f && p->age < p->fade_in)
            f = p->age / p->fade_in;
        if (p->fade_out > 0.0f && remain < p->fade_out)
            f *= remain / p->fade_out;
        return f;
    }
    float f = 1.0f - p->age / p->life;
    return f < 0.0f ? 0.0f : f;
}

float fx_size(const fx_particle_t *p) {
    float t = p->age / p->life;
    return p->size0 + (p->size1 - p->size0) * (t > 1.0f ? 1.0f : t);
}

/* ---- Attachment emitters (CE fidelity plan Phase B1). OpenCE sources under <OpenCE checkout>/source:
 *   effects/particle_systems.c   particle_system_new_attached :441-517 (attached lighting white :500), particle_system_initialize :546-610,
 *                                particle_system_new_particles :659-826, creation default / explosion / jet :637-647 :949-1047,
 *                                particle_system_update :1085-1425
 *   effects/effects.c            effect_new_looping :951-1016, effect_update :2182-2468 (event timing, skip rule :2380-2389: event 0 is never
 *                                rolled), effect_generate_particles :1900-2180, effect_set_event :2816-2845, effect_stop :1255-1291,
 *                                effect_evaluate_function_integral :2666-2715
 *   effects/particles.c          particle_new :810-1002, particle_get_radius :366-375, sequences and frames :467-629, particles_update :1004-1063
 *   render/render_particles.c    fade :344-355, lod cutoff :321-341
 *   physics/point_physics.c      gravity and drag :106-176
 * DREAMCAST ADAPTATIONS (docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Attachment emitters"): one random fraction per particle for every pctl state, type
 * state multipliers taken at birth, a pctl transition switches sprite and blend at its middle (OpenCE cross-fades two sprites), rotational
 * sprites draw the face-on sequence only, no point physics collision, no wind, no underwater test (air only emits, water only never),
 * effect parts (decals, damage, sounds, lights, objects, particle systems) are not made here, every sprite is screen facing, `can animate
 * backwards` is not followed. */

_Static_assert(sizeof(fx_att_header_t) == 104, "DCAT header");
_Static_assert(sizeof(fx_sprite_t) == 24, "DCAT sprite");
_Static_assert(sizeof(fx_seq_t) == 4, "DCAT sequence");
_Static_assert(sizeof(fx_key_t) == 84, "DCAT key");
_Static_assert(sizeof(fx_tstate_t) == 56, "DCAT type state");
_Static_assert(sizeof(fx_gen_t) == 192, "DCAT generator");
_Static_assert(sizeof(fx_event_t) == 28, "DCAT event");
_Static_assert(sizeof(fx_part_t) == 12, "DCAT part");
_Static_assert(sizeof(fx_effect_t) == 20, "DCAT effect");
_Static_assert(sizeof(fx_inst_def_t) == 52, "DCAT instance");
_Static_assert(sizeof(fx_loc_t) == 4, "DCAT location");
_Static_assert(sizeof(fx_point_t) == 48, "DCAT point");

/* sh-elf-gcc hits an internal compiler error (gen_reg_rtx) when the shz_vec3 chains below inline into one function: keep them apart */
#define FX_NOINLINE __attribute__((noinline))

static const uint32_t att_row_size[FX_ATT_SECTIONS] = { 24, 4, 84, 56, 192, 28, 20, 52, 4, 48, 64, 12 };
#define TWO_PI 6.2831853f
#define TICKS 30.0f              /* TICKS_PER_SECOND */

int fx_emitters_parse(fx_emitters_t *e, const uint8_t *data, uint32_t size) {
    fx_emitter_t *keep = e->emitter;
    uint32_t keep_count = e->emitter_count;
    void (*keep_fn)(void *, const fx_emitter_t *, const fx_part_t *, const float *, const float *) = e->part_fn;
    void *keep_user = e->part_user;
    dce_memset(e, 0, sizeof(*e));
    e->emitter = keep;
    e->emitter_count = keep_count;
    e->part_fn = keep_fn;
    e->part_user = keep_user;
    fx_att_header_t h;
    if (!data || size < sizeof(h))
        return -1;
    dce_memcpy(&h, data, sizeof(h));
    if (h.magic != FX_ATT_MAGIC)
        return -2;
    if (h.version != FX_ATT_VERSION)
        return -3;
    const void *at[FX_ATT_SECTIONS];
    for (int s = 0; s < FX_ATT_SECTIONS; s++) {
        uint64_t end = (uint64_t)h.section[s].offset + (uint64_t)h.section[s].count * att_row_size[s];
        if ((h.section[s].offset & 3u) || end > size || h.section[s].count > 0xFFFFu)
            return -4;
        at[s] = data + h.section[s].offset;
        e->count[s] = h.section[s].count;
    }
    e->sprites = at[FX_ATT_SPRITES]; e->seqs = at[FX_ATT_SEQS]; e->keys = at[FX_ATT_KEYS]; e->tstates = at[FX_ATT_TSTATES];
    e->gens = at[FX_ATT_GENS]; e->events = at[FX_ATT_EVENTS]; e->effects = at[FX_ATT_EFFECTS]; e->insts = at[FX_ATT_INSTS];
    e->locs = at[FX_ATT_LOCS]; e->points = at[FX_ATT_POINTS]; e->funcs = at[FX_ATT_FUNCS]; e->parts = at[FX_ATT_PARTS];
    const uint32_t *n = e->count;
    int bad = n[FX_ATT_GENS] > 255;   /* fx_particle_t.emitter_type is a byte */
    for (uint32_t i = 0; i < n[FX_ATT_SEQS] && !bad; i++)
        bad = e->seqs[i].count == 0 || (uint32_t)e->seqs[i].first + e->seqs[i].count > n[FX_ATT_SPRITES];
    for (uint32_t i = 0; i < n[FX_ATT_KEYS] && !bad; i++)
        bad = e->keys[i].seq >= n[FX_ATT_SEQS];
    for (uint32_t i = 0; i < n[FX_ATT_GENS] && !bad; i++) {
        const fx_gen_t *g = &e->gens[i];
        if (g->kind == FX_GEN_PART)
            bad = g->n_initial + g->n_looping + g->n_final == 0 ||
                  (uint32_t)g->seq_first + g->n_initial + g->n_looping + g->n_final > n[FX_ATT_SEQS];
        else
            bad = g->kind != FX_GEN_PCTL || g->key_count == 0 || g->tstate_count == 0 || g->tstate_count > 127 ||
                  (uint32_t)g->key_first + g->key_count > n[FX_ATT_KEYS] || (uint32_t)g->tstate_first + g->tstate_count > n[FX_ATT_TSTATES];
    }
    for (uint32_t i = 0; i < n[FX_ATT_EVENTS] && !bad; i++)
        bad = (uint32_t)e->events[i].gen_first + e->events[i].gen_count > n[FX_ATT_GENS] ||
              (uint32_t)e->events[i].part_first + e->events[i].part_count > n[FX_ATT_PARTS];
    for (uint32_t i = 0; i < n[FX_ATT_PARTS] && !bad; i++)
        bad = e->parts[i].kind > FX_PART_OTHER || (e->parts[i].kind == FX_PART_PCTL && e->parts[i].effect >= n[FX_ATT_EFFECTS]);
    for (uint32_t i = 0; i < n[FX_ATT_EFFECTS] && !bad; i++) {
        const fx_effect_t *f = &e->effects[i];
        bad = (uint32_t)f->event_first + f->event_count > n[FX_ATT_EVENTS] || (uint32_t)f->gen_first + f->gen_count > n[FX_ATT_GENS] ||
              f->loc_count == 0 || f->event_count > 127 || (f->kind == FX_GEN_PCTL && f->gen_count > FX_EMIT_TYPES);
        for (uint32_t g = 0; g < f->gen_count && !bad; g++)
            bad = e->gens[f->gen_first + g].kind != f->kind || e->gens[f->gen_first + g].location >= f->loc_count;
    }
    for (uint32_t i = 0; i < n[FX_ATT_LOCS] && !bad; i++)
        bad = (uint32_t)e->locs[i].point_first + e->locs[i].point_count > n[FX_ATT_POINTS];
    for (uint32_t i = 0; i < n[FX_ATT_INSTS] && !bad; i++) {
        const fx_inst_def_t *d = &e->insts[i];
        bad = d->effect >= n[FX_ATT_EFFECTS] || (uint32_t)d->loc_first + e->effects[d->effect].loc_count > n[FX_ATT_LOCS] ||
              (uint32_t)d->func_first + d->func_count > n[FX_ATT_FUNCS] || d->func_count > 4;
    }
    if (bad) {
        dce_memset(e->count, 0, sizeof(e->count));
        return -5;
    }
    return 0;
}

static void particle_kill(fx_t *fx, fx_particle_t *p) {
    const fx_emitters_t *e = fx->emitters;
    if (p->owner && e && p->owner <= e->emitter_count && p->emitter_type && p->emitter_type <= e->count[FX_ATT_GENS]) {
        fx_emitter_t *em = &e->emitter[p->owner - 1];
        if (em->def < e->count[FX_ATT_INSTS]) {
            const fx_effect_t *f = &e->effects[e->insts[em->def].effect];
            unsigned local = (unsigned)(p->emitter_type - 1) - f->gen_first;
            if (f->kind == FX_GEN_PCTL && local < FX_EMIT_TYPES && em->type[local].live)
                em->type[local].live--;
        }
    }
    p->live = 0;
}

void fx_emitters_bind(fx_t *fx, fx_emitters_t *e) {
    for (int i = 0; i < FX_MAX; i++) {   /* the generator table changes: what an emitter made dies with it (no live counts to keep) */
        fx_particle_t *p = &fx->p[i];
        if (p->live && (p->emitter_type || p->owner))
            p->live = 0;
    }
    fx->emitters = e;
}

float fx_particle_lod_cutoff(const fx_t *fx, const fx_particle_t *p) {
    const fx_emitters_t *e = fx->emitters;
    if (!p->emitter_type || !e || p->emitter_type > e->count[FX_ATT_GENS])
        return 0.0f;
    const fx_gen_t *g = &e->gens[p->emitter_type - 1];
    return g->kind == FX_GEN_PART ? g->lod_cutoff : 0.0f;
}

static FX_NOINLINE shz_vec3_t random_direction(fx_t *fx) {   /* local_random_direction3d: uniform on the sphere */
    float z = frand(fx) * 2.0f - 1.0f, rr = 1.0f - z * z;
    float r = shz_sqrtf(rr > 0.0f ? rr : 0.0f);
    shz_sincos_t a = shz_sincosf(frand(fx) * TWO_PI);
    return shz_vec3_init(r * a.cos, r * a.sin, z);
}

static FX_NOINLINE shz_vec3_t owner_rotate(const fx_emitter_t *em, shz_vec3_t v) {   /* row-major r x v */
    return shz_vec3_init(shz_vec3_dot(shz_vec3_init(em->r[0], em->r[1], em->r[2]), v),
                         shz_vec3_dot(shz_vec3_init(em->r[3], em->r[4], em->r[5]), v),
                         shz_vec3_dot(shz_vec3_init(em->r[6], em->r[7], em->r[8]), v));
}

/* marker space -> world: the marker's forward / left / up (OpenCE real_matrix4x3), then the owner's rotation */
static FX_NOINLINE shz_vec3_t to_world_dir(const fx_emitter_t *em, const fx_point_t *pt, shz_vec3_t v) {
    shz_vec3_t m = shz_vec3_init(v.x * pt->fwd[0] + v.y * pt->left[0] + v.z * pt->up[0],
                                 v.x * pt->fwd[1] + v.y * pt->left[1] + v.z * pt->up[1],
                                 v.x * pt->fwd[2] + v.y * pt->left[2] + v.z * pt->up[2]);
    return owner_rotate(em, m);
}

static FX_NOINLINE shz_vec3_t to_world_point(const fx_emitter_t *em, const fx_point_t *pt) {
    shz_vec3_t v = owner_rotate(em, shz_vec3_init(pt->pos[0], pt->pos[1], pt->pos[2]));
    return shz_vec3_init(em->pos[0] + v.x, em->pos[1] + v.y, em->pos[2] + v.z);
}

/* rotate_vector_about_axis (Rodrigues) */
static FX_NOINLINE shz_vec3_t rotate_about(shz_vec3_t v, shz_vec3_t k, float s, float c) {
    shz_vec3_t kxv = shz_vec3_cross(k, v);
    float kv = shz_vec3_dot(k, v) * (1.0f - c);
    return shz_vec3_init(v.x * c + kxv.x * s + k.x * kv, v.y * c + kxv.y * s + k.y * kv, v.z * c + kxv.z * s + k.z * kv);
}

static void set_sprite(fx_particle_t *p, const fx_sprite_t *s) {
    p->tag = s->tag;
    p->bitmap = s->bitmap;
    p->uv[0] = s->uv[0]; p->uv[1] = s->uv[1]; p->uv[2] = s->uv[2]; p->uv[3] = s->uv[3];
}

/* ---- pctl particles: the key track. Evaluate size, colour, rates, physics and sprite at the particle's age; 0: past the last key. ---- */
static FX_NOINLINE int pctl_track(fx_t *fx, fx_particle_t *p, const fx_gen_t *g, float dt) {
    const fx_emitters_t *e = fx->emitters;
    const fx_key_t *k = &e->keys[g->key_first];
    float f = p->frac * (1.0f / 255.0f), cf = p->cfrac * (1.0f / 255.0f), t = p->age;
    unsigned n = g->key_count, i = 0;
    while (i + 1 < n && t >= shz_lerpf(k[i + 1].t0_lo, k[i + 1].t0_hi, f))
        i++;
    const fx_key_t *a = &k[i], *b = a;
    float w = 0.0f, t1 = shz_lerpf(a->t1_lo, a->t1_hi, f);
    if (t > t1 && i + 1 < n) {
        b = &k[i + 1];
        float t0 = shz_lerpf(b->t0_lo, b->t0_hi, f);
        w = t0 > t1 ? (t - t1) / (t0 - t1) : 1.0f;
        if (w > 1.0f)
            w = 1.0f;
    }
    float size = shz_lerpf(shz_lerpf(a->size_lo, a->size_hi, f), shz_lerpf(b->size_lo, b->size_hi, f), w) * p->smult;
    p->size0 = p->size1 = size;
    float argb[4];
    for (int c = 0; c < 4; c++) {
        float r = c ? cf : f;   /* randomize_particle_variables: alpha and the colour fraction are separate draws */
        argb[c] = shz_lerpf(shz_lerpf(a->argb_lo[c], a->argb_hi[c], r), shz_lerpf(b->argb_lo[c], b->argb_hi[c], r), w) * p->mult[c];
    }
    p->alpha = argb[0];
    p->rgb[0] = argb[1]; p->rgb[1] = argb[2]; p->rgb[2] = argb[3];
    p->drag = shz_lerpf(a->drag, b->drag, w);
    p->grav = shz_lerpf(a->grav, b->grav, w);
    const fx_key_t *shown = w > 0.5f ? b : a;   /* adaptation: OpenCE draws both states' sprites weighted (particle_systems.c :1498-1528) */
    const fx_seq_t *sq = &e->seqs[shown->seq];
    float rate;
    if (g->flags & FXG_ROTATIONAL)   /* build_sprite_rotational: the face-on sprite is sprite_count x rotation / 2 pi */
        rate = shz_lerpf(shz_lerpf(a->rot_lo, a->rot_hi, f), shz_lerpf(b->rot_lo, b->rot_hi, f), w) * (float)sq->count * (1.0f / TWO_PI);
    else {
        rate = shz_lerpf(shz_lerpf(a->anim_lo, a->anim_hi, f), shz_lerpf(b->anim_lo, b->anim_hi, f), w);
        p->spin = shz_lerpf(shz_lerpf(a->rot_lo, a->rot_hi, f), shz_lerpf(b->rot_lo, b->rot_hi, f), w) * p->rmult;
    }
    p->frame += rate * p->rmult * dt;
    p->flags = (uint8_t)((p->flags & ~FX_ADDITIVE) | (shown->blend ? FX_ADDITIVE : 0));
    int idx = (int)shz_floorf(p->frame) % (int)sq->count;
    if (idx < 0)
        idx += sq->count;
    p->seq = (uint8_t)(shown - k);
    set_sprite(p, &e->sprites[sq->first + idx]);
    return 1;
}

/* ---- part particles (effe): sequences and frames, particles.c :467-629 ---- */
static int part_next_sequence(fx_t *fx, fx_particle_t *p, const fx_gen_t *g) {
    int seq = -1;
    if (p->seq_state == 0)   /* the initial sequence was taken at birth: on to the looping ones */
        p->seq_state = 1;
    if (p->seq_state == 1) {
        if (p->age < p->life && g->n_looping > 0)
            seq = g->n_initial + (int)((unsigned)(frand(fx) * g->n_looping) % g->n_looping);
        else
            p->seq_state = 2;
    }
    if (seq < 0 && p->seq_state == 2) {
        if (g->n_final > 0)
            seq = g->n_initial + g->n_looping + (int)((unsigned)(frand(fx) * g->n_final) % g->n_final);
        p->seq_state = 3;
    }
    if (seq < 0)
        return 0;   /* particle_die */
    p->seq = (uint8_t)seq;
    return 1;
}

static void part_show(fx_t *fx, fx_particle_t *p, const fx_gen_t *g) {
    const fx_seq_t *sq = &fx->emitters->seqs[g->seq_first + p->seq];
    int idx = (int)p->frame;
    if (idx < 0) idx = 0;
    if (idx >= (int)sq->count) idx = sq->count - 1;
    set_sprite(p, &fx->emitters->sprites[sq->first + idx]);
    if (p->flags & FX_MIRROR_U) { float u = p->uv[0]; p->uv[0] = p->uv[2]; p->uv[2] = u; }   /* random horizontal mirroring */
    if (p->flags & FX_MIRROR_V) { float v = p->uv[1]; p->uv[1] = p->uv[3]; p->uv[3] = v; }   /* random vertical mirroring */
}

static FX_NOINLINE int part_frames(fx_t *fx, fx_particle_t *p, const fx_gen_t *g, float dt) {
    float fps = (g->flags & FXG_ONCE_PER_FRAME) ? TICKS : p->frame_rate;   /* animate once per frame: one sprite a 30 Hz tick */
    if (fps <= 0.0f)
        return 1;   /* frame_span FLT_MAX: the sprite never changes */
    p->frame += fps * dt;
    for (int guard = 0; guard < 8; guard++) {
        const fx_seq_t *sq = &fx->emitters->seqs[g->seq_first + p->seq];
        if (p->frame < (float)sq->count)
            break;
        p->frame -= (float)sq->count;
        if (!part_next_sequence(fx, p, g))
            return 0;
    }
    part_show(fx, p, g);
    return 1;
}

static int emitter_particle_step(fx_t *fx, fx_particle_t *p, float dt) {
    const fx_emitters_t *e = fx->emitters;
    if (!e || p->emitter_type > e->count[FX_ATT_GENS]) {
        particle_kill(fx, p);
        return 0;
    }
    const fx_gen_t *g = &e->gens[p->emitter_type - 1];
    int alive = g->kind == FX_GEN_PCTL ? pctl_track(fx, p, g, dt) : part_frames(fx, p, g, dt);
    if (!alive)
        particle_kill(fx, p);
    return alive;
}

/* ---- pctl systems ---- */

static unsigned scaled_count(fx_t *fx, float c, float scale) {   /* the PARTICLES tier's rate scale, rounded at random (DREAMCAST ADAPTATION) */
    c *= scale;
    if (c <= 0.0f)
        return 0;
    unsigned whole = (unsigned)c;
    return whole + (frand(fx) < c - (float)whole ? 1u : 0u);
}

static FX_NOINLINE void pctl_spawn(fx_t *fx, fx_emitter_t *em, unsigned index, unsigned type, const fx_gen_t *g, const fx_tstate_t *ts, int create) {
    const fx_emitters_t *e = fx->emitters;
    const fx_inst_def_t *d = &e->insts[em->def];
    const fx_loc_t *loc = &e->locs[d->loc_first];
    if (!loc->point_count)
        return;
    /* particle_system_new_particles: a random one of the markers of that name */
    const fx_point_t *pt = &e->points[loc->point_first + (unsigned)(frand(fx) * loc->point_count) % loc->point_count];
    shz_vec3_t at = to_world_point(em, pt), vel = shz_vec3_init(0.0f, 0.0f, 0.0f);
    if (create == 1) {   /* particle_system_new_particle_explosion :949-998 (an attached system is never `grounded`) */
        shz_vec3_t r = random_direction(fx);
        r = shz_vec3_init(r.x * g->k[0], r.y * g->k[0], r.z * g->k[1]);
        at = shz_vec3_add(at, r);
        vel = shz_vec3_scale(r, g->k[2]);
    } else if (create == 2) {   /* particle_system_new_particle_jet :1000-1047: the constant is per tick, then a spread fraction */
        float v = g->k[0] * (1.0f / TICKS), spread = v * g->k[1], directed = (1.0f - g->k[1]) * v;
        shz_vec3_t fwd = to_world_dir(em, pt, shz_vec3_init(1.0f, 0.0f, 0.0f)), s = random_direction(fx);
        vel = shz_vec3_add(shz_vec3_scale(fwd, directed), shz_vec3_scale(s, spread));
    }
    const fx_key_t *k0 = &e->keys[g->key_first];
    const fx_key_t *last = &e->keys[g->key_first + g->key_count - 1];
    float pos[3] = { at.x, at.y, at.z };
    float f = frand(fx);
    float life = shz_lerpf(last->t1_lo, last->t1_hi, f);
    if (life <= 0.0f)
        life = 1.0f / TICKS;   /* states of no duration: the particle is made, updated once, then removed */
    fx_particle_t *p = spawn(fx, 0, FX_FADE_TIMES | (k0->blend ? FX_ADDITIVE : 0), pos, life, 0.0f, 0.0f);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!p)
        return;
#endif
    p->vel[0] = vel.x; p->vel[1] = vel.y; p->vel[2] = vel.z;
    p->emitter_type = (uint8_t)(e->effects[d->effect].gen_first + type + 1);
    p->owner = (uint16_t)(index + 1);
    p->frac = (uint8_t)(f * 255.0f);
    p->cfrac = (uint8_t)(frand(fx) * 255.0f);
    for (int c = 0; c < 4; c++)
        p->mult[c] = ts ? ts->argb[c] : 1.0f;
    p->smult = ts ? ts->scale : 1.0f;
    p->rmult = ts ? ((g->flags & FXG_ROTATIONAL) ? ts->rot : ts->anim) : 1.0f;
    if (g->flags & FXG_SCALE_SCALES)
        p->smult *= em->scale_a;
    p->spin = 0.0f;
    p->frame = frand(fx) * (float)e->seqs[k0->seq].count;   /* sprite_index -1: a random sprite at first draw */
    em->type[type].live++;
    pctl_track(fx, p, g, 0.0f);   /* attached systems are lit white (particle_systems.c :500): no light factor */
}

/* particle_system_new_particles :659-826 */
static FX_NOINLINE void pctl_new_particles(fx_t *fx, fx_emitter_t *em, unsigned index, unsigned type, const fx_gen_t *g, const fx_tstate_t *now,
                               int initializing, float dt) {
    unsigned target;
    fx_emit_type_t *t = &em->type[type];
    if (initializing) {
        float c = (float)g->initial;
        if (g->flags & FXG_INITIAL_SCALES)
            c = (float)(int)(c * em->scale_a + 0.5f);
        target = scaled_count(fx, c, em->rate_scale);
    } else {
        float c = dt * now->rate * em->rate_scale;
        unsigned whole = (unsigned)c;
        target = t->live + whole;
        t->carry += c - (float)whole;
        if (t->carry > 1.0f) {
            target++;
            t->carry -= 1.0f;
        }
    }
    int create = initializing ? g->dist : now->create;   /* pctl: `dist` holds the type's initial particle creation physics */
    for (unsigned made = 0; t->live < target && made < 128; made++)
        pctl_spawn(fx, em, index, type, g, now, create);
}

static FX_NOINLINE void pctl_update(fx_t *fx, fx_emitter_t *em, unsigned index, const fx_effect_t *f, float dt, int active, int initializing) {
    const fx_emitters_t *e = fx->emitters;
    for (unsigned ty = 0; ty < f->gen_count && ty < FX_EMIT_TYPES; ty++) {
        const fx_gen_t *g = &e->gens[f->gen_first + ty];
        if (g->flags & FXG_DISABLED)
            continue;
        fx_emit_type_t *t = &em->type[ty];
        const fx_tstate_t *ts = &e->tstates[g->tstate_first];
        if (initializing) {   /* particle_system_initialize :546-610: the initial count, creation physics `initial` (default) */
            if (active)
                pctl_new_particles(fx, em, index, ty, g, NULL, 1, 0.0f);
            continue;
        }
        t->time_left -= dt;
        fx_tstate_t now;
        int have = 0;
        for (int guard = 0; t->state >= 0 && guard < 8; guard++) {
            const fx_tstate_t *s = &ts[t->state];
            if (t->time_left < 0.0f) {
                float duration;
                if (t->trans < 0) {   /* particle_system_next_type_state_index :324-363 */
                    int step = t->forward ? 1 : -1, next = t->state + step;
                    t->trans = (int8_t)next;
                    if (next < 0 || next >= (int)g->tstate_count) {
                        if (!(g->flags & FXG_TYPE_LOOP))
                            t->state = t->trans = -1;
                        else if (g->flags & FXG_TYPE_BACK) {
                            int back = t->state - step;
                            t->trans = (int8_t)(back < 0 ? 0 : back >= (int)g->tstate_count ? (int)g->tstate_count - 1 : back);
                            t->forward = !t->forward;
                        } else
                            t->trans = 0;
                    }
                    duration = frange(fx, s->trans_lo, s->trans_hi);
                } else {
                    t->state = t->trans;
                    t->trans = -1;
                    duration = frange(fx, ts[t->state].dur_lo, ts[t->state].dur_hi);
                }
                if (t->state < 0)
                    break;
                t->length = duration;
                t->time_left += duration;
            } else {
                now = *s;
                if (t->trans >= 0) {   /* the 10 type variables lerped by time left / length */
                    float w = t->length > 0.0f ? t->time_left / t->length : 0.0f;
                    w = shz_saturatef(w);
                    const fx_tstate_t *n2 = &ts[t->trans];
                    now.rate = shz_lerpf(n2->rate, s->rate, w);
                    now.min_count = shz_lerpf(n2->min_count, s->min_count, w);
                    now.scale = shz_lerpf(n2->scale, s->scale, w);
                    for (int c = 0; c < 4; c++)
                        now.argb[c] = shz_lerpf(n2->argb[c], s->argb[c], w);
                    now.anim = shz_lerpf(n2->anim, s->anim, w);
                    now.rot = shz_lerpf(n2->rot, s->rot, w);
                }
                if (g->flags & FXG_MIN_SCALES) now.min_count *= em->scale_a;
                if (g->flags & FXG_RATE_SCALES) now.rate *= em->scale_a;
                have = 1;
                break;
            }
        }
        if (t->state < 0 || !have)
            continue;
        if (active)
            pctl_new_particles(fx, em, index, ty, g, &now, 0, dt);
        if ((float)t->live < now.min_count)   /* cut short at 0.3 a tick (particle_system_new_particles :818-824) */
            t->time_left *= dce_expf(dt * TICKS * -1.2039728f);   /* 0.3 ^ ticks = e^(ticks ln 0.3) (#273: shz_powf is the same fast pow2, a few % off a frame) */
    }
}

/* ---- effe: events (effects.c) ---- */

static float effect_integral(int fn, float x) {   /* effect_evaluate_function_integral :2666-2715 */
    if (x == -1.0f)
        return 0.0f;
    switch (fn) {
    case 0: return 1.0f;                                    /* start */
    case 1: return x < 1.0f ? 0.0f : 1.0f;                  /* end */
    case 2: return x;                                       /* constant */
    case 3: return x * x;                                   /* buildup */
    case 4: return (2.0f - x) * x;                          /* falloff */
    case 5: return (3.0f - (x + x)) * x * x;                /* buildup and falloff */
    default: return x;
    }
}

static float effect_scale(const fx_emitter_t *em, const fx_gen_t *g, float v, int bit) {   /* effect_scale :2470-2485 */
    if (g->scale_a >> bit & 1u) v *= em->scale_a;
    if (g->scale_b >> bit & 1u) v *= em->scale_b;
    return v;
}

static float effect_range(fx_t *fx, const fx_emitter_t *em, const fx_gen_t *g, float lo, float hi, int bit) {   /* effect_real_random_range */
    return frand(fx) * effect_scale(em, g, hi - lo, bit + 1) + effect_scale(em, g, lo, bit);
}

enum { SV_VELOCITY = 0, SV_CONE = 2, SV_ANGULAR = 3, SV_COUNT = 5, SV_DRAD = 7, SV_RADIUS = 9, SV_TINT = 11 };

static void effect_set_event(fx_t *fx, fx_emitter_t *em, const fx_effect_t *f, int event) {   /* effect_set_event :2816-2845 */
    if (event < 0 || event >= (int)f->event_count)
        return;
    const fx_event_t *ev = &fx->emitters->events[f->event_first + event];
    em->flags &= (uint8_t)~FXE_IN_DURATION;
    em->event = (int8_t)event;
    em->event_time = 0.0f;
    em->event_duration = frange(fx, ev->delay_lo, ev->delay_hi);
}

static FX_NOINLINE void part_spawn(fx_t *fx, fx_emitter_t *em, const fx_gen_t *g, unsigned gen_index, const fx_point_t *pt) {
    float radius = effect_range(fx, em, g, g->drad_lo, g->drad_hi, SV_DRAD);
    shz_vec3_t rnd = random_direction(fx);
    shz_vec3_t at = shz_vec3_add(shz_vec3_add(to_world_point(em, pt), shz_vec3_scale(rnd, radius)),
                                 to_world_dir(em, pt, shz_vec3_init(g->offset[0], g->offset[1], g->offset[2])));
    /* effect_random_translational_velocity :2512-2560 */
    float speed = effect_range(fx, em, g, g->vel_lo, g->vel_hi, SV_VELOCITY);
    float angle = frand(fx) * effect_scale(em, g, g->cone, SV_CONE);
    shz_vec3_t dir = shz_vec3_init(g->dir[0], g->dir[1], g->dir[2]);
    if (angle != 0.0f) {
        shz_sincos_t sc = shz_sincosf(angle);
        dir = rotate_about(dir, random_direction(fx), sc.sin, sc.cos);
    }
    dir = to_world_dir(em, pt, dir);
    float r = effect_range(fx, em, g, g->rad_lo, g->rad_hi, SV_RADIUS);
    float life = frange(fx, g->life_lo, g->life_hi);
    float pos[3] = { at.x, at.y, at.z };
    fx_particle_t *p = spawn(fx, 0, FX_FADE_TIMES | (g->blend ? FX_ADDITIVE : 0), pos, life > 0.0f ? life : 1.0f / TICKS,
                             r * g->ranim_lo * g->size_k, r * g->ranim_hi * g->size_k);   /* particle_get_radius :366-375 */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!p)
        return;
#endif
    p->vel[0] = dir.x * speed; p->vel[1] = dir.y * speed; p->vel[2] = dir.z * speed;
    p->drag_k = g->drag_k;
    p->grav = g->grav;
    p->fade_in = g->fade_in;
    p->fade_out = g->fade_out;
    p->spin = effect_range(fx, em, g, g->avel_lo, g->avel_hi, SV_ANGULAR);
    p->rot = (g->flags & FXG_RANDOM_ANGLE) ? frand(fx) * TWO_PI : 0.0f;
    /* tint :2108-2137 (rgb lerped in rgb; the hsv flags are not followed) */
    float a = ((g->scale_a | g->scale_b) >> SV_TINT & 1u) ? effect_scale(em, g, 1.0f, SV_TINT) : frand(fx);
    p->alpha = shz_lerpf(g->tint_lo[0], g->tint_hi[0], a);
    for (int c = 0; c < 3; c++) {
        p->rgb[c] = shz_lerpf(g->tint_lo[c + 1], g->tint_hi[c + 1], a);
        if (!(g->flags & FXG_SELF_ILLUM))   /* particle_new :959-985: lit by light_particle unless self illuminated */
            p->rgb[c] *= em->light[c];
    }
    p->emitter_type = (uint8_t)(gen_index + 1);
    p->frame_rate = frange(fx, g->fps_lo, g->fps_hi);
    if ((g->flags & FXG_MIRROR_U) && frand(fx) < 0.5f) p->flags |= FX_MIRROR_U;
    if ((g->flags & FXG_MIRROR_V) && frand(fx) < 0.5f) p->flags |= FX_MIRROR_V;
    /* particle_next_sequence (initial): a random one of the initial sequences, else the looping ones */
    p->seq_state = 0;
    if (g->n_initial > 0)
        p->seq = (uint8_t)((unsigned)(frand(fx) * g->n_initial) % g->n_initial);
    else if (!part_next_sequence(fx, p, g)) {
        p->live = 0;
        return;
    }
    const fx_seq_t *sq = &fx->emitters->seqs[g->seq_first + p->seq];
    p->frame = (g->flags & FXG_RANDOM_FRAME) ? (float)((unsigned)(frand(fx) * sq->count) % sq->count) : 0.0f;
    part_show(fx, p, g);
}

static FX_NOINLINE void effect_generate_particles(fx_t *fx, fx_emitter_t *em, const fx_effect_t *f) {   /* :1900-2180 */
    const fx_emitters_t *e = fx->emitters;
    const fx_event_t *ev = &e->events[f->event_first + em->event];
    float fraction = em->event_duration > 0.0f ? em->event_time / em->event_duration : 1.0f;
    const fx_inst_def_t *d = &e->insts[em->def];
    for (unsigned i = 0; i < ev->gen_count && i < FX_EMIT_EVENT_GENS; i++) {
        const fx_gen_t *g = &e->gens[ev->gen_first + i];
        int last = (int)(effect_integral(g->dist, em->last_fraction) * em->counts[i]);
        int delta = (int)(effect_integral(g->dist, fraction) * em->counts[i]) - last;
        if (delta <= 0)
            continue;
        const fx_loc_t *loc = &e->locs[d->loc_first + g->location];
        for (unsigned m = 0; m < loc->point_count; m++)   /* every marker of the location's name (effect_location_get_next_instance) */
            for (int n = 0; n < delta; n++)
                part_spawn(fx, em, g, ev->gen_first + i, &e->points[loc->point_first + m]);
    }
    em->last_fraction = fraction;
}

static void effect_stop(fx_t *fx, fx_emitter_t *em, const fx_effect_t *f) {   /* :1255-1291, a looping effect */
    if (f->loop_stop < 0 || f->loop_stop + 1 >= (int)f->event_count)
        em->flags |= FXE_STOPPED;
    else {
        effect_set_event(fx, em, f, f->loop_stop + 1);
        em->flags |= FXE_STOPPING;
    }
}

static FX_NOINLINE void effect_update(fx_t *fx, fx_emitter_t *em, const fx_effect_t *f, float dt, int active) {   /* :2182-2468 */
    const fx_emitters_t *e = fx->emitters;
    if (!active) {
        if (!(em->flags & (FXE_STOPPING | FXE_STOPPED)))
            effect_stop(fx, em, f);
    } else if (em->flags & FXE_STOPPED) {
        em->flags &= (uint8_t)~FXE_STOPPED;
        effect_set_event(fx, em, f, 0);
    }
    for (int iteration = 0; dt >= 0.0f; iteration++) {
        if ((em->flags & FXE_STOPPED) || iteration >= FX_EMIT_PER_UPDATE || em->event < 0)
            break;
        int completed;
        if (em->event_duration - em->event_time <= dt) {
            dt -= em->event_duration - em->event_time;
            completed = 1;
            em->event_time = em->event_duration;
        } else {
            em->event_time += dt;
            completed = 0;
            dt = -1.0f;
        }
        if (em->flags & FXE_IN_DURATION) {
            effect_generate_particles(fx, em, f);
            if (!completed)
                continue;
            int next = (em->event == f->loop_stop && f->loop_start >= 0) ? f->loop_start : em->event + 1;
            while (next < (int)f->event_count && frand(fx) < e->events[f->event_first + next].skip)   /* :2380-2389 */
                next++;
            if (next >= (int)f->event_count) {
                em->flags |= FXE_STOPPED;   /* a looping effect stops; the next update starts it at event 0 while it is active */
                return;
            }
            effect_set_event(fx, em, f, next);
        } else if (completed) {
            const fx_event_t *ev = &e->events[f->event_first + em->event];
            em->flags |= FXE_IN_DURATION;
            em->event_time = 0.0f;
            em->last_fraction = -1.0f;
            em->event_duration = frange(fx, ev->dur_lo, ev->dur_hi);
            for (unsigned i = 0; i < ev->gen_count && i < FX_EMIT_EVENT_GENS; i++) {
                const fx_gen_t *g = &e->gens[ev->gen_first + i];
                float c = effect_range(fx, em, g, g->count_lo, g->count_hi, SV_COUNT);
                unsigned n = scaled_count(fx, (float)(unsigned)(c > 0.0f ? c : 0.0f), em->rate_scale);   /* (byte)(long) then the tier */
                em->counts[i] = (uint8_t)(n > 255 ? 255 : n);
            }
            /* effect_generate_parts :1293-1898: every part of the event, at its location, to the caller (particle systems, sounds; the caller
             * says which kinds it makes). Decals, damage, lights and objects are listed in the table and made by nobody yet. */
            if (e->part_fn && ev->part_count) {
                const fx_inst_def_t *d = &e->insts[em->def];
                for (unsigned i = 0; i < ev->part_count; i++) {
                    const fx_part_t *part = &e->parts[ev->part_first + i];
                    unsigned l = part->location < f->loc_count ? part->location : 0;
                    const fx_loc_t *loc = &e->locs[d->loc_first + l];
                    for (unsigned m = 0; m < loc->point_count; m++) {   /* every marker of the location's name */
                        const fx_point_t *pt = &e->points[loc->point_first + m];
                        shz_vec3_t w = to_world_point(em, pt);
                        shz_vec3_t fw = to_world_dir(em, pt, shz_vec3_init(1.0f, 0.0f, 0.0f));
                        shz_vec3_t lf = to_world_dir(em, pt, shz_vec3_init(0.0f, 1.0f, 0.0f));
                        shz_vec3_t up = to_world_dir(em, pt, shz_vec3_init(0.0f, 0.0f, 1.0f));
                        float pos[3] = { w.x, w.y, w.z };
                        float r[9] = { fw.x, lf.x, up.x, fw.y, lf.y, up.y, fw.z, lf.z, up.z };   /* row-major, columns forward / left / up */
                        e->part_fn(e->part_user, em, part, pos, r);
                    }
                }
            }
        }
    }
}

void fx_emitter_start(fx_t *fx, fx_emitter_t *em, unsigned def) {
    const fx_emitters_t *e = fx->emitters;
    float pos[3], r[9], light[3], rate = em->rate_scale > 0.0f ? em->rate_scale : 1.0f;
    dce_memcpy(pos, em->pos, sizeof(pos));
    dce_memcpy(r, em->r, sizeof(r));
    dce_memcpy(light, em->light, sizeof(light));
    dce_memset(em, 0, sizeof(*em));
    dce_memcpy(em->pos, pos, sizeof(pos));
    dce_memcpy(em->r, r, sizeof(r));
    dce_memcpy(em->light, light, sizeof(light));
    em->rate_scale = rate;
    em->def = (uint16_t)def;
    em->event = -1;
    em->scale_a = em->scale_b = 1.0f;
    if (!e || def >= e->count[FX_ATT_INSTS])
        return;
    const fx_effect_t *f = &e->effects[e->insts[def].effect];
    if (f->kind == FX_GEN_PCTL) {
        for (unsigned ty = 0; ty < f->gen_count && ty < FX_EMIT_TYPES; ty++) {
            const fx_gen_t *g = &e->gens[f->gen_first + ty];
            fx_emit_type_t *t = &em->type[ty];
            t->state = 0;
            t->trans = -1;
            t->forward = 1;
            t->time_left = t->length = frange(fx, e->tstates[g->tstate_first].dur_lo, e->tstates[g->tstate_first].dur_hi);
        }
    } else if (f->event_count)
        effect_set_event(fx, em, f, 0);   /* effect_allocate -> effect_set_event(0) */
}

int fx_emitter_done(const fx_t *fx, const fx_emitter_t *em) {
    const fx_emitters_t *e = fx->emitters;
    if (!e || em->def >= e->count[FX_ATT_INSTS])
        return 1;
    const fx_effect_t *f = &e->effects[e->insts[em->def].effect];
    if (f->kind != FX_GEN_PCTL)
        return (em->flags & FXE_STOPPED) || em->event < 0;
    if (!(em->flags & FXE_STARTED))
        return 0;
    for (unsigned ty = 0; ty < f->gen_count && ty < FX_EMIT_TYPES; ty++)
        if (em->type[ty].state >= 0 || em->type[ty].live)
            return 0;
    return 1;
}

void fx_emitter_update(fx_t *fx, fx_emitter_t *em, unsigned index, float dt, int active) {
    const fx_emitters_t *e = fx->emitters;
    if (!e || em->def >= e->count[FX_ATT_INSTS])
        return;
    const fx_effect_t *f = &e->effects[e->insts[em->def].effect];
    em->flags = (uint8_t)((em->flags & ~FXE_ACTIVE) | (active ? FXE_ACTIVE : 0));
    if (dt < 0.0f)
        dt = 0.0f;
    if (f->kind == FX_GEN_PCTL) {
        if (!(em->flags & FXE_STARTED)) {   /* particle_system_initialize: the initial particles, then particle_system_update(0.001) */
            pctl_update(fx, em, index, f, 0.0f, active, 1);
            dt += 0.001f;
        }
        pctl_update(fx, em, index, f, dt, active, 0);
    } else
        effect_update(fx, em, f, dt, active);   /* effect_new_looping runs effect_update(0) first: the frame's dt covers it */
    em->flags |= FXE_STARTED;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void fx_frame_from_forward(const float fwd[3], float r[9]) {
    const float m2 = shz_mag_sqr3f(fwd[0], fwd[1], fwd[2]);
    if (!(m2 > 1e-12f)) {   /* zero (or not a number): the identity */
        const float id[9] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f };
        dce_memcpy(r, id, sizeof(id));
        return;
    }
    const float inv = shz_inv_sqrtf_fsrra(m2);   /* 1 / |fwd| */
    const float f[3] = { fwd[0] * inv, fwd[1] * inv, fwd[2] * inv };
    /* left = ref x forward, ref world Z (X when the flight is nearly vertical, where Z x forward is short) */
    const shz_vec3_t fv = shz_vec3_init(f[0], f[1], f[2]);
    shz_vec3_t left = f[2] * f[2] < 0.81f ? shz_vec3_init(-f[1], f[0], 0.0f) : shz_vec3_init(0.0f, -f[2], f[1]);
    const float inv_lm = shz_inv_sqrtf_fsrra(shz_mag_sqr3f(left.x, left.y, left.z));
    left = shz_vec3_scale(left, inv_lm);
    const shz_vec3_t up = shz_vec3_init(f[1] * left.z - f[2] * left.y, f[2] * left.x - f[0] * left.z, f[0] * left.y - f[1] * left.x);   /* forward x left */
    r[0] = fv.x; r[3] = fv.y; r[6] = fv.z;
    r[1] = left.x; r[4] = left.y; r[7] = left.z;
    r[2] = up.x; r[5] = up.y; r[8] = up.z;
}

#endif