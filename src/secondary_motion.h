/* Cortana's chest secondary motion ("CHEST MOTION"): a damped spring on her chest, driven by the model's own motion. Portable (no KOS / PVR), host
 * tested by tests/secondary_motion_test.c. level.c owns the states (one per Cortana placement), calls jig_update once per frame per placement with the
 * posed chest and adds jig_offset_model() to the vertices her mesh weighted for it (the vertex pad byte, tools/assets/jiggle_weights.py).
 *
 * DEPARTURE, not OpenCE: OpenCE has no secondary motion. The user asked for it (2026-10-22, "Go full DOA2": a community request); the lead approved it as
 * a kill-switched feature on the Halo 2 Cortana model only. Her animations stay OpenCE's; this only moves a small group of vertices on top of them.
 * No SH4ZAM function is a spring: the integrator is scalar (a few flops a frame); the vectors use SH4ZAM.
 *
 * What drives it: the posed chest (the spine1 node) in WORLD space, never the camera: the anchor position and the chest frame's rotation, both from the
 * placement matrix times the node's pose. From frame to frame the anchor's velocity and the chest's angular velocity change; the change is the push
 * (an impulse, so it does not depend on the frame rate): starting, stopping, a step's bob, a turn starting or stopping. A body at constant velocity or
 * at constant turn rate gives no push. Everything is measured in body heights (the placement scale and the model's height divided out), so Cortana
 * at scale 5 (the c40 cutscene) moves like Cortana at scale 1.
 * Time is the caller's clock in milliseconds that stands still while the game is paused: no elapsed time, no step, the spring is frozen where it is.
 * Bounds: the offset is capped on every axis (JIG_CAP_H), the speed is capped, a cut or a teleport (a jump of the anchor or of the chest's facing in one
 * update), a clock that goes back, a long gap or a NaN reseeds the state with no push. */
#ifndef SECONDARY_MOTION_H
#define SECONDARY_MOTION_H

#include <stdint.h>

#include <sh4zam/shz_sh4zam.h>

#ifndef CORTANA_JIGGLE
#define CORTANA_JIGGLE 1   /* kill switch: 0 compiles the feature out (level.c) */
#endif

/* ---- the look: every number the feel depends on, retuned here and nowhere else ("Go full DOA2": bold, springy, 3 to 5 bounces) ---- */
#define JIG_FREQ_HZ 3.5f           /* the spring's natural frequency */
#define JIG_ZETA 0.15f             /* damping ratio: 0.15 rings 3 to 5 times before it settles (a DOA2 bounce) */
#define JIG_GAIN_MOVE 1.6f         /* the push of an anchor velocity change, in body heights per second per body height per second */
#define JIG_GAIN_TURN 5.0f         /* the push of a turn start or stop (the chest's lever arm is short, so the gain is large) */
#define JIG_AXIS_GAIN_X 0.7f       /* the chest's own axes: x forward, y left, z up (model space of the rig) */
#define JIG_AXIS_GAIN_Y 0.8f
#define JIG_AXIS_GAIN_Z 1.0f
#define JIG_CAP_X 0.040f           /* the largest offset on each axis, in body heights (4 to 5 percent of her height: the vertex weights fade out inside it) */
#define JIG_CAP_Y 0.040f
#define JIG_CAP_Z 0.050f
#define JIG_SPEED_MAX_H 2.5f       /* the largest speed of the offset, body heights per second */
#define JIG_HEIGHT 0.18f           /* Cortana's height in model units (the retargeted H2 mesh, 0.182) */
#define JIG_ARM_X 0.018f           /* the chest's lever arm from the spine axis in the chest frame (model units): the turn's push is dw x arm */
#define JIG_ARM_Y 0.0f
#define JIG_ARM_Z 0.004f
#define JIG_CHEST_NODE 6           /* the rig's bip01 spine1 (same node table in a10 / d40 cortana and b40 / c40 halo_enhanced) */
#define JIG_BIND_X 0.0f            /* the chest's centre in the bind pose, model units: the anchor is the pose of this point */
#define JIG_BIND_Y 0.0f
#define JIG_BIND_Z 0.130f
/* ---- the safety bounds ---- */
#define JIG_CUT_H 0.60f            /* a jump of the anchor of more than this many body heights in one update is a cut */
#define JIG_CUT_COS (-0.17f)       /* a rotation of the chest by more than about 100 degrees in one update is a cut */
#define JIG_GAP_MS 250u            /* a longer gap (a load, a hitch) reseeds the state */
#define JIG_STEP_S (1.0f / 60.0f)  /* the integrator's step */
#define JIG_MAX_SUBSTEPS 6

typedef struct {
    float x[3], v[3];   /* the offset (body heights) and its speed, in the chest frame */
    float p[3];         /* the anchor, world space */
    float r[9];         /* the chest frame in world space, row major, columns = the chest's x y z axes */
    float u[3];         /* the anchor's velocity, world units per second */
    float w[3];         /* the chest's angular velocity, world, radians per second */
    uint32_t ms;        /* the clock of the last update */
    uint8_t seeded;     /* p / r / ms are valid */
    uint8_t have_motion;/* u / w are valid (a second sample was taken) */
} jig_state_t;

static inline void jig_reset(jig_state_t *s) {
    for (int i = 0; i < 3; i++) s->x[i] = s->v[i] = s->p[i] = s->u[i] = s->w[i] = 0.0f;
    for (int i = 0; i < 9; i++) s->r[i] = (i % 4 == 0) ? 1.0f : 0.0f;
    s->ms = 0;
    s->seeded = s->have_motion = 0;
}

static inline int jig_finite(float f) { return f - f == 0.0f; }   /* false for NaN and infinity */

static inline shz_vec3_t jig_col(const float *r, int c) { return shz_vec3_init(r[c], r[3 + c], r[6 + c]); }

/* world vector -> the chest frame (R^T * v) */
static inline shz_vec3_t jig_to_chest(const float *r, shz_vec3_t v) {
    return shz_vec3_init(shz_vec3_dot(jig_col(r, 0), v), shz_vec3_dot(jig_col(r, 1), v), shz_vec3_dot(jig_col(r, 2), v));
}

/* The spring offset in the chest frame, model units. */
static inline void jig_offset_model(const jig_state_t *s, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = s->x[i] * JIG_HEIGHT;
}

/* How far from rest the spring is: 0 when settled (the caller skips the vertex work then). */
static inline float jig_amount(const jig_state_t *s) {
    return shz_fabsf(s->x[0]) + shz_fabsf(s->x[1]) + shz_fabsf(s->x[2]);
}

/* One frame. anchor: the chest centre in world units; rot: the chest frame in world space (row major 3 x 3, orthonormal up to the placement scale,
 * which the caller leaves out); scale: the placement scale; ms: the clock (stands still while paused). */
static inline void jig_update(jig_state_t *s, const float anchor[3], const float rot[9], float scale, uint32_t ms) {
    int ok = jig_finite(scale) && scale > 1e-6f;
    for (int i = 0; i < 3 && ok; i++) ok = jig_finite(anchor[i]);
    for (int i = 0; i < 9 && ok; i++) ok = jig_finite(rot[i]);
    if (!ok) { jig_reset(s); return; }
    const float height = JIG_HEIGHT * scale;   /* her height in world units */
    if (s->seeded) {
        if (ms == s->ms) return;   /* no time passed (paused): frozen where it is */
        if (ms < s->ms || ms - s->ms > JIG_GAP_MS) s->seeded = 0;
    }
    if (s->seeded) {   /* a cut: the anchor jumped, or the chest turned round in one update */
        const shz_vec3_t d = shz_vec3_init(anchor[0] - s->p[0], anchor[1] - s->p[1], anchor[2] - s->p[2]);
        const float tr = rot[0] * s->r[0] + rot[1] * s->r[1] + rot[2] * s->r[2] + rot[3] * s->r[3] + rot[4] * s->r[4] + rot[5] * s->r[5] +
                         rot[6] * s->r[6] + rot[7] * s->r[7] + rot[8] * s->r[8];   /* trace of R * Rprev^T */
        if (shz_vec3_dot(d, d) > JIG_CUT_H * JIG_CUT_H * height * height || (tr - 1.0f) * 0.5f < JIG_CUT_COS) s->seeded = 0;
    }
    if (!s->seeded) {   /* the first sample, or a reseed: remember where she is, no push */
        for (int i = 0; i < 3; i++) { s->x[i] = s->v[i] = s->u[i] = s->w[i] = 0.0f; s->p[i] = anchor[i]; }
        for (int i = 0; i < 9; i++) s->r[i] = rot[i];
        s->ms = ms;
        s->seeded = 1;
        s->have_motion = 0;
        return;
    }
    const float dt = (float)(ms - s->ms) * 0.001f;
    const shz_vec3_t u = shz_vec3_scale(shz_vec3_init(anchor[0] - s->p[0], anchor[1] - s->p[1], anchor[2] - s->p[2]), 1.0f / dt);
    /* the chest's angular velocity: the skew part of R * Rprev^T (its sine times the axis), scaled up by theta / sin(theta) */
    float q[9];   /* R * Rprev^T */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            q[i * 3 + j] = rot[i * 3] * s->r[j * 3] + rot[i * 3 + 1] * s->r[j * 3 + 1] + rot[i * 3 + 2] * s->r[j * 3 + 2];
    shz_vec3_t axis = shz_vec3_init(0.5f * (q[7] - q[5]), 0.5f * (q[2] - q[6]), 0.5f * (q[3] - q[1]));   /* sin(theta) * axis */
    const float sin_t = shz_sqrtf(shz_vec3_dot(axis, axis));
    const float cos_t = 0.5f * (q[0] + q[4] + q[8] - 1.0f);
    shz_vec3_t w = shz_vec3_init(0.0f, 0.0f, 0.0f);
    if (sin_t > 1e-7f) w = shz_vec3_scale(axis, shz_atan2f(sin_t, cos_t) / sin_t / dt);
    if (s->have_motion) {   /* the push: the change of the chest's velocity, in the chest frame, in body heights */
        const float inv_h = 1.0f / height;
        const shz_vec3_t du = jig_to_chest(rot, shz_vec3_scale(shz_vec3_sub(u, shz_vec3_init(s->u[0], s->u[1], s->u[2])), inv_h));
        const shz_vec3_t dw = jig_to_chest(rot, shz_vec3_sub(w, shz_vec3_init(s->w[0], s->w[1], s->w[2])));
        const shz_vec3_t arm = shz_vec3_scale(shz_vec3_init(JIG_ARM_X, JIG_ARM_Y, JIG_ARM_Z), 1.0f / JIG_HEIGHT);
        const shz_vec3_t turn = shz_vec3_cross(dw, arm);
        s->v[0] -= JIG_AXIS_GAIN_X * (JIG_GAIN_MOVE * du.x + JIG_GAIN_TURN * turn.x);
        s->v[1] -= JIG_AXIS_GAIN_Y * (JIG_GAIN_MOVE * du.y + JIG_GAIN_TURN * turn.y);
        s->v[2] -= JIG_AXIS_GAIN_Z * (JIG_GAIN_MOVE * du.z + JIG_GAIN_TURN * turn.z);
    }
    /* the spring over this frame: semi-implicit Euler in steps of at most JIG_STEP_S */
    const float wn = 6.2831853f * JIG_FREQ_HZ, k = wn * wn, c = 2.0f * JIG_ZETA * wn;
    int n = (int)(dt / JIG_STEP_S + 0.999f);
    n = n < 1 ? 1 : n > JIG_MAX_SUBSTEPS ? JIG_MAX_SUBSTEPS : n;
    const float h = dt / (float)n;
    static const float cap[3] = { JIG_CAP_X, JIG_CAP_Y, JIG_CAP_Z };
    for (int step = 0; step < n; step++)
        for (int i = 0; i < 3; i++) {
            s->v[i] += (-k * s->x[i] - c * s->v[i]) * h;
            s->v[i] = shz_clampf(s->v[i], -JIG_SPEED_MAX_H, JIG_SPEED_MAX_H);
            s->x[i] += s->v[i] * h;
            if (s->x[i] > cap[i]) { s->x[i] = cap[i]; if (s->v[i] > 0.0f) s->v[i] = 0.0f; }
            else if (s->x[i] < -cap[i]) { s->x[i] = -cap[i]; if (s->v[i] < 0.0f) s->v[i] = 0.0f; }
        }
    if (!(jig_finite(s->x[0]) && jig_finite(s->x[1]) && jig_finite(s->x[2]) && jig_finite(s->v[0]) && jig_finite(s->v[1]) && jig_finite(s->v[2]))) {
        jig_reset(s);
        return;
    }
    s->p[0] = anchor[0]; s->p[1] = anchor[1]; s->p[2] = anchor[2];
    for (int i = 0; i < 9; i++) s->r[i] = rot[i];
    s->u[0] = u.x; s->u[1] = u.y; s->u[2] = u.z;
    s->w[0] = w.x; s->w[1] = w.y; s->w[2] = w.z;
    s->ms = ms;
    s->have_motion = 1;
}

#endif
