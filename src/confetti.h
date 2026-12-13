/* GRUNT BIRTHDAY PARTY confetti (GitHub #33, 2026-11-06): with the skull on, a Grunt killed by a player headshot spouts a fountain of flat party-coloured pieces from its head.
 * Halo: DCE DEPARTURE (addition): OpenCE has no skulls and no confetti; only the headshot rule it uses is OpenCE's (damage.c:1238-1268). Pure, host tested by tests/confetti_test.c; level.c owns the allocation, the
 * head tracking, the death hook and the vertex output. Spec (Cortana's fan12 strip, Lead's frozen note):
 * - one pool of CONFETTI_POOL (64) pieces of 32 B, a ring in emission order (a full pool recycles the OLDEST piece), allocated by level.c only while the skull is on;
 * - a fountain streams CONFETTI_STREAM_S (1.2 s) of pieces evenly (a piece every ~37 ms); how many: CONFETTI_STREAM (32), or 64 / (fountains emitting + 1) when other Grunts are
 *   still spouting (never under CONFETTI_MIN_STREAM), so the pieces in flight stay inside the pool;
 * - a piece: launch 2.0-3.2 wu/s at 78-88 degrees ABOVE the horizontal, a sideways push 1.0-2.2 wu/s^2 along its heading, drag 5/s, gravity 3.2 wu/s^2, all CLOSED FORM from the birth
 *   (no integration, no collision): z = z0 + (vz + g/k)(1 - e)/k - g t / k, xy = xy0 + v (1 - e)/k + h s (t/k - (1 - e)/k^2), e = exp(-k t) from a 74 entry table + lerp;
 * - no collision: ONE floor plane (the Grunt's feet) the piece lands on at a time found at birth, then lies flat and stops; it lives 1.6-2.4 s and shrinks to nothing in the last
 *   CONFETTI_SHRINK_S (opaque, so no alpha);
 * - tumble on a random axis 6-14 rad/s; the flat shade 0.55 + 0.45 |normal.z| (the flutter flash), 6 flat colours.
 * Cost: 64 x 32 B = 2048 B + 3 fountains, no per-frame allocation, no printf. Skull off: level.c allocates nothing. */
#ifndef DCE_CONFETTI_H
#define DCE_CONFETTI_H

#include <math.h>
#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "dce_mem.h"

enum { CONFETTI_POOL = 64, CONFETTI_STREAM = 32, CONFETTI_MIN_STREAM = 12, CONFETTI_FOUNTAINS = 3, CONFETTI_COLOURS = 6, CONFETTI_EXP_TICKS = 74 };
#define CONFETTI_STREAM_S 1.2f        /* the fountain's length */
#define CONFETTI_HALF_LONG 0.013f     /* the rect is 0.026 x 0.010 wu: half sides */
#define CONFETTI_HALF_SHORT 0.005f
#define CONFETTI_DRAG 5.0f            /* k, 1/s */
#define CONFETTI_GRAVITY 3.2f         /* wu/s^2 (the port's 3.2087) */
#define CONFETTI_SHRINK_S 0.3f
#define CONFETTI_REST_WU 0.004f       /* a landed piece lies this far above the floor (no z fight) */
#define CONFETTI_FPS 30.0f            /* the age clock's tick (OpenCE's 30 Hz) */

/* 6 flat party colours (Cortana): e8423b f2c230 3fb45a 3a7fd6 e85aa8 f4f1ea */
static const uint8_t confetti_rgb[CONFETTI_COLOURS][3] = {
    { 0xe8, 0x42, 0x3b }, { 0xf2, 0xc2, 0x30 }, { 0x3f, 0xb4, 0x5a }, { 0x3a, 0x7f, 0xd6 }, { 0xe8, 0x5a, 0xa8 }, { 0xf4, 0xf1, 0xea },
};

typedef struct {
    float p0[3];          /* where it left the head */
    float floor_z;        /* the floor plane it lands on */
    int16_t v0[3];        /* launch velocity, 1/1024 wu/s */
    uint16_t born;        /* 30 Hz tick of emission (wraps; ages are differences) */
    uint16_t land;        /* landing time after birth, ms; 0xFFFF: it never lands inside its life */
    int8_t axis[3];       /* tumble axis, /127 (normalised at use) */
    uint8_t spin;         /* 6 + spin / 255 * 8 rad/s */
    uint8_t life;         /* 0.01 s */
    uint8_t cp;           /* bits 0-2 colour, bits 3-6 sideways push 1.0 + n / 15 * 1.2, bit 7 spin sign */
} confetti_piece_t;
_Static_assert(sizeof(confetti_piece_t) == 32, "a confetti piece is 32 B");

typedef struct {
    uint8_t live;         /* emitting */
    uint8_t emitted, total;
    int16_t corpse;       /* corpse_pool slot whose head it follows (level.c), -1 none: the fountain stays at its first head */
    uint32_t rng;
    uint32_t owner;       /* the dying actor's id (the seed): corpse slots are reused (corpse.c pick_actor_slot), the fountain follows the slot only while the body in it is still this actor's */
    uint16_t start;       /* 30 Hz tick it began */
    float start_frac;     /* the pool's frac at the start: the fountain's age in seconds = ((clock - start) + (frac - start_frac)) / 30 */
    float head[3];        /* the head now (level.c sets it each frame it can) */
    float floor_z;
} confetti_fountain_t;

typedef struct {
    confetti_piece_t p[CONFETTI_POOL];
    confetti_fountain_t f[CONFETTI_FOUNTAINS];
    uint32_t clock;       /* 30 Hz ticks since the pool was made */
    float frac;           /* 0 .. 1 of the next tick */
    uint32_t end_clock;   /* the tick after which every piece has expired, 0 none made yet */
    uint8_t next;         /* the ring cursor */
    uint8_t pad[3];
    float exp_tab[CONFETTI_EXP_TICKS];   /* exp(-k t) per whole tick, filled by confetti_init: in the pool, so a skull that is off holds none of it */
} confetti_t;

static inline uint32_t confetti_rand(uint32_t *s) {
    uint32_t x = *s ? *s : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}
static inline float confetti_rand01(uint32_t *s) { return (float)(confetti_rand(s) >> 8) * (1.0f / 16777216.0f); }

/* exp(-k t) at t = ticks / 30 s: the table of whole ticks, lerped by the fraction. */
static inline float confetti_exp(const float *table, float ticks) {
    if (!(ticks > 0.0f)) return 1.0f;
    if (ticks >= (float)(CONFETTI_EXP_TICKS - 1)) return table[CONFETTI_EXP_TICKS - 1];
    const int i = (int)ticks;
    const float f = ticks - (float)i;
    return shz_lerpf(table[i], table[i + 1], f);
}

static inline void confetti_init(confetti_t *c) {
    dce_memset(c, 0, sizeof *c);
    for (int i = 0; i < CONFETTI_FOUNTAINS; i++) c->f[i].corpse = -1;
    for (int i = 0; i < CONFETTI_EXP_TICKS; i++) c->exp_tab[i] = expf(-CONFETTI_DRAG * (float)i * (1.0f / CONFETTI_FPS));
}

/* the closed-form offset from the birth at age t seconds (e = exp(-k t)): returns x y z relative to p0 */
static inline void confetti_offset(const confetti_piece_t *p, float t, float e, float out[3]) {
    const float k = CONFETTI_DRAG, ik = 1.0f / k, g = CONFETTI_GRAVITY;
    const float vx = (float)p->v0[0] * (1.0f / 1024.0f), vy = (float)p->v0[1] * (1.0f / 1024.0f), vz = (float)p->v0[2] * (1.0f / 1024.0f);
    const float h2 = shz_vec2_magnitude_sqr(shz_vec2_init(vx, vy)), ih = h2 > 1.0e-8f ? shz_inv_sqrtf(h2) : 0.0f;
    const float s = 1.0f + (float)((p->cp >> 3) & 15) * (1.2f / 15.0f);
    const float slide = s * (t * ik - (1.0f - e) * ik * ik);
    const float om = (1.0f - e) * ik;
    out[0] = vx * om + vx * ih * slide;
    out[1] = vy * om + vy * ih * slide;
    out[2] = (vz + g * ik) * om - g * ik * t;
}

/* the time the piece reaches its floor, ms, or 0xFFFF: the first crossing after the apex, by bisection (once, at birth) */
static inline uint16_t confetti_land_ms(const confetti_piece_t *p, float life) {
    const float k = CONFETTI_DRAG, g = CONFETTI_GRAVITY;
    const float vz = (float)p->v0[2] * (1.0f / 1024.0f), target = p->floor_z + CONFETTI_REST_WU - p->p0[2];
    float o[3], lo = 0.0f, hi = life;
    const float ratio = (vz + g / k) > 0.0f ? (g / k) / (vz + g / k) : 1.0f;
    if (ratio < 1.0f && ratio > 0.0f) lo = -logf(ratio) / k;   /* the apex: z rises before it */
    if (lo > life) return 0xFFFFu;
    confetti_offset(p, hi, expf(-k * hi), o);
    if (o[2] > target) return 0xFFFFu;
    confetti_offset(p, lo, expf(-k * lo), o);
    if (o[2] <= target) return (uint16_t)(lo * 1000.0f);
    for (int i = 0; i < 14; i++) {
        const float mid = 0.5f * (lo + hi);
        confetti_offset(p, mid, expf(-k * mid), o);
        if (o[2] > target) lo = mid; else hi = mid;
    }
    return (uint16_t)(hi * 1000.0f);
}

/* one piece out of the head at `at`; the ring takes the oldest slot */
static inline void confetti_emit_piece(confetti_t *c, confetti_fountain_t *fo, const float at[3]) {
    confetti_piece_t *p = &c->p[c->next];
    c->next = (uint8_t)((c->next + 1u) % CONFETTI_POOL);
    uint32_t *r = &fo->rng;
    dce_memcpy(p->p0, at, 12);
    p->floor_z = fo->floor_z;
    const float speed = 2.0f + 1.2f * confetti_rand01(r);
    const float elev = (78.0f + 10.0f * confetti_rand01(r)) * (3.14159265f / 180.0f);   /* above the horizontal */
    const shz_sincos_t pe = shz_sincosf(elev), ph = shz_sincosf(confetti_rand01(r) * 6.2831853f);
    p->v0[0] = (int16_t)(speed * pe.cos * ph.cos * 1024.0f);
    p->v0[1] = (int16_t)(speed * pe.cos * ph.sin * 1024.0f);
    p->v0[2] = (int16_t)(speed * pe.sin * 1024.0f);
    for (int i = 0; i < 3; i++) p->axis[i] = (int8_t)((int)(confetti_rand(r) % 255u) - 127);
    if (!p->axis[0] && !p->axis[1] && !p->axis[2]) p->axis[2] = 127;
    p->spin = (uint8_t)(confetti_rand(r) & 255u);
    const float life = 1.6f + 0.8f * confetti_rand01(r);
    p->life = (uint8_t)(life * 100.0f + 0.5f);
    p->cp = (uint8_t)((confetti_rand(r) % CONFETTI_COLOURS) | ((confetti_rand(r) % 16u) << 3) | ((confetti_rand(r) & 1u) << 7));
    p->born = (uint16_t)c->clock;
    p->land = confetti_land_ms(p, (float)p->life * 0.01f);
    const uint32_t end = c->clock + (uint32_t)((float)p->life * 0.01f * CONFETTI_FPS) + 2u;
    if (end > c->end_clock) c->end_clock = end;
}

/* a Grunt died: begin a fountain at `head`, `floor_z` its feet. Returns the fountain index. A full set of fountains takes the oldest one over. */
static inline int confetti_start(confetti_t *c, uint32_t seed, int corpse, const float head[3], float floor_z) {
    int slot = -1, emitting = 0;
    for (int i = 0; i < CONFETTI_FOUNTAINS; i++) {
        if (c->f[i].live) emitting++;
        else if (slot < 0) slot = i;
    }
    if (slot < 0) {   /* all three busy: the one furthest along gives way */
        uint8_t best = 0;
        for (int i = 0; i < CONFETTI_FOUNTAINS; i++) if (c->f[i].emitted >= best) { best = c->f[i].emitted; slot = i; }
        emitting--;
    }
    confetti_fountain_t *fo = &c->f[slot];
    dce_memset(fo, 0, sizeof *fo);
    fo->live = 1;
    fo->corpse = (int16_t)corpse;
    fo->rng = seed * 2654435761u + 0x1234567u;
    fo->owner = seed;
    fo->start = (uint16_t)c->clock;
    fo->start_frac = c->frac;
    dce_memcpy(fo->head, head, 12);
    fo->floor_z = floor_z;
    unsigned total = CONFETTI_POOL / (unsigned)(emitting + 1);
    if (total > CONFETTI_STREAM) total = CONFETTI_STREAM;
    if (total < CONFETTI_MIN_STREAM) total = CONFETTI_MIN_STREAM;
    fo->total = (uint8_t)total;
    return slot;
}

/* advance the clock by dt seconds and emit what is due (a piece every STREAM_S / total, the first at once) */
static inline void confetti_step(confetti_t *c, float dt) {
    if (!(dt > 0.0f)) return;
    if (dt > 0.1f) dt = 0.1f;
    c->frac += dt * CONFETTI_FPS;
    const uint32_t whole = (uint32_t)c->frac;
    c->clock += whole;
    c->frac -= (float)whole;
    for (int i = 0; i < CONFETTI_FOUNTAINS; i++) {
        confetti_fountain_t *fo = &c->f[i];
        if (!fo->live) continue;
        const float age = ((float)(uint16_t)((uint16_t)c->clock - fo->start) + (c->frac - fo->start_frac)) * (1.0f / CONFETTI_FPS);
        const float gap = shz_divf_fsrra(CONFETTI_STREAM_S, (float)fo->total);
        while (fo->emitted < fo->total && (float)fo->emitted * gap <= age) {
            confetti_emit_piece(c, fo, fo->head);
            fo->emitted++;
        }
        if (fo->emitted >= fo->total) fo->live = 0;
    }
    /* Everything has expired: clear the slots. A piece's age is a 16 bit tick difference, so a dead piece left in the pool would read young again after 65536 ticks (about 36 minutes of play). */
    if (c->end_clock && c->clock > c->end_clock && !c->f[0].live && !c->f[1].live && !c->f[2].live) {
        dce_memset(c->p, 0, sizeof c->p);
        c->end_clock = 0;
        c->next = 0;
    }
}

static inline int confetti_active(const confetti_t *c) {
    for (int i = 0; i < CONFETTI_FOUNTAINS; i++) if (c->f[i].live) return 1;
    return c->end_clock && c->clock <= c->end_clock;
}

typedef struct { float c[3], u[3], v[3], shade; uint8_t col; } confetti_quad_t;

/* the piece's rectangle now: its centre, the two half-side vectors (shrunk), the flat shade and colour index. 0 when it is not alive. */
static inline int confetti_eval(const confetti_t *c, const confetti_piece_t *p, confetti_quad_t *q) {
    const float ageticks = (float)(uint16_t)((uint16_t)c->clock - p->born) + c->frac;
    const float t = ageticks * (1.0f / CONFETTI_FPS), life = (float)p->life * 0.01f;
    if (p->life == 0 || t >= life || t < 0.0f) return 0;
    const float landed = p->land == 0xFFFFu ? 1.0e9f : (float)p->land * 0.001f;
    const int down = t >= landed;
    const float tt = down ? landed : t;
    float o[3];
    confetti_offset(p, tt, confetti_exp(c->exp_tab, tt * CONFETTI_FPS), o);
    for (int i = 0; i < 3; i++) q->c[i] = p->p0[i] + o[i];
    if (down) q->c[2] = p->floor_z + CONFETTI_REST_WU;
    float scale = (life - t) * (1.0f / CONFETTI_SHRINK_S);
    if (scale > 1.0f) scale = 1.0f;
    const float w = (6.0f + (float)p->spin * (8.0f / 255.0f)) * ((p->cp & 0x80u) ? -1.0f : 1.0f);
    const float ang = (float)(p->born & 255u) * (6.2831853f / 256.0f) + w * (down ? landed : t);
    float kx = (float)p->axis[0], ky = (float)p->axis[1], kz = (float)p->axis[2];
    if (down) { kx = 0.0f; ky = 0.0f; kz = 1.0f; }   /* lying flat: spun about the vertical only, and not any more once down */
    const float il = shz_inv_sqrtf(shz_mag_sqr3f(kx, ky, kz));
    kx *= il; ky *= il; kz *= il;
    const shz_sincos_t sc = shz_sincosf(ang);
    const float cs = sc.cos, sn = sc.sin, omc = 1.0f - cs;
    /* Rodrigues on e1 = (1,0,0) and e2 = (0,1,0) */
    const float u[3] = { cs + kx * kx * omc, kz * sn + ky * kx * omc, -ky * sn + kz * kx * omc };
    const float v[3] = { -kz * sn + kx * ky * omc, cs + ky * ky * omc, kx * sn + kz * ky * omc };
    const float a = CONFETTI_HALF_LONG * scale, b = CONFETTI_HALF_SHORT * scale;
    for (int i = 0; i < 3; i++) { q->u[i] = u[i] * a; q->v[i] = v[i] * b; }
    const float nz = u[0] * v[1] - u[1] * v[0];   /* (u x v).z */
    q->shade = 0.55f + 0.45f * shz_fabsf(nz);
    q->col = (uint8_t)(p->cp & 7u);
    if (q->col >= CONFETTI_COLOURS) q->col = (uint8_t)(CONFETTI_COLOURS - 1);
    return 1;
}

#endif
