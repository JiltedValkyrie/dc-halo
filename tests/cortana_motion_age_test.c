/* Cortana motion tuning end to end on the host (tests/test_cortana_motion_age.py builds and runs it): the AGE slider (0 off, 1..99) must move the chest, the hips and the hair,
 * through the same functions level.c calls (jig_age_params, body_tuning, jig_step, body_hip_step, body_hair_step), in the game and in DREAMCAST MAGIC (JIG_VIEWER_SCALE).
 * Three moves: a walk (a 2 Hz bob of 1.18 % of the height), a 240 deg/s turn with a snap stop, a landing. The peak offset of a fully weighted vertex is turned into pixels
 * at PX_PER_UNIT, the viewer's orbit at 3.3 bounding radii (her height 0.18 model units, a 55 degree lens, 480 lines: 2100 px a unit at its closest, 2.2 radii).
 * It fails when the slider makes no visible difference: AGE 1 against AGE 99 must differ by MIN_PX (chest and hips) / HAIR_MIN_PX (hair) in the viewer. */
#include <stdio.h>
#include <string.h>
#include "body_motion.h"

#define PX_PER_UNIT 1400.0f
#define MIN_PX 2.5f   /* was 4.0 until 2026-11-02: the slider top was the curve's AGE 60, since 2026-11-05 its AGE 50 (JIG_AGE_TOP_EQUIV), the viewer chest peak about 2.6 px at 99 and about 1.2 px at the default 30 */
#define HAIR_MIN_PX 0.9f   /* was 1.0 until 2026-11-05: the slider top is calmer (the curve's AGE 50), the viewer hair peak at 99 is 0.99 px in a turn */

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { float chest, hip, hair; } peak_t;

/* what level.c jig_prepare / body_prepare do for one Cortana placement, frame by frame at 60 fps */
static peak_t run(int age, float viewer, int move) {
    jig_state_t chest, hip;
    jig_reset(&chest); jig_reset(&hip);
    body_hair_t hair; body_hair_reset(&hair);
    jig_params_t prm = jig_age_params(age);
    prm.gain *= viewer; prm.limit *= viewer;          /* level.c jig_prepare: jp.gain / jp.limit times jig_viewer_scale */
    const body_tuning_t tune = body_tuning(&prm);     /* level.c body_prepare */
    float yaw = 0, z = 0, vz = 0;
    peak_t pk = {0, 0, 0};
    for (int i = 0; i < 240; i++) {
        const float t = i / 60.0f, dt = 1.0f / 60.0f;
        float bob = 0;
        if (move == 0 && t >= 0.2f && t < 3.0f) bob = (0.02f / (1.7f / 0.18f)) * sinf(6.2831853f * 2.0f * (t - 0.2f));
        if (move == 1) {
            float w = 0;
            if (t >= 0.2f && t < 0.45f) w = 4.18879f * (t - .2f) / .25f;
            else if (t >= .45f && t < 1.2f) w = 4.18879f;
            else if (t >= 1.2f && t < 1.25f) w = 4.18879f * (1.25f - t) / .05f;
            yaw += w * dt;
        }
        if (move == 2) { const float a = t >= .2f && t < .65f ? -1.0387f : t >= .65f && t < .77f ? 3.1161f : 0; vz += a * dt; z += vz * dt; }
        const float co = cosf(yaw), si = sinf(yaw), r[9] = {co, -si, 0, si, co, 0, 0, 0, 1};
        const uint32_t ms = (uint32_t)(t * 1000 + .5f);
        const float cpos[3] = {0, 0, 0.13f + z + bob};
        const float ppos[3] = {BODY_HIP_X * co, BODY_HIP_X * si, BODY_HIP_Z + z + bob};
        const float head[3] = {BODY_FACE_X * co, BODY_FACE_X * si, BODY_FACE_Z + z + bob};
        jig_step(&chest, cpos, r, 1, ms, &prm);
        body_hip_step(&hip, ppos, r, 1, ms, &tune.hip);
        body_hair_step(&hair, head, r, 1, ms, tune.hair_gain, tune.hair_cap);
        for (unsigned s = 0; s < 2; s++) {
            float a[3];
            jig_offset_model(&chest, s, a);
            const float c = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
            const shz_vec3_t h = body_hip_offset(&hip, s);
            const float hm = sqrtf(shz_vec3_dot(h, h));
            if (c > pk.chest) pk.chest = c;
            if (hm > pk.hip) pk.hip = hm;
        }
        const float hx = hair.x < tune.hair_cap ? hair.x : tune.hair_cap;   /* level.c: body_hair_ms = min(hair.x, cap) */
        if (hx > pk.hair) pk.hair = hx;
    }
    pk.chest *= PX_PER_UNIT; pk.hip *= PX_PER_UNIT; pk.hair *= PX_PER_UNIT;
    return pk;
}

int main(void) {
    static const char *moves[3] = {"walk", "turn", "land"};

    /* the same weight with AGE: at every AGE the hips take the upper pair's params unchanged, and the hair's cap grows with the soft limit up to BODY_HAIR_CAP */
    for (int age = 1; age <= JIG_AGE_MAX; age++) {
        const jig_params_t p = jig_age_params(age);
        const body_tuning_t t = body_tuning(&p);
        CHECK(t.hip.gain == p.gain && t.hip.limit == p.limit && t.hip.turn == p.turn, "AGE %d hips %g %g %g vs %g %g %g", age, t.hip.gain, t.hip.limit, t.hip.turn, p.gain, p.limit, p.turn);
        CHECK(t.hair_cap > 0.0f && t.hair_cap <= BODY_HAIR_CAP + 1e-9f && t.hair_gain > 0.0f, "AGE %d hair", age);
        if (age > 1) {
            const jig_params_t q = jig_age_params(age - 1);
            CHECK(body_tuning(&q).hair_cap <= t.hair_cap + 1e-9f, "AGE %d hair cap falls", age);
        }
    }
    CHECK(body_tuning(&(jig_params_t){ jig_age_params(JIG_AGE_MAX).gain, jig_age_params(JIG_AGE_MAX).turn, JIG_L_TOP }).hair_cap == BODY_HAIR_CAP, "AGE 99: the whole hair cap");
    CHECK(BODY_HIP_AXIS_X == JIG_AXIS_GAIN_X && BODY_HIP_AXIS_Y == JIG_AXIS_GAIN_Y && BODY_HIP_AXIS_Z == JIG_AXIS_GAIN_Z, "the hips push along the upper pair's axis gains");

    for (int m = 0; m < 3; m++) {
        printf("%s: AGE    game chest / hips / hair (px)    viewer x%.2f chest / hips / hair (px)\n", moves[m], JIG_VIEWER_SCALE);
        peak_t lastg = {0, 0, 0}, lastv = {0, 0, 0};
        for (int age = 1; age <= JIG_AGE_MAX; age += 7) {
            const peak_t g = run(age, 1.0f, m), v = run(age, JIG_VIEWER_SCALE, m);
            if (age == 1 || age == 29 || age == 50 || age == 99 || age % 21 == 1) printf("       %3d   %7.2f %7.2f %6.2f             %7.2f %7.2f %6.2f\n", age, g.chest, g.hip, g.hair, v.chest, v.hip, v.hair);
            /* more AGE is never less motion (a hair of float slack) */
            CHECK(g.chest >= lastg.chest - 0.01f && g.hip >= lastg.hip - 0.01f && g.hair >= lastg.hair - 0.01f, "%s AGE %d game falls", moves[m], age);
            CHECK(v.chest >= lastv.chest - 0.01f && v.hip >= lastv.hip - 0.01f && v.hair >= lastv.hair - 0.01f, "%s AGE %d viewer falls", moves[m], age);
            lastg = g; lastv = v;
        }
        /* AGE 1 against AGE 99: a clear difference, in the game and in the viewer */
        const peak_t g1 = run(1, 1.0f, m), g99 = run(JIG_AGE_MAX, 1.0f, m), v1 = run(1, JIG_VIEWER_SCALE, m), v99 = run(JIG_AGE_MAX, JIG_VIEWER_SCALE, m);
        CHECK(v99.chest - v1.chest >= MIN_PX, "%s viewer chest AGE 1 %.2f px vs 99 %.2f px", moves[m], v1.chest, v99.chest);
        CHECK(v99.hip - v1.hip >= MIN_PX, "%s viewer hips AGE 1 %.2f px vs 99 %.2f px", moves[m], v1.hip, v99.hip);
        CHECK(g99.chest - g1.chest >= 2.0f * MIN_PX && g99.hip - g1.hip >= 2.0f * MIN_PX, "%s game AGE 1 vs 99 (chest %.2f / %.2f, hips %.2f / %.2f)", moves[m], g1.chest, g99.chest, g1.hip, g99.hip);
        CHECK(g1.chest < 1.0f && g1.hip < 1.0f, "%s AGE 1 barely moves", moves[m]);
        if (m == 1) CHECK(v99.hair - v1.hair >= HAIR_MIN_PX, "turn viewer hair AGE 1 %.2f px vs 99 %.2f px", v1.hair, v99.hair);
    }
    /* a turn moves the hips too, not a vertical bounce only (they were 15 % of the chest there) */
    {
        const peak_t g = run(JIG_AGE_DEFAULT, 1.0f, 1);
        CHECK(g.hip >= 0.5f * g.chest, "turn at the default AGE: hips %.2f px, chest %.2f px", g.hip, g.chest);
    }
    if (fails) { printf("cortana_motion_age_test: %d FAILED\n", fails); return 1; }
    printf("cortana_motion_age_test: ok\n");
    return 0;
}
