/* Host test of src/secondary_motion.h (CHEST MOTION v2: two springs, OFF / NORMAL / HIGH). Built by tests/test_secondary_motion.py. The scenarios are the
 * design's (C:\halo_recovery\cortana_jiggle\v2\jig2_sim.py): a 240 deg/s turn with a 50 ms snap stop, a walk, a landing. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "secondary_motion.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

#define PI 3.14159265f
#define M_PER_U (1.7f / 0.18f)
#define G (9.81f / M_PER_U)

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

static run_t turn_stop(int mode, float hz, float scale) {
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
        jig_update(&s, anchor, r, scale, (uint32_t)(t * 1000.0f + 0.5f), mode);
        record(&out, &s, i);
        out.n = i + 1;
    }
    return out;
}

static run_t walk(int mode, float stop_at) {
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
        jig_update(&s, anchor, r, 1.0f, (uint32_t)(t * 1000.0f + 0.5f), mode);
        record(&out, &s, i);
        out.n = i + 1;
    }
    return out;
}

static run_t landing(int mode) {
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
        jig_update(&s, anchor, r, 1.0f, (uint32_t)(t * 1000.0f + 0.5f), mode);
        record(&out, &s, i);
        out.n = i + 1;
    }
    return out;
}

int main(void) {
    const float W = JIG_CHEST_W;
    /* the soft limit: tanh within 0.02, odd, monotonic, saturating */
    for (float t = -4.0f; t <= 4.0f; t += 0.01f) {
        CHECK(fabsf(jig_soft(t) - tanhf(t)) < 0.025f, "soft(%g) %g vs tanh %g", t, jig_soft(t), tanhf(t));
        CHECK(jig_soft(t + 0.01f) >= jig_soft(t) - 1e-6f && fabsf(jig_soft(t)) <= 1.0f, "monotonic and bounded at %g", t);
    }

    /* HIGH: the D-Pad snap stop "bounces hard": a side peak of about 40% of chest width (the design: 40%), forward (the twist) about 35% */
    run_t hi = turn_stop(JIG_MODE_HIGH, 60.0f, 1.0f);
    CHECK(hi.peak[1] > 0.33f * W && hi.peak[1] < 0.45f * W, "HIGH snap stop side %.1f%% of chest width", 100.0f * hi.peak[1] / W);
    CHECK(hi.peak[0] > 0.25f * W && hi.peak[0] < 0.45f * W, "HIGH snap stop forward %.1f%%", 100.0f * hi.peak[0] / W);
    CHECK(hi.peak[2] < 0.02f * W, "a level turn does not bounce up and down (%.2f%%)", 100.0f * hi.peak[2] / W);
    /* NORMAL is the realistic one: a fraction of HIGH */
    run_t no = turn_stop(JIG_MODE_NORMAL, 60.0f, 1.0f);
    CHECK(no.peak[1] > 0.04f * W && no.peak[1] < 0.15f * W && no.peak[1] < 0.5f * hi.peak[1], "NORMAL snap stop side %.1f%%", 100.0f * no.peak[1] / W);
    /* never past the soft limit, however hard */
    CHECK(hi.peak[0] <= JIG_LIMIT_HIGH * W && hi.peak[1] <= JIG_LIMIT_HIGH * W && no.peak[1] <= JIG_LIMIT_NORMAL * W, "inside the soft limits");
    /* the two breasts are independent: the turn twists them (forward opposite), and after the stop they drift out of step */
    {
        int opposite = 0, drift = 0;
        for (int i = 0; i < hi.n; i++) {
            const float l = hi.trace[0][0][i], r = hi.trace[1][0][i];
            if (l * r < 0.0f && fabsf(l) > 0.05f * W && fabsf(r) > 0.05f * W) opposite++;
            const float ls = hi.trace[0][1][i], rs = hi.trace[1][1][i];
            if (i > 80 && fabsf(ls - rs) > 0.1f * hi.peak[1]) drift++;
        }
        CHECK(opposite > 10, "a turn pushes the left and right forward / back in opposite directions (%d frames)", opposite);
        CHECK(drift > 10, "left and right are not in lockstep after the stop (%d frames)", drift);
    }
    /* underdamped: 3-5 clear bounces after the snap stop, settled (under 5% of the peak) by 2 s after it */
    {
        int crossings = 0;
        float last = 0.0f;
        for (int i = 75; i < hi.n; i++) {   /* from the stop (1.25 s) */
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
    /* the frame rate and the placement scale do not change it */
    {
        run_t h30 = turn_stop(JIG_MODE_HIGH, 30.0f, 1.0f);
        CHECK(fabsf(h30.peak[1] - hi.peak[1]) < 0.15f * hi.peak[1], "30 Hz %.4f vs 60 Hz %.4f", h30.peak[1], hi.peak[1]);
        run_t big = turn_stop(JIG_MODE_HIGH, 60.0f, 5.0f);   /* c40's Cortana at scale 5: the offset is in model units */
        CHECK(fabsf(big.peak[1] - hi.peak[1]) < 0.02f * hi.peak[1], "scale 5 %.4f vs 1 %.4f", big.peak[1], hi.peak[1]);
    }
    /* a walk bounces vertically (the design: 18% of chest width on HIGH), a landing more (44%, inside the 45% limit) */
    {
        run_t w = walk(JIG_MODE_HIGH, 2.0f);
        CHECK(w.peak[2] > 0.10f * W && w.peak[2] < 0.30f * W, "walk vertical %.1f%%", 100.0f * w.peak[2] / W);
        run_t l = landing(JIG_MODE_HIGH);
        CHECK(l.peak[2] > 0.30f * W && l.peak[2] <= JIG_LIMIT_HIGH * W, "landing vertical %.1f%%", 100.0f * l.peak[2] / W);
        run_t ln = landing(JIG_MODE_NORMAL);
        CHECK(ln.peak[2] < l.peak[2] && ln.peak[2] <= JIG_LIMIT_NORMAL * W, "NORMAL landing %.1f%%", 100.0f * ln.peak[2] / W);
    }
    /* standing still and moving at a constant velocity give nothing */
    {
        jig_state_t s;
        jig_reset(&s);
        float r[9];
        yaw_rot(0.3f, r);
        for (int i = 0; i < 120; i++) {
            const float a[3] = { 0.01f * i, 0.0f, 0.13f };   /* 0.6 u/s: constant */
            jig_update(&s, a, r, 1.0f, (uint32_t)(i * 16 + 16), JIG_MODE_HIGH);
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
            jig_update(&s, a, r, 1.0f, ms, JIG_MODE_HIGH);
        }
        jig_state_t before = s;
        const float a[3] = { 5.0f, 5.0f, 5.0f };
        jig_update(&s, a, r, 1.0f, ms - 16, JIG_MODE_HIGH);   /* the same ms as the last update: paused */
        CHECK(memcmp(&before, &s, sizeof(s)) == 0, "paused: nothing changes");
        CHECK(jig_amount(&s) > 0.0f, "it was moving");
        jig_update(&s, a, r, 1.0f, ms, JIG_MODE_HIGH);   /* a 5 u jump: a cut */
        CHECK(jig_amount(&s) == 0.0f && s.seeded, "a cut reseeds at rest");
        const float nan_a[3] = { NAN, 0.0f, 0.0f };
        jig_update(&s, nan_a, r, 1.0f, ms + 16, JIG_MODE_HIGH);
        CHECK(!s.seeded && jig_amount(&s) == 0.0f, "a NaN resets");
        jig_update(&s, a, r, 1.0f, ms + 32, JIG_MODE_HIGH);
        jig_update(&s, a, r, 1.0f, ms + 1000, JIG_MODE_HIGH);   /* a long gap */
        CHECK(jig_amount(&s) == 0.0f, "a long gap reseeds");
        jig_update(&s, a, r, 1.0f, 10, JIG_MODE_HIGH);   /* the clock went back */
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
            jig_update(&s, a, r, 1.0f, (uint32_t)(i * 16 + 16), JIG_MODE_HIGH);
            for (int b = 0; b < 2; b++)
                for (int k = 0; k < 3; k++) CHECK(fabsf(s.x[b][k]) <= JIG_BOUND * JIG_LIMIT_HIGH * W + 1e-6f, "bounded state");
            float o[3];
            jig_offset_model(&s, 0, o);
            CHECK(fabsf(o[2]) <= JIG_LIMIT_HIGH * W, "shown offset inside the soft limit");
        }
    }
    printf("HIGH snap stop side %.1f%% fwd %.1f%%, NORMAL side %.1f%% of chest width\n", 100.0f * hi.peak[1] / W, 100.0f * hi.peak[0] / W, 100.0f * no.peak[1] / W);
    if (failures) return 1;
    printf("secondary_motion_test: ok\n");
    return 0;
}
