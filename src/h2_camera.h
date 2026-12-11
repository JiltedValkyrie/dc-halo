#ifndef H2_CAMERA_H
#define H2_CAMERA_H
/* #582 Halo 2 camera impulse (the view kick) and camera shake of a Halo 2 arena's guns: the firing damage effect of each barrel on the shooter, and the
 * damage effect of a hit or of a blast on the player. Halo 2 decomp src/unknown_153950.cpp: function_153d10 starts both, function_154df0 the impulse,
 * function_155240 the shake, function_1546f0 draws them (function_1544e0 the shake's random turn and move). Values: the jpt! fields (+0x74 impulse,
 * +0x8C shake; tools/assets/h2_weapon.py read_camera), one row each in weapons.bin's CAM1 section (weapon.h wpn_h2_cam_t).
 * Halo 2 times both in ticks, the start priority is 1.0 on every call this port makes (damage.cpp:1066, unit_object_type.cpp:3389), and nothing scales
 * by the hit's strength or the distance to a blast. Pure math, host tested (tests/h2_camera_test.c). Portable C: the includer defines RF_SQRTF and
 * RF_COSF (rumble_fire.h) and H2C_SINCOS(angle, s, c). */
#include <stdint.h>
#include "rumble_fire.h"   /* rf_curve: Halo 2's function_17ca10 curves 0 to 5 */

#define H2C_TICKS_PER_SECOND 30.0f

typedef struct {   /* one damage effect's camera fields (weapon.h wpn_h2_cam_t has the same first words) */
    float impulse_seconds, impulse_rotation, pushback, jitter_lo, jitter_hi;
    float shake_seconds, shake_translation, shake_rotation;
    uint8_t fade, falloff;
} h2c_def_t;

typedef struct {
    int32_t start;                /* the game tick it started */
    float duration;               /* ticks (seconds x 30, not rounded: Halo 2 keeps the float for the curve) */
    int16_t timer;                /* ticks left at the start: the impulse truncates, the shake rounds */
    uint8_t curve, on;
    float rotation, pushback;     /* the impulse only */
    float fwd[2], jitter[3];      /* the impulse only: the push's direction and the jitter, camera local (x forward, y left, z up) */
    float translation;            /* the shake only */
} h2c_effect_t;

typedef struct { h2c_effect_t impulse, shake; uint32_t seed; } h2c_state_t;

static inline float h2c_random(uint32_t *seed) {   /* 0 .. 1 */
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(*seed >> 8) * (1.0f / 16777216.0f);
}

static inline int32_t h2c_left(const h2c_effect_t *e, int32_t now) {   /* ticks left, 0 when off */
    if (!e->on) return 0;
    const int32_t left = (int32_t)e->timer - (now - e->start);
    return left > 0 ? left : 0;
}

/* function_153d10 at priority 1. `dir` is the direction the effect pushes the camera, world (the firing kick: minus the aim; a hit: the damage's travel
 * direction; a blast: from its centre to the player); `facing` the view's forward, world. Both are flattened: a vertical or zero one starts no impulse
 * (function_154df0 :439), the shake starts anyway. A new effect replaces the running one only when it lasts longer than the ticks the old one has left
 * (:422, :503; equal priorities). */
static inline void h2c_start(h2c_state_t *st, const h2c_def_t *d, const float dir[3], const float facing[3], int32_t now) {
    const float D = d->impulse_seconds * H2C_TICKS_PER_SECOND;
    if (dir && D > 0.0f && D > (float)h2c_left(&st->impulse, now)) {
        float v[2] = { dir[0], dir[1] }, w[2] = { facing[0], facing[1] };
        const float lv = v[0] * v[0] + v[1] * v[1], lw = w[0] * w[0] + w[1] * w[1];
        if (lv > 1e-8f && lw > 1e-8f) {
            const float iv = 1.0f / RF_SQRTF(lv), iw = 1.0f / RF_SQRTF(lw);
            v[0] *= iv; v[1] *= iv; w[0] *= iw; w[1] *= iw;
            h2c_effect_t *e = &st->impulse;
            /* the signed angle from the facing to the direction (:441-454), kept as its cosine and sine: (cos a, sin a, 0) is the push, camera local */
            e->fwd[0] = w[0] * v[0] + w[1] * v[1];
            e->fwd[1] = w[0] * v[1] - w[1] * v[0];
            /* the jitter: normalize(forward x up) turned about the forward by a random angle, times a random length (:464-490) */
            const float len = d->jitter_lo + (d->jitter_hi - d->jitter_lo) * h2c_random(&st->seed);
            float s, c;
            H2C_SINCOS(6.2831855f * h2c_random(&st->seed), s, c);
            e->jitter[0] = e->fwd[1] * c * len;
            e->jitter[1] = -e->fwd[0] * c * len;
            e->jitter[2] = -s * len;
            e->start = now; e->duration = D; e->timer = (int16_t)D; e->curve = d->fade; e->on = e->timer > 0;
            e->rotation = d->impulse_rotation; e->pushback = d->pushback;
        }
    }
    const float S = d->shake_seconds * H2C_TICKS_PER_SECOND;
    if (S > 0.0f && S > (float)h2c_left(&st->shake, now)) {
        h2c_effect_t *e = &st->shake;
        e->start = now; e->duration = S; e->timer = (int16_t)(S + 0.5f); e->curve = d->falloff; e->on = e->timer > 0;
        e->rotation = d->shake_rotation; e->translation = d->shake_translation;
    }
}

/* the amount at `now`: 1 in the tick it started, then the curve of the time left (function_1546f0 :794-799, :820-824); 0 once over */
static inline float h2c_amount(h2c_effect_t *e, int32_t now) {
    if (!e->on) return 0.0f;
    const int32_t ran = now - e->start;
    if (ran < 0) { e->on = 0; return 0.0f; }   /* the clock went back (a new match) */
    if (ran == 0) return 1.0f;
    const int32_t timer = (int32_t)e->timer - ran;
    if (timer <= 0) { e->on = 0; return 0.0f; }
    return rf_curve(e->curve, 1.0f - (e->duration - (float)timer) / e->duration);
}

/* The impulse at `now`, camera local (x forward, y left, z up): the camera turns by *angle about `axis` (up x forward) and moves by `offset` (the
 * jitter and the push back, both times the amount). Returns 0 when there is nothing to draw. */
static inline int h2c_impulse(h2c_state_t *st, int32_t now, float axis[3], float *angle, float offset[3]) {
    h2c_effect_t *e = &st->impulse;
    const float a = h2c_amount(e, now);
    if (a <= 0.0f) return 0;
    axis[0] = -e->fwd[1]; axis[1] = e->fwd[0]; axis[2] = 0.0f;
    *angle = a * e->rotation;
    for (int i = 0; i < 2; i++) offset[i] = (e->jitter[i] + e->fwd[i] * e->pushback) * a;
    offset[2] = e->jitter[2] * a;
    return 1;
}

/* A random unit vector (rejection sampling in the unit ball). */
static inline void h2c_unit(uint32_t *seed, float v[3]) {
    for (int k = 0; k < 16; k++) {
        for (int i = 0; i < 3; i++) v[i] = 2.0f * h2c_random(seed) - 1.0f;
        const float q = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        if (q > 1e-4f && q <= 1.0f) {
            const float r = 1.0f / RF_SQRTF(q);
            for (int i = 0; i < 3; i++) v[i] *= r;
            return;
        }
    }
    v[0] = 0.0f; v[1] = 0.0f; v[2] = 1.0f;
}

/* The shake at `now`: a turn by *angle about a random axis and a move of *distance along a random direction, both new on every draw (function_1544e0).
 * Halo 2's wobble term is left out: its weight is 0 on every arena effect (the converter says so when one is not). */
static inline int h2c_shake(h2c_state_t *st, int32_t now, float axis[3], float *angle, float dir[3], float *distance) {
    h2c_effect_t *e = &st->shake;
    const float a = h2c_amount(e, now);
    if (a <= 0.0f) return 0;
    *angle = e->rotation * a;
    *distance = e->translation * a;
    h2c_unit(&st->seed, axis);
    h2c_unit(&st->seed, dir);
    return *angle > 0.0f || *distance > 0.0f;
}

static inline void h2c_reset(h2c_state_t *st) { st->impulse.on = 0; st->shake.on = 0; }

#endif
