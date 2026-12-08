/* Host test of src/secondary_motion.h (CHEST MOTION: two springs driven by the AGE slider 1..99, 0 = OFF; AGE 30 is the v2 NORMAL amplitude and the default, AGE 50 the v1 amount, AGE 99 the v2 HIGH). Built by tests/test_secondary_motion.py. The scenarios are the
 * design's (<scratch>\cortana_jiggle\v2\jig2_sim.py): a 240 deg/s turn with a 50 ms snap stop, a walk, a landing. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "secondary_motion.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

#define PI 3.14159265f
#define M_PER_U (1.7f / 0.18f)
#define G (9.81f / M_PER_U)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))
#define PX_PER_U (240.0f / (1.15f * 0.112f))   /* the viewer's default framing (gallery_cam_reset: radius 0.112 for her box) */

static float viewer_scale = 1.0f;   /* the viewer's JIG_VIEWER_SCALE (level.c jig_prepare: gain and limit times it) */

static void step_age(jig_state_t *s, const float anchor[3], const float rot[9], float scale, uint32_t ms, int age) {
    jig_params_t jp = jig_age_params(age);
    jp.gain *= viewer_scale;
    jp.limit *= viewer_scale;
    jig_step(s, anchor, rot, scale, ms, &jp);
}

static void yaw_rot(float yaw, float r[9]) {
    const float c = cosf(yaw), s = sinf(yaw);
    const float m[9] = { c, -s, 0, s, c, 0, 0, 0, 1 };
    memcpy(r, m, sizeof(m));
}

/* the shown offsets of both breasts over time; returns the peak of |axis| over both, records left / right traces */
typedef struct { float peak[3]; float trace[2][3][400]; int n; } run_t;

static void record(run_t *out, const jig_state_t *s, int i) {
    for (int b = 0; b < 2; b++) {
        float o[3];
        jig_offset_model(s, b, o);
        for (int a = 0; a < 3; a++) {
            out->trace[b][a][i] = o[a];
            if (fabsf(o[a]) > out->peak[a]) out->peak[a] = fabsf(o[a]);
        }
    }
}

static run_t turn_stop(int age, float hz, float scale) {
    run_t out;
    memset(&out, 0, sizeof(out));
    jig_state_t s;
    jig_reset(&s);
    const float rate = 240.0f * PI / 180.0f, dt = 1.0f / hz;
    float yaw = 0.0f;
    const int n = (int)(4.0f * hz);
    for (int i = 0; i < n && i < 400; i++) {
        const float t = i * dt;
        float w = 0.0f;
        if (t >= 0.2f && t < 0.45f) w = rate * (t - 0.2f) / 0.25f;
        else if (t >= 0.45f && t < 1.2f) w = rate;
        else if (t >= 1.2f && t < 1.25f) w = rate * (1.25f - t) / 0.05f;
        yaw += w * dt;
        float r[9];
        yaw_rot(yaw, r);
        const float anchor[3] = { 1.0f, 2.0f, 0.13f * scale };   /* the chest on the turn axis (the viewer's box centre is close to it) */
        step_age(&s, anchor, r, scale, (uint32_t)(t * 1000.0f + 0.5f), age);
        record(&out, &s, i);
        out.n = i + 1;
    }
    return out;
}

static run_t walk(int age, float stop_at) {
    run_t out;
    memset(&out, 0, sizeof(out));
    jig_state_t s;
    jig_reset(&s);
    const float dt = 1.0f / 60.0f, w = 2.0f * PI * 2.0f, A = 0.02f / M_PER_U;
    float r[9];
    yaw_rot(0.0f, r);
    float x = 0.0f, v = 0.0f;
    for (int i = 0; i < 180; i++) {
        const float t = i * dt;
        float z = 0.13f;
        if (t >= 0.2f && t < stop_at) {
            z += A * sinf(w * (t - 0.2f));
            v = 1.3f / M_PER_U;
        } else if (t >= stop_at) v = v > 0.0f ? v - (1.3f / M_PER_U) / 0.2f * dt : 0.0f;
        if (v < 0.0f) v = 0.0f;
        x += v * dt;
        const float anchor[3] = { x, 0.0f, z };
        step_age(&s, anchor, r, 1.0f, (uint32_t)(t * 1000.0f + 0.5f), age);
        record(&out, &s, i);
        out.n = i + 1;
    }
    return out;
}

static run_t landing(int age) {
    run_t out;
    memset(&out, 0, sizeof(out));
    jig_state_t s;
    jig_reset(&s);
    const float dt = 1.0f / 60.0f;
    float r[9];
    yaw_rot(0.0f, r);
    float z = 0.13f, vz = 0.0f;
    for (int i = 0; i < 180; i++) {
        const float t = i * dt;
        float a = 0.0f;
        if (t >= 0.2f && t < 0.65f) a = -G;
        else if (t >= 0.65f && t < 0.77f) a = 3.0f * G;
        vz += a * dt;
        z += vz * dt;
        const float anchor[3] = { 0.0f, 0.0f, z };
        step_age(&s, anchor, r, 1.0f, (uint32_t)(t * 1000.0f + 0.5f), age);
        record(&out, &s, i);
        out.n = i + 1;
    }
    return out;
}

int main(void) {
    const float W = JIG_CHEST_W;
    /* the soft limit: tanh within 0.025, odd, monotonic, saturating */
    for (float t = -4.0f; t <= 4.0f; t += 0.01f) {
        CHECK(fabsf(jig_soft(t) - tanhf(t)) < 0.025f, "soft(%g) %g vs tanh %g", t, jig_soft(t), tanhf(t));
        CHECK(jig_soft(t + 0.01f) >= jig_soft(t) - 1e-6f && fabsf(jig_soft(t)) <= 1.0f, "monotonic and bounded at %g", t);
    }
    /* jig_age_params: the slider ends 1 / 30 / 99 = the curve's 1 / 25 / 50, continuous and monotone in gain and limit, the turn gain from 2.0 up to 10, clamped outside, nothing above 99 */
    {
        jig_params_t p1 = jig_age_params(1), p30 = jig_age_params(30), p99 = jig_age_params(99);   /* her 2026-11-05 remap: slider 30 shows the curve's AGE 25, slider 99 the curve's AGE 50, linear between */
        CHECK(JIG_AGE_DEFAULT == 35 && JIG_AGE_ANCHOR == 30 && JIG_AGE_MAX == 99 && NEAR(JIG_VIEWER_SCALE, 0.50f, 1e-6f), "default 35, anchor 30, top 99, viewer 50 %%");
        CHECK(JIG_AGE_DEFAULT_EQUIV == 25 && JIG_AGE_TOP_EQUIV == 50, "slider 30 = curve 25, slider 99 = curve 50");
        CHECK(NEAR(p1.gain, 0.03f, 1e-5f) && NEAR(p1.turn, 2.0f, 1e-5f) && NEAR(p1.limit, 0.0054f, 1e-6f), "AGE 1 (%g %g %g)", p1.gain, p1.turn, p1.limit);   /* turn 2.5 before SH4ZAM 60eda9e's atan2f (same look) */
        /* slider 30 (the default) = the curve at 25, between the anchors 1 and 30: v0 * (v1 / v0) ^ (24 / 29), worked out here with libm, not with the header's helper */
        const float t25 = 24.0f / 29.0f;
        CHECK(NEAR(p30.gain, JIG_G1 * powf(JIG_G30 / JIG_G1, t25), 1e-4f) && NEAR(p30.turn, 2.0f, 1e-5f) && NEAR(p30.limit, JIG_L1 * powf(JIG_L30 / JIG_L1, t25), 1e-5f),
              "slider 30 = the curve's AGE 25 (%g %g %g)", p30.gain, p30.turn, p30.limit);
        CHECK(p30.gain < 1.0f && p30.limit < JIG_L30 && NEAR(p30.gain, 0.546f, 5e-3f) && NEAR(p30.limit, 0.0983f, 1e-3f), "slider 30 is calmer than the old default (gain 1.0, limit 0.18): %g %g", p30.gain, p30.limit);
        /* slider 99 = the curve's AGE 50 anchor exactly: the v1 amount */
        CHECK(NEAR(p99.gain, JIG_G50, 1e-4f) && NEAR(p99.turn, JIG_T50, 1e-3f) && NEAR(p99.limit, JIG_L50, 1e-5f) && NEAR(p99.limit, JIG_L_TOP, 1e-6f), "slider 99 = the curve's AGE 50 (%g %g %g)", p99.gain, p99.turn, p99.limit);
        /* between: slider 65 is the curve at 25 + 35 * 25 / 69 = 37.68, between the anchors 30 and 50 */
        {
            const jig_params_t p65 = jig_age_params(65);
            const float t = (25.0f + 35.0f * 25.0f / 69.0f - 30.0f) / 20.0f;
            CHECK(NEAR(p65.gain, JIG_G30 * powf(JIG_G50 / JIG_G30, t), 1e-3f) && NEAR(p65.limit, JIG_L30 * powf(JIG_L50 / JIG_L30, t), 1e-4f) && NEAR(p65.turn, JIG_T30 * powf(JIG_T50 / JIG_T30, t), 1e-2f),
                  "slider 65 = the curve at 37.68 (%g %g %g)", p65.gain, p65.turn, p65.limit);
            const jig_params_t p15 = jig_age_params(15);   /* slider 15 = the curve at 1 + 14 * 24 / 29 = 12.59, between the anchors 1 and 30: t = 11.59 / 29 */
            const float t15 = (1.0f + 14.0f * 24.0f / 29.0f - 1.0f) / 29.0f;
            CHECK(NEAR(p15.gain, JIG_G1 * powf(JIG_G30 / JIG_G1, t15), 1e-4f) && NEAR(p15.limit, JIG_L1 * powf(JIG_L30 / JIG_L1, t15), 1e-5f) && NEAR(p15.turn, JIG_T1 * powf(JIG_T30 / JIG_T1, t15), 1e-5f),
                  "slider 15 = the curve at 12.59 (%g %g %g)", p15.gain, p15.turn, p15.limit);
        }
        CHECK(jig_age_params(500).gain == p99.gain && jig_age_params(500).limit == p99.limit && jig_age_params(-3).gain == p1.gain && jig_age_params(-3).limit == p1.limit, "clamped outside 1..99");
        jig_params_t last = jig_age_params(1);
        for (int a2 = 2; a2 <= JIG_AGE_MAX; a2++) {
            jig_params_t p = jig_age_params(a2);
            CHECK(p.gain >= last.gain && p.limit >= last.limit && p.turn >= last.turn - 1e-6f, "monotone at AGE %d", a2);
            CHECK(p.gain - last.gain < 0.15f && p.limit - last.limit < 0.04f && p.turn - last.turn < 1.2f, "no jump at AGE %d", a2);
            last = p;
        }
    }
    /* peaks over AGE (D-Pad snap stop side, walk vertical, landing vertical): monotone, inside the soft limit; the table is printed */
    float prev[3] = { 0, 0, 0 };
    static const int table_ages[] = { 1, 10, 20, 30, 40, 50, 65, 80, 99 };
    float at1[3] = { 0, 0, 0 }, at30[3] = { 0, 0, 0 }, at50[3] = { 0, 0, 0 }, at99[3] = { 0, 0, 0 };
    printf("AGE | D-Pad snap stop side %% of chest width (px at the viewer's default zoom) | walk %% | landing %% (px)\n");
    for (int age = 1; age <= JIG_AGE_MAX; age++) {
        run_t t = turn_stop(age, 60.0f, 1.0f), w = walk(age, 2.0f), l = landing(age);
        const float cur[3] = { t.peak[1], w.peak[2], l.peak[2] };
        for (int k = 0; k < 3; k++) CHECK(cur[k] >= prev[k] - 1e-6f, "peak %d monotone at AGE %d (%g after %g)", k, age, cur[k], prev[k]);
        for (int k = 0; k < 3; k++) prev[k] = cur[k];
        CHECK(t.peak[1] <= jig_age_params(age).limit * W + 1e-6f && w.peak[2] <= jig_age_params(age).limit * W + 1e-6f && l.peak[2] <= jig_age_params(age).limit * W + 1e-6f,
              "inside the limit at AGE %d", age);
        if (age == 1) memcpy(at1, cur, sizeof(cur));
        if (age == 30) memcpy(at30, cur, sizeof(cur));
        if (age == 99) memcpy(at50, cur, sizeof(cur));   /* the curve's AGE 50 (v1) is the slider's top since 2026-11-05 */
        if (age == 99) memcpy(at99, cur, sizeof(cur));
        for (unsigned k = 0; k < sizeof(table_ages) / sizeof(table_ages[0]); k++)
            if (table_ages[k] == age) printf("%3d | %5.1f%% (%4.1f px) | %5.1f%% | %5.1f%% (%4.1f px)\n", age, 100.0f * cur[0] / W, cur[0] * PX_PER_U, 100.0f * cur[1] / W, 100.0f * cur[2] / W, cur[2] * PX_PER_U);
    }
    /* slider 30 is the curve's AGE 25 since 2026-11-05 (it was the v2 NORMAL, AGE 30: snap stop 6 %, walk 9 %, landing 18 %): a 240 deg/s turn + 50 ms stop about 3.5 % of chest width, a walk about 5 %, a landing the limit 9.8 % */
    CHECK(at30[0] > 0.025f * W && at30[0] < 0.05f * W, "AGE 30 snap stop side %.1f%%", 100.0f * at30[0] / W);
    CHECK(at30[1] > 0.04f * W && at30[1] < 0.07f * W, "AGE 30 walk %.1f%%", 100.0f * at30[1] / W);
    CHECK(at30[2] > 0.08f * W && at30[2] <= jig_age_params(30).limit * W + 1e-6f, "AGE 30 landing %.1f%%", 100.0f * at30[2] / W);
    /* AGE 50 is the v1 amount: the original v1 header run on the same scenarios gave the D-Pad snap stop side 19.3 % of the chest width and the landing 25.0 % (walk could not
     * be matched and stay monotone with AGE 30's walk: 41 % more) */
    CHECK(NEAR(100.0f * at50[0] / W, 19.3f, 0.6f), "AGE 50 snap stop side %.1f%% (v1: 19.3%%)", 100.0f * at50[0] / W);
    CHECK(NEAR(100.0f * at50[2] / W, 25.0f, 0.6f), "AGE 50 landing %.1f%% (v1: 25.0%%)", 100.0f * at50[2] / W);
    for (int k = 0; k < 3; k++) CHECK(at1[k] < 0.06f * at30[k], "AGE 1 barely moves (axis %d: %.1f%% of AGE 30)", k, 100.0f * at1[k] / at30[k]);
    CHECK(at99[2] <= JIG_L50 * W + 1e-6f && at99[2] > 0.95f * JIG_L50 * W && at99[2] > at30[2] && at99[0] > at30[0], "AGE 99 is the most: the landing reaches the curve's 50 soft limit and no more (%.1f%% of %.1f%%)", 100.0f * at99[2] / W, 100.0f * JIG_L50);
    /* DREAMCAST MAGIC: gain and soft limit times JIG_VIEWER_SCALE (50 %; it was 10 % and the slider could not be seen there): every peak is that share of what the game shows at the same AGE (the soft limit scales with the push, so the shape is the same) */
    for (int age = 1; age <= JIG_AGE_MAX; age += 7) {
        run_t g = turn_stop(age, 60.0f, 1.0f), gw = walk(age, 2.0f);
        viewer_scale = JIG_VIEWER_SCALE;
        run_t v = turn_stop(age, 60.0f, 1.0f), vw = walk(age, 2.0f);
        viewer_scale = 1.0f;
        CHECK(NEAR(v.peak[1], JIG_VIEWER_SCALE * g.peak[1], 0.01f * g.peak[1] + 1e-7f) && NEAR(vw.peak[2], JIG_VIEWER_SCALE * gw.peak[2], 0.01f * gw.peak[2] + 1e-7f),
              "AGE %d viewer peaks %.5f / %.5f vs the viewer share of %.5f / %.5f", age, v.peak[1], vw.peak[2], g.peak[1], gw.peak[2]);
    }
    /* the two breasts are independent at the top: the turn twists them (forward opposite) and after the stop they drift out of step */
    run_t hi = turn_stop(JIG_AGE_MAX, 60.0f, 1.0f);
    {
        int opposite = 0, drift = 0;
        for (int i = 0; i < hi.n; i++) {
            const float l = hi.trace[0][0][i], r = hi.trace[1][0][i];
            if (l * r < 0.0f && fabsf(l) > 0.1f * hi.peak[0] && fabsf(r) > 0.1f * hi.peak[0]) opposite++;
            const float ls = hi.trace[0][1][i], rs = hi.trace[1][1][i];
            if (i > 80 && fabsf(ls - rs) > 0.1f * hi.peak[1]) drift++;
        }
        CHECK(opposite > 10, "a turn pushes the left and right forward / back in opposite directions (%d frames)", opposite);
        CHECK(drift > 10, "left and right are not in lockstep after the stop (%d frames)", drift);
    }
    /* underdamped: 3-5 clear bounces after the snap stop, settled (under 6 % of the peak) 2 s after it */
    {
        int crossings = 0;
        float last = 0.0f;
        for (int i = 75; i < hi.n; i++) {
            const float v = hi.trace[0][1][i];
            if (fabsf(v) > 0.03f * hi.peak[1]) {
                if (last != 0.0f && (v > 0.0f) != (last > 0.0f)) crossings++;
                last = v;
            }
        }
        CHECK(crossings >= 5 && crossings <= 12, "3-5 bounces after the stop (%d sign changes)", crossings);
        float tail = 0.0f;
        for (int i = (int)(3.25f * 60.0f); i < hi.n; i++) tail = fmaxf(tail, fmaxf(fabsf(hi.trace[0][1][i]), fabsf(hi.trace[1][1][i])));
        CHECK(tail < 0.06f * hi.peak[1], "settled 2 s after the stop (%.1f%% of the peak left)", 100.0f * tail / hi.peak[1]);
    }
    /* the frame rate and the placement scale do not change it (any AGE) */
    for (int age = 30; age <= 99; age += 69) {
        run_t a60 = turn_stop(age, 60.0f, 1.0f), a30 = turn_stop(age, 30.0f, 1.0f), big = turn_stop(age, 60.0f, 5.0f);   /* c40's Cortana at scale 5: the offset is in model units */
        CHECK(fabsf(a30.peak[1] - a60.peak[1]) < 0.15f * a60.peak[1], "AGE %d: 30 Hz %.4f vs 60 Hz %.4f", age, a30.peak[1], a60.peak[1]);
        CHECK(fabsf(big.peak[1] - a60.peak[1]) < 0.02f * a60.peak[1], "AGE %d: scale 5 %.4f vs 1 %.4f", age, big.peak[1], a60.peak[1]);
    }
    /* standing still and moving at a constant velocity give nothing */
    {
        jig_state_t s;
        jig_reset(&s);
        float r[9];
        yaw_rot(0.3f, r);
        for (int i = 0; i < 120; i++) {
            const float a[3] = { 0.01f * i, 0.0f, 0.13f };   /* 0.6 u/s: constant */
            jig_update(&s, a, r, 1.0f, (uint32_t)(i * 16 + 16), JIG_AGE_MAX);
        }
        CHECK(jig_amount(&s) < 1e-5f, "constant velocity: at rest (%g)", jig_amount(&s));
    }
    /* paused (the clock stands still): frozen; a cut, a NaN, a clock that goes back or a long gap reseed with no push */
    {
        jig_state_t s;
        jig_reset(&s);
        float r[9];
        yaw_rot(0.0f, r);
        uint32_t ms = 100;
        for (int i = 0; i < 20; i++, ms += 16) {
            const float a[3] = { 0.0f, 0.0f, 0.13f + (i == 10 ? 0.01f : 0.0f) };
            jig_update(&s, a, r, 1.0f, ms, JIG_AGE_MAX);
        }
        jig_state_t before = s;
        const float a[3] = { 5.0f, 5.0f, 5.0f };
        jig_update(&s, a, r, 1.0f, ms - 16, JIG_AGE_MAX);   /* the same ms as the last update: paused */
        CHECK(memcmp(&before, &s, sizeof(s)) == 0, "paused: nothing changes");
        CHECK(jig_amount(&s) > 0.0f, "it was moving");
        jig_update(&s, a, r, 1.0f, ms, JIG_AGE_MAX);   /* a 5 u jump: a cut */
        CHECK(jig_amount(&s) == 0.0f && s.seeded, "a cut reseeds at rest");
        const float nan_a[3] = { NAN, 0.0f, 0.0f };
        jig_update(&s, nan_a, r, 1.0f, ms + 16, JIG_AGE_MAX);
        CHECK(!s.seeded && jig_amount(&s) == 0.0f, "a NaN resets");
        jig_update(&s, a, r, 1.0f, ms + 32, JIG_AGE_MAX);
        jig_update(&s, a, r, 1.0f, ms + 1000, JIG_AGE_MAX);   /* a long gap */
        CHECK(jig_amount(&s) == 0.0f, "a long gap reseeds");
        jig_update(&s, a, r, 1.0f, 10, JIG_AGE_MAX);   /* the clock went back */
        CHECK(jig_amount(&s) == 0.0f && s.ms == 10, "a clock that goes back reseeds");
    }
    /* the state stays bounded under an absurd kick */
    {
        jig_state_t s;
        jig_reset(&s);
        float r[9];
        yaw_rot(0.0f, r);
        for (int i = 0; i < 60; i++) {
            const float a[3] = { 0.0f, 0.0f, (i & 1) ? 0.12f : 0.14f };   /* 0.02 u every frame: 72 m/s^2 swings */
            jig_update(&s, a, r, 1.0f, (uint32_t)(i * 16 + 16), JIG_AGE_MAX);
            for (int b = 0; b < 2; b++)
                for (int k = 0; k < 3; k++) CHECK(fabsf(s.x[b][k]) <= JIG_BOUND * JIG_L99 * W + 1e-6f, "bounded state");
            float o[3];
            jig_offset_model(&s, 0, o);
            CHECK(fabsf(o[2]) <= JIG_L99 * W * 1.00001f, "shown offset inside the soft limit");
        }
    }
    if (failures) return 1;
    printf("secondary_motion_test: ok\n");
    return 0;
}
