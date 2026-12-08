/* Cortana's chest secondary motion ("CHEST MOTION", driven by the AGE setting 0..99, 0 = OFF): two independent damped springs, the left and the right breast, driven by the
 * posed chest's own acceleration. Portable (no KOS / PVR), host tested by tests/secondary_motion_test.c; the design curves come from the same model
 * (<scratch>\cortana_jiggle\v2\jig2_sim.py, jig2_curves.png). level.c owns the states (one per Cortana placement), calls jig_update once per frame
 * per placement with the posed chest and adds jig_offset_model() of the vertex's side to the vertices her mesh weighted for it (the vertex pad byte,
 * tools/assets/jiggle_weights.py; the side is the sign of the vertex's bind y, +y her left).
 *
 * DEPARTURE, not OpenCE: OpenCE has no secondary motion. The user asked for it (2026-10-22: "Go full DOA2", then after the boot "It needs to be much better
 * than this ... They BOUNCE and jiggle"); the lead approved it as a kill-switched feature on the Halo 2 Cortana model only. Her animations stay OpenCE's;
 * this only moves a small group of vertices on top of them. No SH4ZAM function is a spring: the integrator is scalar; the vectors use SH4ZAM.
 *
 * The model (per breast, per axis of the chest frame: x forward, y left, z up): a base-excited oscillator
 *     x'' = -wn^2 x - 2 zeta wn x' - gain * axis_gain * a_bust,     a_bust = a_chest + turn_gain * (alpha x r + w x (w x r))
 * a_chest the chest anchor's acceleration, w / alpha the chest's angular velocity / acceleration, r the breast's centre from the anchor (left and right
 * mirrored, so a turn twists them against each other). Everything comes from the posed chest node in WORLD space divided by the placement scale (model
 * units), never the camera: a clip's steps, starts, stops, landings, crouches, flinches, and the placement's own moves and turns (the viewer's turn).
 * AGE (user 2026-10-22: "the DOA2 age slider"; a general intensity setting, today it drives this): jig_age_params(age) maps AGE 1..99 to the three numbers that set
 * how lively the springs are (gain, turn gain, soft limit), log-linear between four anchors, monotone, nothing above 99. These are the CURVE's ages (the slider reaches them through the ramp
 * below, not one to one); the slider's default 30 and top 99 show the curve's 25 and 50:
 *     curve 1    barely moves (3 % of curve 30)
 *     curve 30   the v2 NORMAL amplitude: gain 1.0, turn gain 2.0 (2.5 before SH4ZAM 60eda9e's atan2f, same look), soft limit 18 % of her chest width (walk 9 %, a 240 deg/s snap stop 6 %); the slider's 30 was here until 2026-11-05
 *     curve 50   the original v1 amount (5 % of her height): calibrated against the v1 header (D-Pad snap stop and landing within 1 %); the slider's top 99 since 2026-11-05
 *     curve 99   the v2 HIGH amplitude: gain 2.2, turn gain 10, soft limit 45 %. DEAD since 2026-11-05: no slider age reaches the curve past 50, so JIG_G99 / JIG_T99 never enter the lerp (the table
 *                keeps the row closed; JIG_L99 still sizes JIG_PAD, 1.8 x what a slider can show, harmless)
 * Her order 2026-11-02 ("60 is crazy"), tightened 2026-11-05 ("99 is kind of extreme. Make 99 the current 50, make 30 (our default) 25's value, then ramp between those two"): the slider
 * does not run the curve one to one. Slider 1..30 runs the curve linearly from 1 to JIG_AGE_DEFAULT_EQUIV (25), slider 30..99 linearly from 25 to JIG_AGE_TOP_EQUIV (50): slider 30 (the
 * default) shows the curve's AGE 25 (gain about 0.55, soft limit about 10 %), slider 99 the curve's AGE 50 (the v1 amount: gain 1.1, soft limit 25 %), slider 1 is still the curve's 1. The
 * slider numbers and the saved values do not change (a saved 30 stays 30, a saved 99 stays 99). The anchors below stay the curve's own numbers, no new anchor.
 * DREAMCAST MAGIC applies JIG_VIEWER_SCALE (50 %) to gain and soft limit on top of whatever AGE gives (level.c jig_set_viewer_scale; the turn gain is not scaled).
 * The breasts' frequencies and damping differ a little, so they drift out of step. What is shown is a soft limit of the state, L tanh(x / L): a big kick
 * stays smooth, nothing is clamped hard.
 * Time is the caller's clock in milliseconds that stands still while the game is paused: no elapsed time, no step, the springs are frozen where they are.
 * Safety: the state is bounded (4 L), a cut or a teleport (a jump of the anchor or of the chest's facing in one update), a clock that goes back, a long
 * gap or a NaN reseeds it with no push. */
#ifndef SECONDARY_MOTION_H
#define SECONDARY_MOTION_H

#include <math.h>
#include <stdint.h>

#include <sh4zam/shz_sh4zam.h>

#ifndef CORTANA_JIGGLE
#define CORTANA_JIGGLE 1   /* kill switch: 0 compiles the feature out (level.c) */
#endif

/* ---- the look: every number the feel depends on, retuned here and nowhere else ----
 *                         left    right                                      (axes of the chest frame: x forward, y side, z up)
 *   frequency, Hz   z     2.6     2.8      vertical: dominant, the slowest bounce
 *                   y     2.2     2.35     side to side
 *                   x     3.0     3.2      forward / back
 *   damping ratio         0.12    0.15     3-5 visible bounces, settled in about 1.5-2 s
 *   axis gain             x 0.55, y 0.7, z 1.0
 *   centre from anchor    x 0.006, y +-0.009, z 0 (model units)
 *   AGE anchors           gain    turn gain   soft limit (fraction of chest width 0.036)   (the table of peaks is printed by tests/secondary_motion_test.c)
 *   1                     0.030   2.0         0.0054
 *   30  (v38-42 default)  1.000   2.0         0.18        (the v2 NORMAL)
 *   50                    1.100   6.75        0.25        (the v1 amount)
 *   99  (the top)         2.200   10.0        0.45        (the v2 HIGH) */
#define JIG_AGE_MAX 99
#define JIG_AGE_DEFAULT 35   /* menu.h VIDEO_AGE_DEFAULT (35, her word 2026-11-10) */
#define JIG_AGE_ANCHOR 30   /* the slider value the curve hangs on (JIG_AGE_DEFAULT_EQUIV); it stays 30 when the default moves, so no saved AGE changes its look */
#define JIG_AGE_DEFAULT_EQUIV 25   /* the curve's age slider JIG_AGE_ANCHOR (30) shows (her word 2026-11-05) */
#define JIG_AGE_TOP_EQUIV 50       /* the curve's age the slider's AGE_MAX shows (her word 2026-11-05; it was 60) */
#define JIG_L_TOP JIG_L50          /* the soft limit at slider AGE_MAX = the curve at 50 (the anchor); tests/secondary_motion_test.c pins it to jig_age_params(JIG_AGE_MAX) */
/* DREAMCAST MAGIC: gain and soft limit times this, whatever AGE says. It was 0.10 (user 2026-10-22: "reduce the amount in the model viewer to 10 %", when the amplitude was the v1
 * one); with today's AGE 30 default the viewer showed a chest peak of under 1 px and a hip peak of 1 px at the orbit's closest, 1.5 / 2.8 px even at AGE 99: the slider could not be seen
 * there (her report 2026-10-25). 0.5 shows AGE 1 .. 99 about 0.1 .. 8 px (chest) and 0.2 .. 14 px (hips) in a walk; tests/cortana_motion_age_test.c pins a clear difference. */
#define JIG_VIEWER_SCALE 0.50f
#define JIG_FREQ_LZ 2.6f
#define JIG_FREQ_LY 2.2f
#define JIG_FREQ_LX 3.0f
#define JIG_FREQ_RZ 2.8f
#define JIG_FREQ_RY 2.35f
#define JIG_FREQ_RX 3.2f
#define JIG_ZETA_L 0.12f
#define JIG_ZETA_R 0.15f
#define JIG_AXIS_GAIN_X 0.55f
#define JIG_AXIS_GAIN_Y 0.7f
#define JIG_AXIS_GAIN_Z 1.0f
#define JIG_ARM_X 0.006f           /* the breast's centre from the chest anchor (model units): forward, side (left +, right -), up */
#define JIG_ARM_Y 0.009f
#define JIG_ARM_Z 0.0f
#define JIG_AGE_ANCHORS 4
#define JIG_G1 0.03f               /* AGE 1: 3 % of AGE 30 */
#define JIG_T1 2.0f                /* the turn gains were 2.5 / 2.5 / 8.4 until SH4ZAM 60eda9e: its atan2f reads the chest's turn rate about 10-25 % higher (the old fit */
#define JIG_L1 0.0054f             /* was off by up to 0.01 rad, a large part of one frame's turn), so 2.0 / 2.0 / 6.75 keep the approved table: every printed AGE row within 0.1 % */
#define JIG_G30 1.0f               /* AGE 30, the default: v2 NORMAL */
#define JIG_T30 2.0f
#define JIG_L30 0.18f
#define JIG_G50 1.1f               /* AGE 50 (the slider's 99): the v1 amount (calibrated: D-Pad snap stop side 19.3 % of the chest width, landing 25 %) */
#define JIG_T50 6.75f
#define JIG_L50 0.25f
#define JIG_G99 2.2f               /* AGE 99: v2 HIGH, nothing above it */
#define JIG_T99 10.0f
#define JIG_L99 0.45f
#define JIG_CHEST_W 0.036f         /* her chest width at the bust (the retargeted H2 mesh, the torso without the arms), model units */
#define JIG_HEIGHT 0.18f           /* her height in model units (0.182): the cut test's scale */
#define JIG_CHEST_NODE 6           /* the rig's bip01 spine1 (same node table in a10 / d40 cortana and b40 / c40 halo_enhanced) */
#define JIG_BIND_X 0.0f            /* the chest's centre in the bind pose, model units: the anchor is the pose of this point */
#define JIG_BIND_Y 0.0f
#define JIG_BIND_Z 0.130f
#define JIG_PAD (JIG_L99 * JIG_CHEST_W)   /* the farthest a weighted vertex moves (model units): the pose cull's node spheres grow by it */
/* ---- the safety bounds ---- */
#define JIG_CUT_H 0.60f            /* a jump of the anchor of more than this many body heights in one update is a cut */
#define JIG_CUT_COS (-0.17f)       /* a rotation of the chest by more than about 100 degrees in one update is a cut */
#define JIG_GAP_MS 250u            /* a longer gap (a load, a hitch) reseeds the state */
#define JIG_STEP_S (1.0f / 240.0f) /* the integrator's step (4 a 60 Hz frame) */
#define JIG_MAX_SUBSTEPS 24
#define JIG_BOUND 4.0f             /* the state is kept within this many soft limits */

typedef struct {
    float x[2][3], v[2][3];   /* per breast (0 left, 1 right): the state (model units) and its speed, in the chest frame */
    float p[3];               /* the anchor, world space */
    float r[9];               /* the chest frame in world space, row major, columns = the chest's x y z axes */
    float u[3];               /* the anchor's velocity, model units per second (world / scale) */
    float w[3];               /* the chest's angular velocity, world, radians per second */
    uint32_t ms;              /* the clock of the last update */
    float limit;              /* the last update's soft limit, model units (jig_offset_model) */
    uint8_t seeded;           /* p / r / ms are valid */
    uint8_t have_motion;      /* u / w are valid (a second sample was taken) */
} jig_state_t;

static inline void jig_reset(jig_state_t *s) {
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < 3; i++) s->x[b][i] = s->v[b][i] = 0.0f;
    for (int i = 0; i < 3; i++) s->p[i] = s->u[i] = s->w[i] = 0.0f;
    for (int i = 0; i < 9; i++) s->r[i] = (i % 4 == 0) ? 1.0f : 0.0f;
    s->ms = 0;
    s->limit = JIG_L30 * JIG_CHEST_W;
    s->seeded = s->have_motion = 0;
}

static inline int jig_finite(float f) { return f - f == 0.0f; }   /* false for NaN and infinity */

static inline shz_vec3_t jig_col(const float *r, int c) { return shz_vec3_init(r[c], r[3 + c], r[6 + c]); }

/* world vector -> the chest frame (R^T * v) */
static inline shz_vec3_t jig_to_chest(const float *r, shz_vec3_t v) {
    return shz_vec3_init(shz_vec3_dot(jig_col(r, 0), v), shz_vec3_dot(jig_col(r, 1), v), shz_vec3_dot(jig_col(r, 2), v));
}

/* v0 * (v1 / v0) ^ t, exact at both ends (t 0 and 1) so a number is continuous across an anchor and monotone. libm expf / logf (three a frame, never per vertex): SH4ZAM's powf is
 * an approximation that is off by more than the 1 AGE step between two neighbours. */
static inline float jig_log_lerp(float v0, float v1, float t) {
    if (v0 == v1 || t <= 0.0f) return v0;
    if (t >= 1.0f) return v1;
    return v0 * expf(logf(v1 / v0) * t);
}

typedef struct { float gain, turn, limit; } jig_params_t;   /* limit: fraction of her chest width */

/* age_to_chest: AGE 1..99 (0 is OFF: the caller does not run the springs) to the springs' gain, turn gain and soft limit: log-linear between the anchors
 * (value = v0 * (v1 / v0) ^ t, t the position between the two ages), so every number is continuous and grows with AGE; out of range ages clamp. */
static inline jig_params_t jig_age_params(int age) {
    static const float at[JIG_AGE_ANCHORS] = { 1.0f, 30.0f, 50.0f, 99.0f };
    static const jig_params_t anchor[JIG_AGE_ANCHORS] = { { JIG_G1, JIG_T1, JIG_L1 }, { JIG_G30, JIG_T30, JIG_L30 }, { JIG_G50, JIG_T50, JIG_L50 }, { JIG_G99, JIG_T99, JIG_L99 } };
    float a = age < 1 ? 1.0f : age > JIG_AGE_MAX ? (float)JIG_AGE_MAX : (float)age;
    if (a > (float)JIG_AGE_ANCHOR)   /* slider anchor..top -> curve 25..50, slider 1..anchor -> curve 1..25 (both linear) */
        a = (float)JIG_AGE_DEFAULT_EQUIV + (a - (float)JIG_AGE_ANCHOR) * ((float)JIG_AGE_TOP_EQUIV - (float)JIG_AGE_DEFAULT_EQUIV) / ((float)JIG_AGE_MAX - (float)JIG_AGE_ANCHOR);
    else
        a = 1.0f + (a - 1.0f) * ((float)JIG_AGE_DEFAULT_EQUIV - 1.0f) / ((float)JIG_AGE_ANCHOR - 1.0f);
    int k = 0;
    while (k < JIG_AGE_ANCHORS - 2 && a >= at[k + 1]) k++;
    const float t = shz_divf(a - at[k], at[k + 1] - at[k]);
    jig_params_t p;
    p.gain = jig_log_lerp(anchor[k].gain, anchor[k + 1].gain, t);
    p.turn = jig_log_lerp(anchor[k].turn, anchor[k + 1].turn, t);
    p.limit = jig_log_lerp(anchor[k].limit, anchor[k + 1].limit, t);
    return p;
}

/* tanh(t) by its Pade form, odd and saturating at +-1 (no libm on the hot path): |error| < 0.02, monotonic */
static inline float jig_soft(float t) {
    if (t > 3.0f) return 1.0f;
    if (t < -3.0f) return -1.0f;
    const float t2 = t * t;
    return shz_divf(t * (27.0f + t2), 27.0f + 9.0f * t2);
}

/* Breast b's shown offset in the chest frame, model units (the soft limit of the state). */
static inline void jig_offset_model(const jig_state_t *s, int b, float out[3]) {
    const float lim = s->limit;
    for (int i = 0; i < 3; i++) out[i] = lim * jig_soft(shz_divf(s->x[b][i], lim));
}

/* How far from rest the springs are, model units: 0 when settled (the caller skips the vertex work then). */
static inline float jig_amount(const jig_state_t *s) {
    float a = 0.0f;
    for (int b = 0; b < 2; b++) a += shz_fabsf(s->x[b][0]) + shz_fabsf(s->x[b][1]) + shz_fabsf(s->x[b][2]) + 0.05f * (shz_fabsf(s->v[b][0]) + shz_fabsf(s->v[b][1]) + shz_fabsf(s->v[b][2]));
    return a;
}

/* One frame. anchor: the chest centre in world units; rot: the chest frame in world space (row major 3 x 3, orthonormal up to the placement scale,
 * which the caller leaves out); scale: the placement scale; ms: the clock (stands still while paused); age: AGE 1..99. */
static inline void jig_step(jig_state_t *s, const float anchor[3], const float rot[9], float scale, uint32_t ms, const jig_params_t *params) {
    int ok = jig_finite(scale) && scale > 1e-6f;
    for (int i = 0; i < 3 && ok; i++) ok = jig_finite(anchor[i]);
    for (int i = 0; i < 9 && ok; i++) ok = jig_finite(rot[i]);
    if (!ok) { jig_reset(s); return; }
    const jig_params_t prm = *params;
    s->limit = prm.limit * JIG_CHEST_W;
    const float inv_s = shz_invf(scale);
    if (s->seeded) {
        if (ms == s->ms) return;   /* no time passed (paused): frozen where it is */
        if (ms < s->ms || ms - s->ms > JIG_GAP_MS) s->seeded = 0;
    }
    if (s->seeded) {   /* a cut: the anchor jumped, or the chest turned round in one update */
        const shz_vec3_t d = shz_vec3_init(anchor[0] - s->p[0], anchor[1] - s->p[1], anchor[2] - s->p[2]);
        const float height = JIG_HEIGHT * scale;
        const float tr = rot[0] * s->r[0] + rot[1] * s->r[1] + rot[2] * s->r[2] + rot[3] * s->r[3] + rot[4] * s->r[4] + rot[5] * s->r[5] +
                         rot[6] * s->r[6] + rot[7] * s->r[7] + rot[8] * s->r[8];   /* trace of R * Rprev^T */
        if (shz_vec3_dot(d, d) > JIG_CUT_H * JIG_CUT_H * height * height || (tr - 1.0f) * 0.5f < JIG_CUT_COS) s->seeded = 0;
    }
    if (!s->seeded) {   /* the first sample, or a reseed: remember where she is, no push */
        jig_reset(s);
        s->limit = prm.limit * JIG_CHEST_W;
        for (int i = 0; i < 3; i++) s->p[i] = anchor[i];
        for (int i = 0; i < 9; i++) s->r[i] = rot[i];
        s->ms = ms;
        s->seeded = 1;
        return;
    }
    const float dt = (float)(ms - s->ms) * 0.001f, inv_dt = shz_invf(dt);
    const shz_vec3_t u = shz_vec3_scale(shz_vec3_init(anchor[0] - s->p[0], anchor[1] - s->p[1], anchor[2] - s->p[2]), inv_s * inv_dt);   /* model units / s */
    /* the chest's angular velocity: the skew part of R * Rprev^T (its sine times the axis), scaled up by theta / sin(theta) */
    float q[9];   /* R * Rprev^T */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            q[i * 3 + j] = shz_vec3_dot(shz_vec3_init(rot[i * 3], rot[i * 3 + 1], rot[i * 3 + 2]), shz_vec3_init(s->r[j * 3], s->r[j * 3 + 1], s->r[j * 3 + 2]));
    shz_vec3_t axis = shz_vec3_init(0.5f * (q[7] - q[5]), 0.5f * (q[2] - q[6]), 0.5f * (q[3] - q[1]));   /* sin(theta) * axis */
    const float sin_t = shz_sqrtf(shz_vec3_dot(axis, axis));
    const float cos_t = 0.5f * (q[0] + q[4] + q[8] - 1.0f);
    shz_vec3_t w = shz_vec3_init(0.0f, 0.0f, 0.0f);
    if (sin_t > 1e-7f) w = shz_vec3_scale(axis, shz_divf(shz_atan2f(sin_t, cos_t), sin_t) * inv_dt);
    shz_vec3_t acc = shz_vec3_init(0.0f, 0.0f, 0.0f), alpha = acc;
    if (s->have_motion) {   /* the chest's accelerations over this frame, in the chest frame */
        acc = jig_to_chest(rot, shz_vec3_scale(shz_vec3_sub(u, shz_vec3_init(s->u[0], s->u[1], s->u[2])), inv_dt));
        alpha = jig_to_chest(rot, shz_vec3_scale(shz_vec3_sub(w, shz_vec3_init(s->w[0], s->w[1], s->w[2])), inv_dt));
    }
    const shz_vec3_t wc = jig_to_chest(rot, w);
    const float gain = prm.gain, turn = prm.turn, lim = s->limit;
    static const float axis_gain[3] = { JIG_AXIS_GAIN_X, JIG_AXIS_GAIN_Y, JIG_AXIS_GAIN_Z };
    static const float freq[2][3] = { { JIG_FREQ_LX, JIG_FREQ_LY, JIG_FREQ_LZ }, { JIG_FREQ_RX, JIG_FREQ_RY, JIG_FREQ_RZ } };
    static const float zeta[2] = { JIG_ZETA_L, JIG_ZETA_R };
    int n = (int)(dt / JIG_STEP_S + 0.999f);
    n = n < 1 ? 1 : n > JIG_MAX_SUBSTEPS ? JIG_MAX_SUBSTEPS : n;
    const float h = shz_divf(dt, (float)n);
    for (int b = 0; b < 2; b++) {
        const shz_vec3_t arm = shz_vec3_init(JIG_ARM_X, b ? -JIG_ARM_Y : JIG_ARM_Y, JIG_ARM_Z);
        const shz_vec3_t a = shz_vec3_add(acc, shz_vec3_scale(shz_vec3_add(shz_vec3_cross(alpha, arm), shz_vec3_cross(wc, shz_vec3_cross(wc, arm))), turn));
        const float drive[3] = { -gain * axis_gain[0] * a.x, -gain * axis_gain[1] * a.y, -gain * axis_gain[2] * a.z };   /* the breast lags the body */
        for (int i = 0; i < 3; i++) {
            const float wn = 6.2831853f * freq[b][i], k = wn * wn, c = 2.0f * zeta[b] * wn;
            float x = s->x[b][i], v = s->v[b][i];
            for (int step = 0; step < n; step++) {   /* semi-implicit Euler */
                v = shz_fmaf(drive[i] - k * x - c * v, h, v);
                x = shz_fmaf(v, h, x);
            }
            if (x > JIG_BOUND * lim) { x = JIG_BOUND * lim; if (v > 0.0f) v = 0.0f; }
            if (x < -JIG_BOUND * lim) { x = -JIG_BOUND * lim; if (v < 0.0f) v = 0.0f; }
            s->x[b][i] = x;
            s->v[b][i] = v;
        }
    }
    for (int i = 0; i < 3; i++) s->p[i] = anchor[i];
    for (int i = 0; i < 9; i++) s->r[i] = rot[i];
    s->u[0] = u.x; s->u[1] = u.y; s->u[2] = u.z;
    s->w[0] = w.x; s->w[1] = w.y; s->w[2] = w.z;
    s->ms = ms;
    s->have_motion = 1;
}

/* The frame's update at an AGE: jig_step with age_to_chest(age). */
static inline void jig_update(jig_state_t *s, const float anchor[3], const float rot[9], float scale, uint32_t ms, int age) {
    const jig_params_t prm = jig_age_params(age);
    jig_step(s, anchor, rot, scale, ms, &prm);
}

#endif
