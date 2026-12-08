/* Host test of src/firefight_sentinel.h (OUTPOST O10: QUARANTINE's sentinels fly) and the side's roster and wave kinds (firefight_waves.h, firefight_mix.h).
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_sentinel_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight_sentinel.h"
#include "firefight_waves.h"
#include "firefight_mix.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static float hdist(const float a[3], const float b[3]) { return shz_sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1])); }
static float speed(const ffs_t *s) { return shz_sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1] + s->vel[2] * s->vel[2]); }

/* n ticks of flight over a flat floor at z 0 with no walls; returns how often the side flipped */
static int fly(ffs_t *s, float pos[3], int kind, const float goal[3], const float centre[2], int n) {
    int flips = 0;
    for (int t = 0; t < n; t++) {
        float thr[3], fwd[2], d[3];
        const int8_t side = s->side;
        ffs_throttle(s, pos, kind, goal, centre, 0.0f, 0.0f, thr, fwd);
        ffs_step(s, thr, fwd, d);
        for (int c = 0; c < 3; c++) pos[c] += d[c];
        CHECK(pos[2] >= FFS_FLOOR_CLEAR - 0.05f, "tick %d z %.3f", t, (double)pos[2]);
        CHECK(speed(s) <= shz_sqrtf(FFS_VMAX * FFS_VMAX + 2.0f * FFS_VSIDE * FFS_VSIDE) + 1e-3f, "tick %d speed %.3f", t, (double)speed(s));
        flips += s->side != side;
    }
    return flips;
}

int main(void) {
    const float centre[2] = { 0.0f, 0.0f };
    /* the flight model: the velocity steps by at most the bipd acceleration a tick and tops out at max velocity (bipeds.c:3856-3893, :2390-2420) */
    {
        ffs_t s; ffs_init(&s, 1u, 0);
        s.alt = 0.0f;
        const float thr[3] = { 1.0f, 0.0f, 0.0f }, fwd[2] = { 1.0f, 0.0f };
        float last = 0.0f, d[3];
        int full = -1;
        for (int t = 0; t < 120; t++) {
            ffs_step(&s, thr, fwd, d);
            const float v = speed(&s);
            CHECK(v - last <= FFS_ACC + 1e-5f, "tick %d dv %.4f", t, (double)(v - last));
            CHECK(v <= FFS_VMAX + 1e-4f, "tick %d v %.4f", t, (double)v);
            if (full < 0 && v >= FFS_VMAX - 1e-4f) full = t;
            last = v;
        }
        CHECK(full >= 30 && full <= 40, "full speed at tick %d (2.25 / 0.06 = 37.5)", full);
        const float stop[3] = { 0.0f, 0.0f, 0.0f };
        int still = -1;
        for (int t = 0; t < 60 && still < 0; t++) { ffs_step(&s, stop, fwd, d); if (speed(&s) < 1e-4f) still = t; }
        CHECK(still >= 15 && still <= 20, "stops at tick %d (2.25 / 0.12 = 18.75)", still);
    }
    /* init: the altitude in its band, deterministic by (seed, row), both sides used */
    {
        int left = 0, right = 0;
        for (unsigned r = 0; r < 64; r++) {
            ffs_t a, b; ffs_init(&a, 77u, r); ffs_init(&b, 77u, r);
            CHECK(a.alt >= FFS_ALT_MIN && a.alt <= FFS_ALT_MAX && a.alt == b.alt && a.side == b.side, "row %u", r);
            left += a.side > 0; right += a.side < 0;
        }
        CHECK(left > 10 && right > 10, "sides %d / %d", left, right);
    }
    /* seen: from far or too near, it ends within the desired combat range of its target, at its altitude, and keeps sidestepping */
    {
        const float target[3] = { 3.0f, -2.0f, 0.0f };
        const float starts[3][3] = { { 18.0f, 6.0f, 1.5f }, { 3.5f, -2.5f, 2.0f }, { -9.0f, -9.0f, 0.7f } };
        for (int k = 0; k < 3; k++) {
            ffs_t s; ffs_init(&s, 9u, (unsigned)k);
            float pos[3] = { starts[k][0], starts[k][1], starts[k][2] };
            fly(&s, pos, FFS_GOAL_SEEN, target, centre, 30 * 20);
            int flips = 0;
            for (int t = 0; t < 30 * 10; t++) {
                flips += fly(&s, pos, FFS_GOAL_SEEN, target, centre, 1);
                const float d = hdist(pos, target);
                CHECK(d >= FFS_RANGE_MIN - 1.0f && d <= FFS_RANGE_MAX + 1.0f, "start %d t %d range %.2f", k, t, (double)d);
            }
            CHECK(pos[2] > s.alt - 0.35f && pos[2] < s.alt + 0.35f, "start %d z %.2f alt %.2f", k, (double)pos[2], (double)s.alt);
            CHECK(flips >= 3, "start %d: %d sidestep flips in 10 s", k, flips);
        }
    }
    /* a target on a higher deck: it climbs over it */
    {
        const float target[3] = { 0.0f, 0.0f, 4.0f };
        ffs_t s; ffs_init(&s, 3u, 5);
        float pos[3] = { 10.0f, 0.0f, 1.0f };
        fly(&s, pos, FFS_GOAL_SEEN, target, centre, 30 * 15);
        CHECK(pos[2] > 4.0f + s.alt * 0.5f - 0.4f, "z %.2f over a target at 4", (double)pos[2]);
    }
    /* known only: it flies to the near edge of the range of where the target was and comes to rest */
    {
        const float was[3] = { -12.0f, 4.0f, 0.0f };
        ffs_t s; ffs_init(&s, 4u, 1);
        float pos[3] = { 10.0f, -6.0f, 1.5f };
        fly(&s, pos, FFS_GOAL_KNOWN, was, centre, 30 * 25);
        const float d = hdist(pos, was);
        CHECK(d <= FFS_RANGE_MIN + 0.8f && d >= FFS_RANGE_MIN - 1.5f, "known: %.2f from where it was", (double)d);
        CHECK(speed(&s) < 0.3f, "known: speed %.2f at rest", (double)speed(&s));
    }
    /* nothing known: back over the centre (within the far edge of the range) */
    {
        const float none[3] = { 0.0f, 0.0f, 0.0f };
        ffs_t s; ffs_init(&s, 5u, 2);
        float pos[3] = { 17.0f, 3.0f, 2.0f };
        fly(&s, pos, FFS_GOAL_NONE, none, centre, 30 * 20);
        CHECK(hdist(pos, none) <= FFS_RANGE_MAX + 0.8f, "none: %.2f from the centre", (double)hdist(pos, none));
    }
    /* a wall takes the velocity's part into it and flips the sidestep */
    {
        ffs_t s; ffs_init(&s, 6u, 3);
        s.vel[0] = -2.0f; s.vel[1] = 1.0f; s.vel[2] = 0.5f;
        const int8_t side = s.side;
        const float n[3] = { 1.0f, 0.0f, 0.0f };
        ffs_hit(&s, n);
        CHECK(s.vel[0] == 0.0f && s.vel[1] == 1.0f && s.vel[2] == 0.5f && s.side == -side, "hit %.2f %.2f %.2f", (double)s.vel[0], (double)s.vel[1], (double)s.vel[2]);
        s.vel[0] = 2.0f; ffs_hit(&s, n);
        CHECK(s.vel[0] == 2.0f, "moving away keeps its speed");
    }
    /* the roster: the sentinel's five variants, weakest first, kind 9 faction 4 */
    {
        unsigned n;
        const ff_unit_def_t *r = ff_roster_group(FF_GROUP_SENTINEL, &n);
        CHECK(n == 5 && !strcmp(ff_side_names[FF_SIDE_QUARANTINE], "QUARANTINE") && FF_SIDE_QUARANTINE == 2, "n %u", n);   /* QUARANTINE kept the old third side's slot */
        CHECK(ff_side_groups(FF_SIDE_QUARANTINE) == 7u && ff_side_groups(FF_SIDE_COVENANT) == 1u && ff_side_groups(FF_SIDE_FLOOD) == 2u, "groups");
        for (unsigned i = 0; i < n; i++) CHECK(r[i].kind == 9 && r[i].faction == 4 && !r[i].heavy && !strcmp(r[i].model, "characters\\sentinel\\sentinel"), "row %u", i);
        CHECK(!strcmp(r[0].variant, "characters\\sentinel\\sentinel") && !strcmp(r[4].variant, "characters\\sentinel\\sentinel_shielded major"), "names");
        CHECK(ffm_kind_of(9, r[0].variant) == FFM_K_SENTINEL && ffm_kind_of(9, r[1].variant) == FFM_K_SENTINEL && ffm_kind_of(9, r[2].variant) == FFM_K_SENTINEL_SHIELDED &&
              ffm_kind_of(9, r[3].variant) == FFM_K_SENTINEL_MAJOR && ffm_kind_of(9, r[4].variant) == FFM_K_SENTINEL_SHIELDED, "kinds");
        for (unsigned i = 0; i < n; i++) CHECK(ffm_weapon_of(r[i].variant) == FFM_W_NONE, "the beam is no carried weapon (row %u)", i);
    }
    /* the waves (c40: no plain shielded one): wave 1 only plain sentinels, the majors from wave 4, the shielded from 6; every wave full */
    {
        ffm_entry_t e[3] = { { FFM_K_SENTINEL, FFM_W_NONE, 0 }, { FFM_K_SENTINEL_MAJOR, FFM_W_NONE, 0 }, { FFM_K_SENTINEL_SHIELDED, FFM_W_NONE, 0 } };
        for (int wave = 1; wave <= FF_WAVES; wave++) {
            ffm_plan_t p;
            const unsigned count = ff_wave_units(wave);
            CHECK(ffm_compose(&p, e, 3, wave, count, 0xC40u) == count, "wave %d full", wave);
            unsigned had[3] = { 0, 0, 0 };
            for (unsigned u = 0; u < p.count; u++) had[p.unit[u].entry]++;
            if (wave < 4) CHECK(had[1] == 0 && had[2] == 0, "wave %d: %u majors %u shielded", wave, had[1], had[2]);
            if (wave < 6) CHECK(had[2] == 0, "wave %d shielded %u", wave, had[2]);
            if (wave == FF_WAVES) CHECK(had[1] > 0 && had[2] > 0, "wave 10: %u majors %u shielded", had[1], had[2]);
        }
    }
    printf(failures ? "firefight_sentinel_test: %d FAILED\n" : "firefight_sentinel_test: ok\n", failures);
    return failures != 0;
}
