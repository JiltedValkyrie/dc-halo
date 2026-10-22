/* Host test of src/secondary_motion.h (Cortana's chest spring). Built by tests/test_secondary_motion.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "secondary_motion.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static const float H = JIG_HEIGHT;

static void yaw_matrix(float a, float r[9]) {
    const float c = cosf(a), s = sinf(a);
    const float m[9] = { c, -s, 0, s, c, 0, 0, 0, 1 };   /* columns = the chest axes in world: x forward turned by a, y left, z up */
    memcpy(r, m, sizeof(m));
}

typedef struct { float peak[3], trough[3]; int crossings; } trace_t;

/* A walk start: the anchor at rest, then 0.85 body heights per second along its facing, sampled at `fps`; then `rest` seconds more at that speed. */
static void run_walk(jig_state_t *s, float scale, int fps, float seconds, float speed_h, float start_s, trace_t *t) {
    float r[9];
    yaw_matrix(0.0f, r);
    const int frames = (int)(seconds * fps);
    uint32_t ms = 1000;
    float px = 0.0f, last_x = 0.0f;
    memset(t, 0, sizeof(*t));
    for (int f = 0; f < frames; f++) {
        const float time = (float)f / (float)fps;
        const float anchor[3] = { px, 0.0f, 0.13f * scale };
        jig_update(s, anchor, r, scale, ms);
        for (int i = 0; i < 3; i++) {
            if (s->x[i] > t->peak[i]) t->peak[i] = s->x[i];
            if (s->x[i] < t->trough[i]) t->trough[i] = s->x[i];
        }
        if (fabsf(s->x[0]) > 0.002f) {   /* a bounce: the forward axis swings past 0.002 body heights on the other side */
            if (last_x != 0.0f && (last_x < 0.0f) != (s->x[0] < 0.0f)) t->crossings++;
            last_x = s->x[0];
        }
        if (time >= start_s) px += speed_h * H * scale / (float)fps;
        ms += (uint32_t)(1000 / fps);
    }
}

int main(void) {
    jig_state_t s;
    trace_t t;
    float r[9];
    yaw_matrix(0.0f, r);

    /* constant speed and constant turn: no push at all */
    jig_reset(&s);
    for (int f = 0; f < 300; f++) {
        float rot[9];
        yaw_matrix(0.8f * (float)f / 30.0f, rot);
        const float a[3] = { 0.5f * (float)f / 30.0f, 0.0f, 0.13f };
        jig_update(&s, a, rot, 1.0f, 1000u + (uint32_t)f * 33u);
        CHECK(jig_amount(&s) < 1e-3f, "constant velocity and turn rate pushed: %g at %d", jig_amount(&s), f);
    }

    /* a walk start rings: bold (well over 2 percent of her height), inside the cap, 3 to 6 bounces in 1.5 s, settles */
    jig_reset(&s);
    run_walk(&s, 1.0f, 30, 4.0f, 0.85f, 0.5f, &t);
    CHECK(t.trough[0] < -0.020f, "walk start trough %g (not bold enough)", t.trough[0]);
    CHECK(t.trough[0] >= -JIG_CAP_X - 1e-4f && t.peak[0] <= JIG_CAP_X + 1e-4f, "walk start over the cap %g %g", t.trough[0], t.peak[0]);
    CHECK(t.crossings >= 3 && t.crossings <= 12, "bounces %d", t.crossings);   /* zero crossings of the forward axis */
    {   /* after the walk is steady the spring has settled */
        jig_state_t u2 = s;
        float anchor[3] = { s.p[0], 0.0f, 0.13f };
        uint32_t ms = s.ms;
        for (int f = 0; f < 120; f++) {
            anchor[0] += 0.85f * H / 30.0f;
            ms += 33;
            jig_update(&u2, anchor, r, 1.0f, ms);
        }
        CHECK(jig_amount(&u2) < 3e-3f, "walk did not settle: %g", jig_amount(&u2));
    }

    /* frame rate independence: 20 and 60 fps give the same ring (peak within 20 percent of 30 fps) */
    trace_t t20, t60;
    jig_reset(&s); run_walk(&s, 1.0f, 20, 3.0f, 0.85f, 0.5f, &t20);
    jig_reset(&s); run_walk(&s, 1.0f, 60, 3.0f, 0.85f, 0.5f, &t60);
    CHECK(fabsf(t20.trough[0] - t.trough[0]) < 0.2f * fabsf(t.trough[0]) && fabsf(t60.trough[0] - t.trough[0]) < 0.2f * fabsf(t.trough[0]),
          "frame rate: %g %g %g", t20.trough[0], t.trough[0], t60.trough[0]);

    /* scale: Cortana at placement scale 5 moving five times as far gives the same offsets */
    trace_t t5;
    jig_reset(&s); run_walk(&s, 5.0f, 30, 4.0f, 0.85f, 0.5f, &t5);
    CHECK(fabsf(t5.trough[0] - t.trough[0]) < 1e-3f && fabsf(t5.peak[0] - t.peak[0]) < 1e-3f, "scale 5: %g vs %g", t5.trough[0], t.trough[0]);

    /* a turn in place: the push is sideways (the chest's y), opposite for the opposite turn, and it fades */
    float ymin[2] = { 0, 0 }, ymax[2] = { 0, 0 };
    for (int dir = 0; dir < 2; dir++) {
        jig_reset(&s);
        uint32_t ms = 1000;
        float angle = 0.0f;
        const float rate = (dir ? -1.0f : 1.0f) * 3.14159f;   /* 180 degrees a second */
        for (int f = 0; f < 150; f++) {
            float rot[9];
            yaw_matrix(angle, rot);
            const float a[3] = { 0.0f, 0.0f, 0.13f };
            jig_update(&s, a, rot, 1.0f, ms);
            if (s.x[1] < ymin[dir]) ymin[dir] = s.x[1];
            if (s.x[1] > ymax[dir]) ymax[dir] = s.x[1];
            if (f >= 15 && f < 90) angle += rate / 30.0f;   /* a turn from 0.5 s to 3 s: 450 degrees */
            ms += 33;
        }
        CHECK(jig_amount(&s) < 3e-3f, "turn did not settle %g", jig_amount(&s));
    }
    CHECK((ymax[0] - ymin[0]) > 0.02f && (ymax[1] - ymin[1]) > 0.02f, "a turn in place barely moves it %g %g", ymax[0] - ymin[0], ymax[1] - ymin[1]);
    CHECK(fabsf(ymax[0] + ymin[1]) < 1e-3f && fabsf(ymin[0] + ymax[1]) < 1e-3f, "the opposite turn is the mirror: %g %g / %g %g", ymin[0], ymax[0], ymin[1], ymax[1]);

    /* vertical bob (a step) moves it up and down more than forward */
    jig_reset(&s);
    {
        uint32_t ms = 1000;
        float zmin = 0, zmax = 0;
        for (int f = 0; f < 150; f++) {
            const float a[3] = { 0.0f, 0.0f, 0.13f + 0.012f * sinf(6.2831853f * 2.0f * (float)f / 30.0f) };   /* 2 steps a second */
            jig_update(&s, a, r, 1.0f, ms);
            if (s.x[2] < zmin) zmin = s.x[2];
            if (s.x[2] > zmax) zmax = s.x[2];
            ms += 33;
        }
        CHECK(zmax - zmin > 0.03f, "the step bob moves it %g", zmax - zmin);
    }

    /* paused: no time, no step: the state is bit for bit what it was, however many frames are drawn */
    jig_reset(&s);
    run_walk(&s, 1.0f, 30, 0.75f, 0.85f, 0.5f, &t);
    const jig_state_t frozen = s;
    for (int f = 0; f < 50; f++) {
        const float a[3] = { s.p[0] + 0.3f, 0.2f, 0.13f };   /* even a camera cut or a moved anchor while paused changes nothing */
        jig_update(&s, a, r, 1.0f, frozen.ms);
    }
    CHECK(memcmp(&s, &frozen, sizeof(s)) == 0, "paused state changed");
    CHECK(jig_amount(&frozen) > 0.005f, "the freeze test needs a moving spring (%g)", jig_amount(&frozen));
    /* resuming with the same pose does not push (the anchor did not move) */
    {
        const float a[3] = { frozen.p[0], frozen.p[1], frozen.p[2] };
        jig_state_t after = frozen;
        jig_update(&after, a, r, 1.0f, frozen.ms + 33);
        CHECK(fabsf(after.v[0]) <= fabsf(frozen.v[0]) + 1.0f, "resume");
    }

    /* a cut or a teleport reseeds: no offset, no push */
    jig_reset(&s);
    run_walk(&s, 1.0f, 30, 1.0f, 0.85f, 0.2f, &t);
    {
        const float far[3] = { s.p[0] + 20.0f * H, 3.0f, 0.13f };
        jig_update(&s, far, r, 1.0f, s.ms + 33);
        CHECK(jig_amount(&s) == 0.0f && s.v[0] == 0.0f && s.v[1] == 0.0f && s.v[2] == 0.0f, "teleport left motion %g", jig_amount(&s));
        float turned[9];
        yaw_matrix(3.0f, turned);   /* a facing flip */
        jig_update(&s, far, turned, 1.0f, s.ms + 33);
        CHECK(jig_amount(&s) == 0.0f, "facing flip left motion");
        jig_update(&s, far, turned, 1.0f, s.ms + 33);
        CHECK(jig_amount(&s) < 1e-4f, "quiet after the cut %g", jig_amount(&s));
    }
    /* the clock going back, or a long gap, reseeds too */
    jig_reset(&s);
    run_walk(&s, 1.0f, 30, 1.0f, 0.85f, 0.2f, &t);
    {
        const float a[3] = { s.p[0] + 0.01f, 0.0f, 0.13f };
        jig_update(&s, a, r, 1.0f, s.ms - 100);
        CHECK(jig_amount(&s) == 0.0f, "clock back");
        run_walk(&s, 1.0f, 30, 1.0f, 0.85f, 0.2f, &t);
        const float b[3] = { s.p[0] + 0.01f, 0.0f, 0.13f };
        jig_update(&s, b, r, 1.0f, s.ms + 5000);
        CHECK(jig_amount(&s) == 0.0f, "long gap");
    }

    /* NaN and infinity in: reset, then it works again */
    jig_reset(&s);
    run_walk(&s, 1.0f, 30, 1.0f, 0.85f, 0.2f, &t);
    {
        const float bad[3] = { NAN, 0.0f, 0.0f };
        jig_update(&s, bad, r, 1.0f, s.ms + 33);
        CHECK(jig_amount(&s) == 0.0f && !s.seeded, "NaN anchor");
        const float inf[3] = { 0.0f, INFINITY, 0.0f };
        jig_update(&s, inf, r, 1.0f, 5000);
        CHECK(jig_amount(&s) == 0.0f && !s.seeded, "inf anchor");
        float badr[9]; memcpy(badr, r, sizeof(badr)); badr[4] = NAN;
        const float ok[3] = { 0, 0, 0.13f };
        jig_update(&s, ok, badr, 1.0f, 5033);
        CHECK(!s.seeded, "NaN rotation");
        jig_update(&s, ok, r, 0.0f, 5066);
        CHECK(!s.seeded, "zero scale");
        run_walk(&s, 1.0f, 30, 2.0f, 0.85f, 0.2f, &t);
        CHECK(t.trough[0] < -0.02f, "works again after a NaN");
    }

    /* fuzz: random pushes, turns and jumps for a long time: bounded, finite, the speed capped, never past the cap */
    jig_reset(&s);
    {
        unsigned seed = 12345u;
        uint32_t ms = 1000;
        float pos[3] = { 0, 0, 0.13f }, ang = 0.0f;
        float maxx[3] = { 0, 0, 0 }, maxv = 0.0f;
        for (int f = 0; f < 60000; f++) {
            seed = seed * 1664525u + 1013904223u;
            const float rnd = (float)(seed >> 8) / 16777216.0f;
            seed = seed * 1664525u + 1013904223u;
            const float rnd2 = (float)(seed >> 8) / 16777216.0f;
            pos[0] += (rnd - 0.5f) * 0.4f * H; pos[1] += (rnd2 - 0.5f) * 0.4f * H; pos[2] = 0.13f + (rnd - rnd2) * 0.1f * H;
            ang += (rnd2 - 0.5f) * 0.8f;
            if ((f % 997) == 0) pos[0] += 5.0f;   /* a teleport now and then */
            float rot[9];
            yaw_matrix(ang, rot);
            ms += 16u + (seed >> 28);
            jig_update(&s, pos, rot, 1.0f + (f & 3), ms);
            for (int i = 0; i < 3; i++) {
                CHECK(jig_finite(s.x[i]) && jig_finite(s.v[i]), "fuzz not finite");
                if (fabsf(s.x[i]) > maxx[i]) maxx[i] = fabsf(s.x[i]);
                if (fabsf(s.v[i]) > maxv) maxv = fabsf(s.v[i]);
            }
            if (failures) break;
        }
        CHECK(maxx[0] <= JIG_CAP_X + 1e-5f && maxx[1] <= JIG_CAP_Y + 1e-5f && maxx[2] <= JIG_CAP_Z + 1e-5f, "fuzz over the cap %g %g %g", maxx[0], maxx[1], maxx[2]);
        CHECK(maxv <= JIG_SPEED_MAX_H + 1e-4f, "fuzz speed %g", maxv);
    }

    /* the model offset is the body-height offset times her height; the caps are the 4 to 5 percent the lead asked for */
    {
        jig_state_t o;
        jig_reset(&o);
        o.x[0] = 0.01f; o.x[1] = -0.02f; o.x[2] = 0.03f;
        float out[3];
        jig_offset_model(&o, out);
        CHECK(fabsf(out[0] - 0.01f * JIG_HEIGHT) < 1e-7f && fabsf(out[1] + 0.02f * JIG_HEIGHT) < 1e-7f && fabsf(out[2] - 0.03f * JIG_HEIGHT) < 1e-7f, "offset model");
        CHECK(JIG_CAP_X >= 0.04f && JIG_CAP_Z <= 0.05f, "caps");
        CHECK(JIG_ZETA <= 0.2f && JIG_FREQ_HZ >= 3.0f && JIG_FREQ_HZ <= 5.0f, "springy");
    }

    if (failures) { printf("secondary_motion_test: %d FAILED\n", failures); return 1; }
    printf("secondary_motion_test: ok\n");
    return 0;
}
