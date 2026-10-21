#include "fx.h"

#include <math.h>
#include <string.h>

/* Sheet tags and sprite rectangles are from assets_build/a10/bitmaps.json (the first sequence of each Halo particle bitmap):
 * flash h generic muzzle, sparks impact, smoke cloud, fire cloud, plasma burn (the one black explosion scorch). */
static uint32_t sheet_tag[FX_SHEETS] = { 1323, 1254, 84, 83, 1646, 2606 };   /* a10 (the needle: a30's); tag indices differ per map: fx_set_sheet_tag */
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
#define FX_DECAL_BULLET 0.035f
#define FX_DECAL_BLAST 0.40f
#define FX_DECAL_BLAST_MIN 0.35f
#define FX_DECAL_BLAST_MAX 1.80f

static float frand(fx_t *fx) {   /* 0..1 */
    uint32_t x = fx->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    fx->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static float frange(fx_t *fx, float lo, float hi) { return lo + (hi - lo) * frand(fx); }

void fx_init(fx_t *fx) {
    memset(fx, 0, sizeof(*fx));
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

void fx_set_cap(fx_t *fx, unsigned cap) {
    fx->cap = cap < 1 ? 1 : cap > FX_MAX ? FX_MAX : cap;
    for (unsigned i = fx->cap; i < FX_MAX; i++)
        fx->p[i].live = 0;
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

static fx_particle_t *spawn(fx_t *fx, unsigned sheet, unsigned flags, const float pos[3], float life, float size0, float size1) {
    fx_particle_t *p = &fx->p[fx->next];
    fx->next = fx->cap ? (fx->next + 1) % fx->cap : 0;   /* cap 0: a pool zeroed without fx_init, slot 0 only */
    memset(p, 0, sizeof(*p));
    memcpy(p->pos, pos, sizeof(p->pos));
    p->life = life;
    p->size0 = size0;
    p->size1 = size1;
    p->sheet = (uint8_t)sheet;
    p->variant = (uint8_t)(frand(fx) * FX_VARIANTS) % FX_VARIANTS;
    p->flags = (uint8_t)flags;
    p->rot = frand(fx) * 6.2831853f;
    p->rgb[0] = p->rgb[1] = p->rgb[2] = 1.0f;
    p->live = 1;
    return p;
}

static void tint(fx_particle_t *p, float r, float g, float b) { p->rgb[0] = r; p->rgb[1] = g; p->rgb[2] = b; }

/* random unit-ish vector in a cone of half-width spread around axis n (not normalised exactly: it only drives particles) */
static void cone(fx_t *fx, const float n[3], float spread, float speed, float out[3]) {
    for (int k = 0; k < 3; k++)
        out[k] = (n[k] + frange(fx, -spread, spread)) * speed;
}

void fx_muzzle(fx_t *fx, const float pos[3], int plasma) {
    /* Halo's flash h generic muzzle / flash c generic muzzle: one bright flash for ~3 frames at 30 Hz, a puff behind it */
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE | FX_FP, pos, 0.07f, 0.045f, 0.075f);
    f->spin = frange(fx, -4.0f, 4.0f);
    if (plasma)
        tint(f, 0.45f, 0.7f, 1.0f);
    else
        tint(f, 1.0f, 0.85f, 0.55f);
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, 0.45f, 0.012f, 0.04f);
    s->vel[2] = 0.08f;
    s->drag = 2.0f;
    tint(s, 0.55f, 0.55f, 0.55f);
}

void fx_decal(fx_t *fx, const float pos[3], const float normal[3], float radius) {
    unsigned cap = fx->decal_cap ? fx->decal_cap : 1;
    if (cap > FX_DECAL_MAX)
        cap = FX_DECAL_MAX;
    fx_decal_t *d = &fx->d[fx->decal_next % cap];
    fx->decal_next = (fx->decal_next + 1) % cap;
    memset(d, 0, sizeof(*d));
    memcpy(d->pos, pos, sizeof(d->pos));
    float nx = normal[0], ny = normal[1], nz = normal[2];
    float len2 = nx * nx + ny * ny + nz * nz;
    if (len2 < 1.0e-8f) {
        nx = 0.0f; ny = 0.0f; nz = 1.0f;
    } else {
        float inv = 1.0f / sqrtf(len2);
        nx *= inv; ny *= inv; nz *= inv;
    }
    d->n[0] = nx; d->n[1] = ny; d->n[2] = nz;
    d->radius = radius > 0.01f ? radius : 0.01f;
    d->rot = frand(fx) * 6.2831853f;   /* OpenCE random rotation unless the tag sets no_random_rotation */
    unsigned q = fx->decal_quality;
    if (q >= FX_DECAL_QUALITY_COUNT)
        q = 1;
    d->life = decal_life_by_quality[q];
    d->decay = decal_decay_by_quality[q];
    d->live = 1;
}

void fx_impact(fx_t *fx, const float pos[3], const float normal[3]) {
    fx_decal(fx, pos, normal, FX_DECAL_BULLET);
    for (int i = 0; i < 4; i++) {
        fx_particle_t *p = spawn(fx, FX_SHEET_SPARK, FX_ADDITIVE, pos, frange(fx, 0.18f, 0.32f), 0.010f, 0.004f);
        cone(fx, normal, 0.7f, frange(fx, 0.25f, 0.7f), p->vel);
        p->grav = 3.2f;
        p->drag = 1.0f;
        tint(p, 1.0f, 0.78f, 0.38f);
    }
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, 0.5f, 0.015f, 0.05f);
    cone(fx, normal, 0.2f, 0.06f, s->vel);
    s->drag = 2.5f;
    s->spin = frange(fx, -1.0f, 1.0f);
    tint(s, 0.5f, 0.46f, 0.4f);
}

void fx_trail(fx_t *fx, const float pos[3]) {
    fx_particle_t *s = spawn(fx, FX_SHEET_SMOKE, 0, pos, 0.6f, 0.012f, 0.04f);
    s->drag = 2.0f;
    s->spin = frange(fx, -1.0f, 1.0f);
    tint(s, 0.62f, 0.6f, 0.58f);
}

void fx_explosion(fx_t *fx, const float pos[3], float radius) {
    static const float up[3] = { 0, 0, 1 };
    float burn = radius * FX_DECAL_BLAST;
    if (burn < FX_DECAL_BLAST_MIN)
        burn = FX_DECAL_BLAST_MIN;
    if (burn > FX_DECAL_BLAST_MAX)
        burn = FX_DECAL_BLAST_MAX;
    fx_decal(fx, pos, up, burn);
    fx_particle_t *f = spawn(fx, FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.12f, radius * 0.3f, radius * 0.7f);
    tint(f, 1.0f, 0.9f, 0.7f);
    for (int i = 0; i < 6; i++) {   /* fireball puffs */
        float off[3];
        for (int k = 0; k < 3; k++)
            off[k] = pos[k] + frange(fx, -0.2f, 0.2f) * radius;
        fx_particle_t *p = spawn(fx, FX_SHEET_FIRE, FX_ADDITIVE, off, frange(fx, 0.3f, 0.55f), radius * 0.18f, radius * 0.5f);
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
        cone(fx, up, 0.6f, radius * 0.3f, p->vel);
        p->drag = 1.5f;
        p->spin = frange(fx, -1.0f, 1.0f);
        tint(p, 0.35f, 0.33f, 0.32f);
    }
}

void fx_update(fx_t *fx, float dt) {
    for (int i = 0; i < FX_MAX; i++) {
        fx_particle_t *p = &fx->p[i];
        if (!p->live)
            continue;
        p->age += dt;
        if (p->age >= p->life) {
            p->live = 0;
            continue;
        }
        float keep = 1.0f - p->drag * dt;
        if (keep < 0.0f)
            keep = 0.0f;
        p->vel[2] -= p->grav * dt;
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
    if (sheet >= FX_SHEETS) sheet = 0;
    if (variant >= FX_VARIANTS) variant = 0;
    memcpy(uv, sprite_uv[sheet][variant], sizeof(float) * 4);
}

float fx_fade(const fx_particle_t *p) {
    float f = 1.0f - p->age / p->life;
    return f < 0.0f ? 0.0f : f;
}

float fx_size(const fx_particle_t *p) {
    float t = p->age / p->life;
    return p->size0 + (p->size1 - p->size0) * (t > 1.0f ? 1.0f : t);
}
