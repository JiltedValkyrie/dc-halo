/* F-AI-RATE-TIER: the pure rule of src/actor_rate.h (schedule, bands with hysteresis, the lag, the interpolated pose). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "actor_rate.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static const float NEAR_D2 = 5.0f * 5.0f, FAR_D2 = 30.0f * 30.0f, XFAR_D2 = 80.0f * 80.0f;

static unsigned steps_in(ar_actor_t *r, float d2, uint32_t from, unsigned ticks, unsigned slot, unsigned *gap_sum) {
    unsigned n = 0, e;
    *gap_sum = 0;
    for (uint32_t t = from; t < from + ticks; t++)
        if (ar_tick(r, 1, d2, t, slot, &e)) { n++; *gap_sum += e; }
    return n;
}

static void schedule(void) {
    for (unsigned slot = 0; slot < 3; slot++) {
        ar_actor_t r;
        memset(&r, 0, sizeof(r));
        unsigned g;
        CHECK(steps_in(&r, NEAR_D2, 100, 30, slot, &g) == 30 && g == 30);   /* NEAR: every tick, one tick each */
        memset(&r, 0, sizeof(r));
        r.band = AR_BAND_FAR; r.last_step = 99;
        steps_in(&r, FAR_D2, 100, 15, slot, &g);                             /* settle: the band stays FAR (no demotion past it), the schedule cycles */
        CHECK(steps_in(&r, FAR_D2, 115, 30, slot, &g) == 20);                /* FAR: 20 Hz */
        CHECK(g == 30);                                                       /* the steps together cover every tick: gaps of 2 and 1 */
        memset(&r, 0, sizeof(r));
        r.band = AR_BAND_XFAR; r.last_step = 99;
        steps_in(&r, XFAR_D2, 100, 15, slot, &g);
        CHECK(steps_in(&r, XFAR_D2, 115, 30, slot, &g) == 10);               /* SUPER FAR: 10 Hz */
        CHECK(g == 30);
    }
}

static void bands(void) {
    ar_actor_t r;
    unsigned e;
    memset(&r, 0, sizeof(r));
    for (uint32_t t = 0; t < 40; t++) ar_tick(&r, 1, XFAR_D2, t, 0, &e);       /* far away from the start: demoted after the hold ticks */
    CHECK(r.band == AR_BAND_XFAR);
    ar_tick(&r, 1, NEAR_D2, 40, 0, &e);                                         /* promotion at once, no hold */
    CHECK(r.band == AR_BAND_NEAR);
    memset(&r, 0, sizeof(r));
    for (uint32_t t = 0; t < AR_DEMOTE_TICKS - 1; t++) ar_tick(&r, 1, FAR_D2, t, 0, &e);
    CHECK(r.band == AR_BAND_NEAR);                                              /* 14 ticks past the line: still NEAR */
    ar_tick(&r, 1, FAR_D2, 99, 0, &e);
    CHECK(r.band == AR_BAND_FAR);                                               /* the 15th demotes */
    const float edge = (AR_NEAR_WU + 1.0f) * (AR_NEAR_WU + 1.0f);              /* inside the hold margin: never demoted */
    memset(&r, 0, sizeof(r));
    for (uint32_t t = 0; t < 60; t++) ar_tick(&r, 1, edge, t, 0, &e);
    CHECK(r.band == AR_BAND_NEAR);
    memset(&r, 0, sizeof(r));
    r.band = AR_BAND_XFAR;                                                      /* not eligible (aimed, seated, melee ...): NEAR at once */
    ar_tick(&r, 0, XFAR_D2, 5, 0, &e);
    CHECK(r.band == AR_BAND_NEAR && r.hold == 0);
    memset(&r, 0, sizeof(r));
    for (uint32_t t = 0; t < 20; t++) ar_tick(&r, 1, FAR_D2, t, 0, &e);        /* a flicker across the line resets the hold */
    ar_tick(&r, 1, NEAR_D2, 21, 0, &e);
    CHECK(r.band == AR_BAND_NEAR && r.hold == 0);
}

static void lag(void) {
    ar_actor_t r;
    unsigned e;
    memset(&r, 0, sizeof(r));
    r.band = AR_BAND_XFAR;
    for (uint32_t t = 0; t < 30; t++) ar_tick(&r, 1, XFAR_D2, t, 0, &e);
    CHECK(fabsf(r.lag - 3.0f) < 1e-4f);                                         /* eases up to 3 ticks, 0.25 a tick */
    r.band = AR_BAND_FAR;
    for (uint32_t t = 30; t < 50; t++) ar_tick(&r, 1, FAR_D2, t, 0, &e);
    CHECK(fabsf(r.lag - 2.0f) < 1e-4f);
    for (uint32_t t = 50; t < 70; t++) ar_tick(&r, 0, FAR_D2, t, 0, &e);       /* NEAR (not eligible): the lag eases back to 0 */
    CHECK(r.lag == 0.0f);
}

/* An actor walking at a constant speed, stepped by the schedule with the step the elapsed ticks cover: the drawn pose is the true path `lag` ticks ago. */
static void blend(unsigned fixed_band) {
    ar_actor_t r;
    memset(&r, 0, sizeof(r));
    r.band = (uint8_t)fixed_band; r.last_step = 0;
    const float speed = 0.1f;   /* wu a tick */
    float pos[3] = { 0.0f, 0.0f, 0.0f }, out[3], yaw = 0.0f, dyaw = 0.0f;
    const float d2 = fixed_band == AR_BAND_FAR ? FAR_D2 : XFAR_D2;
    unsigned worst_checked = 0;
    for (uint32_t t = 1; t < 200; t++) {
        unsigned e;
        const int due = ar_tick(&r, 1, d2, t, 1, &e);
        if (due) { pos[0] += speed * (float)e; yaw += 0.05f * (float)e; }
        if (due) ar_key(&r, pos, yaw, t);
        for (int f = 0; f < 4; f++) {   /* several frames between the ticks */
            const float frac = 0.25f * (float)f;
            if (t > 60 && fabsf(r.lag - ar_lag_target(fixed_band)) < 1e-4f) {
                CHECK(ar_draw_pose(&r, pos, t, frac, out, &dyaw) == 1);
                const float true_x = speed * ((float)t + frac - r.lag);      /* the straight path, lag ticks ago */
                CHECK(fabsf(out[0] - true_x) < 1e-3f);
                CHECK(fabsf(dyaw - 0.5f * (true_x / speed) * 0.1f) < 2e-3f);
                worst_checked++;
            }
        }
    }
    CHECK(worst_checked > 400);
}

static void fallbacks(void) {
    ar_actor_t r;
    float out[3], yaw;
    memset(&r, 0, sizeof(r));
    const float pos[3] = { 1.0f, 2.0f, 3.0f };
    CHECK(ar_draw_pose(&r, pos, 10, 0.0f, out, &yaw) == 0);                     /* no lag, no keys: the simulation pose */
    r.band = AR_BAND_FAR; r.lag = 2.0f;
    ar_key(&r, pos, 0.0f, 9);
    CHECK(ar_draw_pose(&r, pos, 10, 0.5f, out, &yaw) == 1 && out[0] == 1.0f);   /* one key: that pose */
    const float moved[3] = { 1.5f, 2.0f, 3.0f };
    CHECK(ar_draw_pose(&r, moved, 10, 0.5f, out, &yaw) == 0);                   /* something else moved the body: the simulation pose */
    CHECK(ar_draw_pose(&r, pos, 20, 0.0f, out, &yaw) == 0);                     /* a stale key */
    const float far_pos[3] = { 10.0f, 2.0f, 3.0f };
    ar_key(&r, far_pos, 0.0f, 10);
    CHECK(ar_draw_pose(&r, far_pos, 11, 0.0f, out, &yaw) == 0);                 /* a teleport between two keys: no blend */
    r.lag = 0.0f;
    CHECK(ar_draw_pose(&r, far_pos, 11, 0.0f, out, &yaw) == 0);
    CHECK(fabsf(ar_yaw_lerp(3.0f, -3.0f, 0.5f) - (3.0f + (-6.0f + 6.2831853f) * 0.5f)) < 1e-4f);   /* shortest arc across +-pi */
    memset(&r, 0, sizeof(r));                                                    /* a NEAR actor with no lag keeps no key */
    ar_key(&r, pos, 0.0f, 5);
    CHECK(r.count == 0);
}

int main(void) {
    CHECK(sizeof(ar_actor_t) == 92 || sizeof(ar_actor_t) == 96);
    schedule();
    bands();
    lag();
    blend(AR_BAND_FAR);
    blend(AR_BAND_XFAR);
    fallbacks();
    if (fails) { printf("%d failures\n", fails); return 1; }
    printf("actor_rate_test: ok\n");
    return 0;
}
