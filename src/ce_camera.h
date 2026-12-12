#ifndef CE_CAMERA_H
#define CE_CAMERA_H
/* A Halo CE damage effect's camera impulse and shake on the local player, as OpenCE's
 * effects/player_effects.c starts them (player_effect_update_camera_impulse :1129-1229,
 * player_effect_update_camera_shake :595-624) and draws them
 * (player_effect_get_camera_effect_matrix :984-1118). The values come from the damage effect's
 * jpt! tag (rumble_camera_t). Times are game ticks. Pure math: no KOS, no globals. */
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "rumble.h"     /* rumble_camera_t */
#include "objfunc.h"    /* objfunc_transition, objfunc_periodic: OpenCE's function tables */

#define CEC_TICKS_PER_SECOND 30.0f   /* OpenCE TICKS_PER_SECOND */
#define CEC_FLAT_MIN 1.0e-8f         /* a flattened direction shorter than this has no angle */
#define CEC_TWO_PI 6.2831855f

/* One running effect: OpenCE's stored definition fields and its time left. */
typedef struct {
    int32_t start;          /* the tick it started */
    float duration;         /* ticks, not rounded */
    float inv_duration;     /* 1 / duration, 0 for none */
    float intensity;        /* zero scale factor + (1 - it) x the hit's scale */
    uint8_t curve;          /* the transition function of its fade */
    uint8_t first;          /* drawn at full strength once, then along the curve */
    uint8_t on;             /* started since the last reset */
} cec_timer_t;

typedef struct {
    cec_timer_t impulse;
    cec_timer_t shake;
    float rotation;            /* the impulse's turn at full strength, radians */
    float translation;         /* the impulse's push at full strength, world units */
    float dir[2];              /* the push, camera local: x forward, y left */
    float jitter[3];           /* the impulse's jitter at full strength, camera local */
    float shake_translation;   /* world units at full strength */
    float shake_rotation;      /* radians at full strength */
    float inv_period;          /* 1 / the wobble's period in ticks, 0 for none */
    float weight;              /* the wobble's weight */
    uint8_t periodic;          /* the wobble's periodic function */
    uint32_t seed;             /* the random sequence of the effect */
} cec_state_t;

static inline float cec_random(uint32_t *seed) {   /* 0 .. 1 */
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(*seed >> 8) * (1.0f / 16777216.0f);
}

/* effect_scale_factor (:542): the strength a hit of this scale starts an effect at. */
static inline float cec_intensity(float zero_scale, float scale) {
    return zero_scale + (1.0f - zero_scale) * scale;
}

/* The ticks left (OpenCE's short time_left); 0 before the first start. */
static inline int32_t cec_left(const cec_timer_t *t, int32_t now) {
    if (!t->on)
        return 0;
    return (int32_t)(int16_t)t->duration - (now - t->start);
}

static inline void cec_timer_start(cec_timer_t *t, float seconds, float intensity, int curve,
                                   int32_t now) {
    t->start = now;
    t->duration = seconds * CEC_TICKS_PER_SECOND;
    t->inv_duration = t->duration > 0.0f ? shz_invf(t->duration) : 0.0f;
    t->intensity = intensity;
    t->curve = (uint8_t)curve;
    t->first = 1;
    t->on = 1;
}

/* The x and y of v made a unit vector in out. Returns 0 when v is vertical or zero. */
static inline int cec_flat_unit(const float v[3], float out[2]) {
    const float l2 = v[0] * v[0] + v[1] * v[1];
    if (!(l2 > CEC_FLAT_MIN))
        return 0;
    const float r = shz_inv_sqrtf(l2);
    out[0] = v[0] * r;
    out[1] = v[1] * r;
    return 1;
}

/* The jitter: normalize(direction x up) turned about the direction by a random angle, times a
   random length between the tag's bounds (:1188-1204). */
static inline void cec_jitter(cec_state_t *st, const rumble_camera_t *c) {
    const float span = c->jitter_upper - c->jitter_lower;
    const float length = c->jitter_lower + span * cec_random(&st->seed);
    const shz_sincos_t sc = shz_sincosf(CEC_TWO_PI * cec_random(&st->seed));
    st->jitter[0] = st->dir[1] * sc.cos * length;
    st->jitter[1] = -st->dir[0] * sc.cos * length;
    st->jitter[2] = -sc.sin * length;
}

/* The temporary impulse (:1143-1210). `dir` is the damage's direction, `facing` the view's
   forward, both world. It replaces the running one when that one has run a tick, is weaker, or
   is as strong with less time left; a vertical direction or facing starts nothing. */
static inline void cec_start_impulse(cec_state_t *st, const rumble_camera_t *c, float scale,
                                     const float dir[3], const float facing[3], int32_t now) {
    cec_timer_t *t = &st->impulse;
    const float intensity = cec_intensity(c->impulse_zero_scale, scale);
    const float left = (float)cec_left(t, now);
    const int ending = t->duration > left;
    const int stronger = intensity > t->intensity;
    const float ticks = c->impulse_seconds * CEC_TICKS_PER_SECOND;
    const int longer = intensity >= t->intensity && left < ticks;
    if (!ending && !stronger && !longer)
        return;
    float v[2];
    float w[2];
    if (!cec_flat_unit(dir, v) || !cec_flat_unit(facing, w))
        return;
    /* the signed angle from the facing to the direction, kept as its cosine and sine */
    st->dir[0] = w[0] * v[0] + w[1] * v[1];
    st->dir[1] = w[0] * v[1] - w[1] * v[0];
    cec_timer_start(t, c->impulse_seconds, intensity, c->impulse_transition, now);
    st->rotation = c->impulse_rotation;
    st->translation = c->impulse_translation;
    cec_jitter(st, c);
}

/* The shake (:595-624), a hit's or a shot's: replaces the running one when that one has less time
   left than the new one lasts, or is weaker. One shake at a time, as OpenCE's player effect. */
static void cec_start_shake(cec_state_t *st, const rumble_shake_t *s, float scale, int32_t now) {
    cec_timer_t *t = &st->shake;
    const float intensity = cec_intensity(s->zero_scale, scale);
    const float left = (float)cec_left(t, now);
    const int shorter = left < s->seconds * CEC_TICKS_PER_SECOND;
    if (!shorter && !(intensity > t->intensity))
        return;
    cec_timer_start(t, s->seconds, intensity, s->falloff, now);
    st->shake_translation = s->translation;
    st->shake_rotation = s->rotation;
    const float period = s->period * CEC_TICKS_PER_SECOND;
    st->inv_period = period > 0.0f ? shz_invf(period) : 0.0f;
    st->weight = s->weight;
    st->periodic = s->periodic;
}

/* The permanent impulse (:1213-1228): the turn the hit adds to the player's aim for good, yaw
   (left positive) and pitch (up positive). `dir` is the damage's unit direction, `facing` the
   view's forward, both world. */
static inline void cec_permanent(const rumble_camera_t *c, float scale, const float dir[3],
                                 const float facing[3], float *yaw, float *pitch) {
    const float k = cec_intensity(c->permanent_zero_scale, scale) * c->permanent_angle;
    const float left_dot = -facing[1] * dir[0] + facing[0] * dir[1];   /* (up x facing) . dir */
    const float ahead_dot = facing[0] * dir[0] + facing[1] * dir[1] + facing[2] * dir[2];
    *yaw = left_dot * k;
    *pitch = ahead_dot * k;
}

/* effect_scale_value (:839-848) at `now`: 1 on the first draw, then the fade's curve of the time
   left times the start's intensity. Returns 0 once it is over. */
__attribute__((noinline, unused)) static float cec_scale(cec_timer_t *t, int32_t now) {
    if (!t->on)
        return 0.0f;
    if (now < t->start) {   /* the clock went back (a new map, a revert) */
        t->on = 0;
        return 0.0f;
    }
    if (t->first) {
        t->first = 0;
        return 1.0f;
    }
    const int32_t left = cec_left(t, now);
    if (left <= 0) {
        t->on = 0;
        return 0.0f;
    }
    const float elapsed = t->duration - (float)left;
    return objfunc_transition(t->curve, 1.0f - elapsed * t->inv_duration) * t->intensity;
}

/* The impulse at `now`, camera local (x forward, y left, z up): the camera turns by *angle about
   `axis` (up x the push) and moves by `offset` (the push and the jitter). 0: nothing to draw. */
static inline int cec_impulse(cec_state_t *st, int32_t now, float axis[3], float *angle,
                              float offset[3]) {
    const float s = cec_scale(&st->impulse, now);
    if (!(s > 0.0f))
        return 0;
    axis[0] = -st->dir[1];
    axis[1] = st->dir[0];
    axis[2] = 0.0f;
    *angle = s * st->rotation;
    offset[0] = (st->dir[0] * st->translation + st->jitter[0]) * s;
    offset[1] = (st->dir[1] * st->translation + st->jitter[1]) * s;
    offset[2] = st->jitter[2] * s;
    return 1;
}

/* A random unit vector, uniform on the sphere: a random height and a random turn about z. */
static inline void cec_unit(uint32_t *seed, float v[3]) {
    const float z = 2.0f * cec_random(seed) - 1.0f;
    const float r = shz_sqrtf(shz_fmaxf(1.0f - z * z, 0.0f));
    const shz_sincos_t sc = shz_sincosf(CEC_TWO_PI * cec_random(seed));
    v[0] = r * sc.cos;
    v[1] = r * sc.sin;
    v[2] = z;
}

/* The shake at `now` (:1043-1112): a turn by *angle about a random axis and a move along a random
   direction, scaled by the fade and the wobble. The directions are new each tick and the same
   within one, as OpenCE rolls them once a tick; random either way, they are taken camera local.
   0: nothing to draw. */
static inline int cec_shake(cec_state_t *st, int32_t now, float axis[3], float *angle,
                            float offset[3]) {
    cec_timer_t *t = &st->shake;
    const float s = cec_scale(t, now);
    if (!(s > 0.0f))
        return 0;
    const float elapsed = t->duration - (float)cec_left(t, now);
    const float wave = objfunc_periodic(st->periodic, elapsed * st->inv_period);
    const float magnitude = (wave * st->weight + (1.0f - st->weight)) * s;
    *angle = shz_fmaxf(magnitude * st->shake_rotation, 0.0f);
    const float distance = shz_fmaxf(magnitude * st->shake_translation, 0.0f);
    uint32_t seed = st->seed ^ ((uint32_t)now * 0x9E3779B1u);
    float *const units[2] = { axis, offset };
    for (int k = 0; k < 2; k++)
        cec_unit(&seed, units[k]);
    for (int i = 0; i < 3; i++)
        offset[i] *= distance;
    return *angle > 0.0f || distance > 0.0f;
}

/* Effect `k` at `now`: 0 the impulse, 1 the shake, both as a turn about a camera local axis and a
   camera local move. 0: nothing to draw. */
static inline int cec_effect(cec_state_t *st, int k, int32_t now, float axis[3], float *angle,
                             float offset[3]) {
    if (k == 0)
        return cec_impulse(st, now, axis, angle, offset);
    return cec_shake(st, now, axis, angle, offset);
}

__attribute__((noinline, unused)) static void cec_reset(cec_state_t *st) {
    st->impulse.on = 0;
    st->shake.on = 0;
    st->impulse.duration = 0.0f;
    st->shake.duration = 0.0f;
    st->impulse.intensity = 0.0f;
    st->shake.intensity = 0.0f;
}

#endif
