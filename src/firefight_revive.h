/* FIREFIGHT, the downed state and the revive circle (docs: D:/tmp/patches/d2_allies_plan.md piece R). Portable (no KOS), host tested by tests/firefight_revive_test.c.
 * DEPARTURE, not OpenCE: OpenCE has no Firefight and no downed state. A player (or a bot) who dies while a friend is alive is DOWNED for 30 s; a friend who stands inside the circle on the
 * ground around the body and is CROUCHED for 5 s revives it. The circle is flat primitives (an orange-white ring and a pulsing fill, progress = an arc of the ring that fills), drawn additive by
 * the level, no texture, no VRAM. Sounds are OpenCE's own and already in the host paks: sound\sfx\ui\shield_charge (the unit HUD's shield recharge, hud_unit.c:435-468 -> hud_sounds.c:55) while
 * the revive runs, the health pack's pickup sound (equipment.c:64 equipment_handle_pickup) when it is done; the level plays them. */
#ifndef DCE_FIREFIGHT_REVIVE_H
#define DCE_FIREFIGHT_REVIVE_H

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#define FFV_DOWNED_SECONDS 30.0f   /* the countdown to death */
#define FFV_REVIVE_SECONDS 5.0f    /* a crouching friend inside the circle fills the progress in this long */
#define FFV_DECAY_SECONDS 10.0f    /* with nobody in the circle the progress falls back in this long (it does not reset at once) */
#define FFV_RADIUS 1.4f            /* the circle on the ground, wu */
#define FFV_INVULN_SECONDS 2.0f    /* after the revive */
#define FFV_HEALTH 0.5f            /* what comes back: half the health and half the shield (a fraction of the maximum) */
#define FFV_SHIELD 0.5f
#define FFV_SEGMENTS 48            /* the ring's arc */
#define FFV_FILL_SEGMENTS 24

enum { FFV_NONE, FFV_DOWNED };
enum { FFV_EV_NONE, FFV_EV_REVIVED, FFV_EV_EXPIRED };

typedef struct {
    uint8_t state;
    float downed_left;     /* seconds to death */
    float progress;        /* 0..1 */
    float invuln;          /* seconds of invulnerability left after a revive (the level reads it) */
    float clock;           /* the pulse phase, seconds */
    float pos[3];          /* the body */
} ffv_t;

static inline void ffv_reset(ffv_t *v) { memset(v, 0, sizeof(*v)); }
static inline void ffv_start(ffv_t *v, const float pos[3]) {
    memset(v, 0, sizeof(*v));
    v->state = FFV_DOWNED;
    v->downed_left = FFV_DOWNED_SECONDS;
    memcpy(v->pos, pos, sizeof(v->pos));
}

/* Inside the circle: the distance on the ground (z ignored, a revive is not a climb). A zero distance is inside (shz_sqrtf has the zero test; shz_vec2_magnitude does not). */
static inline int ffv_inside(const ffv_t *v, const float who[3]) {
    return shz_vec2_distance_sqr(shz_vec2_init(who[0], who[1]), shz_vec2_init(v->pos[0], v->pos[1])) <= FFV_RADIUS * FFV_RADIUS;
}

/* One tick of dt seconds. reviver: a living friend inside the circle (the level decides who: the player, a bot); crouched: it is crouched now. Returns FFV_EV_REVIVED the tick the progress fills
 * (the body is then up: state NONE, invuln set), FFV_EV_EXPIRED the tick the countdown ends (state NONE, the body stays dead). invuln counts down after a revive whatever the state. */
/* rate: how fast this reviver fills the progress, 1 = FFV_REVIVE_SECONDS (OUTPOST: a MEDIC, the MED BAY, an affinity tier revive faster; src/outpost_caps.h caps it). */
static inline int ffv_step_rate(ffv_t *v, float dt, int reviver, int crouched, float rate) {
    if (!(dt > 0.0f)) return FFV_EV_NONE;
    v->clock += dt;
    if (v->invuln > 0.0f) { v->invuln -= dt; if (v->invuln < 0.0f) v->invuln = 0.0f; }
    if (v->state != FFV_DOWNED) return FFV_EV_NONE;
    if (reviver && crouched) {
        v->progress += dt * (rate > 0.0f ? rate : 1.0f) / FFV_REVIVE_SECONDS;   /* her playtest 2: the death countdown is paused while a friend revives (it runs on when nobody is crouched in the circle) */
    } else {
        v->downed_left -= dt;
        v->progress -= dt / FFV_DECAY_SECONDS;
        if (v->progress < 0.0f) v->progress = 0.0f;
    }
    if (v->progress >= 1.0f) {
        v->state = FFV_NONE; v->progress = 0.0f; v->downed_left = 0.0f; v->invuln = FFV_INVULN_SECONDS;
        return FFV_EV_REVIVED;
    }
    if (v->downed_left <= 0.0f) { v->state = FFV_NONE; v->downed_left = 0.0f; return FFV_EV_EXPIRED; }
    return FFV_EV_NONE;
}
static inline int ffv_step(ffv_t *v, float dt, int reviver, int crouched) { return ffv_step_rate(v, dt, reviver, crouched, 1.0f); }

/* ---- the circle, as triangles on the ground ----
 * Look (a choice, not matched to a render of the Pillar of Autumn's engine bloom; the a10 material is scenery\vehicles\poa\shaders\poa engine exhaust, an additive hot exhaust): an orange-white
 * concentric ring. The ring is FFV_SEGMENTS quads between r 1.28 and 1.40 wu; the first `progress` of them (clockwise from the top) are lit white-hot, the rest dim orange; the fill is a disc of r
 * 1.20 that pulses (25..45 % alpha) from a white-hot core (alpha 45 % at the centre fading to 8 % at the rim) and the whole ring pulses 70..100 % at 1.5 Hz. Triangle vertices are x, y relative to
 * the body (the level adds the body's x, y and a z on the ground); colours are ARGB, additive. */
#define FFV_RING_IN 1.28f
#define FFV_RING_OUT 1.40f
#define FFV_FILL_R 1.20f
typedef struct { float x[3], y[3]; uint32_t argb[3]; } ffv_tri_t;
#define FFV_MAX_TRIS (FFV_SEGMENTS * 2 + FFV_FILL_SEGMENTS)
typedef struct { unsigned count; ffv_tri_t tri[FFV_MAX_TRIS]; } ffv_geo_t;

static inline uint32_t ffv_argb(float a, float r, float g, float b) {
    a = a < 0 ? 0 : a > 1 ? 1 : a; r = r < 0 ? 0 : r > 1 ? 1 : r; g = g < 0 ? 0 : g > 1 ? 1 : g; b = b < 0 ? 0 : b > 1 ? 1 : b;
    return ((uint32_t)(a * 255.0f + 0.5f) << 24) | ((uint32_t)(r * 255.0f + 0.5f) << 16) | ((uint32_t)(g * 255.0f + 0.5f) << 8) | (uint32_t)(b * 255.0f + 0.5f);
}

static inline void ffv_build(const ffv_t *v, ffv_geo_t *out) {
    out->count = 0;
    const float pulse = 0.5f + 0.5f * shz_sinf(v->clock * 6.2831853f * 1.5f);   /* 0..1 at 1.5 Hz */
    const float ring_a = 0.70f + 0.30f * pulse, fill_a = 0.25f + 0.20f * pulse;
    const float lit = v->progress * (float)FFV_SEGMENTS;
    for (int i = 0; i < FFV_SEGMENTS; i++) {
        const float a0 = -1.5707963f + 6.2831853f * (float)i / (float)FFV_SEGMENTS, a1 = -1.5707963f + 6.2831853f * (float)(i + 1) / (float)FFV_SEGMENTS;
        const shz_sincos_t s0 = shz_sincosf(a0), s1 = shz_sincosf(a1);
        const float on = (float)i + 1.0f <= lit ? 1.0f : (float)i >= lit ? 0.0f : lit - (float)i;   /* the segment being filled is partly lit */
        const uint32_t c = ffv_argb(ring_a, 1.0f, 0.55f + 0.40f * on, 0.12f + 0.68f * on);   /* orange (1, .55, .12) -> white-hot (1, .95, .8) */
        ffv_tri_t *t = &out->tri[out->count++];
        t->x[0] = s0.cos * FFV_RING_IN; t->y[0] = s0.sin * FFV_RING_IN;
        t->x[1] = s0.cos * FFV_RING_OUT; t->y[1] = s0.sin * FFV_RING_OUT;
        t->x[2] = s1.cos * FFV_RING_OUT; t->y[2] = s1.sin * FFV_RING_OUT;
        t->argb[0] = t->argb[1] = t->argb[2] = c;
        t = &out->tri[out->count++];
        t->x[0] = s0.cos * FFV_RING_IN; t->y[0] = s0.sin * FFV_RING_IN;
        t->x[1] = s1.cos * FFV_RING_OUT; t->y[1] = s1.sin * FFV_RING_OUT;
        t->x[2] = s1.cos * FFV_RING_IN; t->y[2] = s1.sin * FFV_RING_IN;
        t->argb[0] = t->argb[1] = t->argb[2] = c;
    }
    for (int i = 0; i < FFV_FILL_SEGMENTS; i++) {   /* the fill: a fan from a white-hot centre to a faint orange rim */
        const float a0 = 6.2831853f * (float)i / (float)FFV_FILL_SEGMENTS, a1 = 6.2831853f * (float)(i + 1) / (float)FFV_FILL_SEGMENTS;
        const shz_sincos_t s0 = shz_sincosf(a0), s1 = shz_sincosf(a1);
        ffv_tri_t *t = &out->tri[out->count++];
        t->x[0] = 0.0f; t->y[0] = 0.0f;
        t->x[1] = s0.cos * FFV_FILL_R; t->y[1] = s0.sin * FFV_FILL_R;
        t->x[2] = s1.cos * FFV_FILL_R; t->y[2] = s1.sin * FFV_FILL_R;
        t->argb[0] = ffv_argb(fill_a, 1.0f, 0.95f, 0.80f);
        t->argb[1] = t->argb[2] = ffv_argb(fill_a * 0.18f, 1.0f, 0.55f, 0.12f);
    }
}

#endif
