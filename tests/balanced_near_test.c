/* Host test of src/balanced_near.h: OBJECT DETAIL BALANCED's near set of hostile characters (cap 2, the aimed one always in, 0.5 s hold). */
#include <stdio.h>
#include <string.h>
#include "balanced_near.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

#define N 8
static uint8_t hostile[N], eligible[N], near[N];
static float dist2[N];
static uint32_t held[N];

static void reset(void) {
    memset(hostile, 0, sizeof(hostile)); memset(eligible, 0, sizeof(eligible)); memset(near, 0, sizeof(near)); memset(held, 0, sizeof(held));
    for (unsigned i = 0; i < N; i++) dist2[i] = 1000.0f;
}
static void enemy(unsigned i, float d, int seen) { hostile[i] = 1; eligible[i] = (uint8_t)seen; dist2[i] = d * d; }
static unsigned count_near(void) { unsigned c = 0; for (unsigned i = 0; i < N; i++) c += near[i]; return c; }

int main(void) {
    /* cap 2: the two nearest eligible hostiles, nobody else */
    reset();
    enemy(0, 9.0f, 1); enemy(1, 3.0f, 1); enemy(2, 5.0f, 1); enemy(3, 7.0f, 1);
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, -1, 100, held, near) == 2);
    CHECK(near[1] && near[2] && !near[0] && !near[3] && count_near() == 2);

    /* the aimed one is always in (even far off), and it takes one of the 2 places */
    reset();
    enemy(0, 30.0f, 1); enemy(1, 3.0f, 1); enemy(2, 5.0f, 1);
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, 0, 100, held, near) == 2);
    CHECK(near[0] && near[1] && !near[2]);
    /* aimed but not eligible (aim assist traced its own line): still in */
    reset();
    enemy(4, 40.0f, 0); enemy(1, 3.0f, 1); enemy(2, 5.0f, 1);
    balanced_near_pick(N, hostile, eligible, dist2, 4, 100, held, near);
    CHECK(near[4] && near[1] && !near[2]);
    /* an aimed slot that is not hostile (an ally, nothing) takes no place */
    reset();
    enemy(1, 3.0f, 1); enemy(2, 5.0f, 1);
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, 6, 100, held, near) == 2);
    CHECK(near[1] && near[2] && !near[6]);
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, 99, 100, held, near) == 2);   /* out of range */

    /* not eligible (unseen, out of the near range): never picked by distance */
    reset();
    enemy(0, 2.0f, 0); enemy(1, 8.0f, 1);
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, -1, 100, held, near) == 1);
    CHECK(!near[0] && near[1]);

    /* hysteresis: an actor that drops out keeps near for BALANCED_NEAR_HOLD_TICKS, then goes far */
    reset();
    enemy(0, 3.0f, 1); enemy(1, 4.0f, 1); enemy(2, 6.0f, 1);
    balanced_near_pick(N, hostile, eligible, dist2, -1, 1000, held, near);
    CHECK(near[0] && near[1] && !near[2]);
    dist2[2] = 1.0f;   /* 2 steps in front: 1 leaves the set */
    balanced_near_pick(N, hostile, eligible, dist2, -1, 1001, held, near);
    CHECK(near[0] && near[2] && near[1]);   /* 1 held */
    balanced_near_pick(N, hostile, eligible, dist2, -1, 1000 + BALANCED_NEAR_HOLD_TICKS - 1, held, near);
    CHECK(near[1]);
    balanced_near_pick(N, hostile, eligible, dist2, -1, 1000 + BALANCED_NEAR_HOLD_TICKS + 1, held, near);   /* 0.5 s after it last was in */
    CHECK(!near[1] && near[0] && near[2] && count_near() == 2);
    /* two alternating as nearest: each swap keeps both near, no flicker */
    reset();
    enemy(0, 3.0f, 1); enemy(1, 3.1f, 1); enemy(2, 3.2f, 1);
    for (uint32_t t = 0; t < 10; t++) {
        dist2[1] = (t & 1) ? 1.0f : 30.0f; dist2[2] = (t & 1) ? 30.0f : 1.0f;
        balanced_near_pick(N, hostile, eligible, dist2, -1, 500 + t, held, near);
        if (t) CHECK(near[0] && near[1] && near[2]);
    }
    /* the hold never survives death or a slot that stops being hostile */
    hostile[1] = 0;
    balanced_near_pick(N, hostile, eligible, dist2, -1, 511, held, near);
    CHECK(!near[1] && held[1] == 0);
    /* a stale hold from before a tick reset (far ahead of now) is dropped */
    reset();
    enemy(0, 3.0f, 1); enemy(1, 4.0f, 1); enemy(2, 50.0f, 1);
    held[2] = 900000u;
    balanced_near_pick(N, hostile, eligible, dist2, -1, 5, held, near);
    CHECK(!near[2] && held[2] == 0);
    /* tick wrap: a hold across 0xFFFFFFFF -> 0 still lasts */
    reset();
    enemy(0, 3.0f, 1); enemy(1, 4.0f, 1); enemy(2, 6.0f, 1);
    balanced_near_pick(N, hostile, eligible, dist2, -1, 0xFFFFFFF8u, held, near);
    dist2[1] = 100.0f;
    balanced_near_pick(N, hostile, eligible, dist2, -1, 2u, held, near);
    CHECK(near[1] && near[2] && near[0]);
    /* no hostiles: nothing */
    reset();
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, 3, 7, held, near) == 0 && count_near() == 0);

    /* F-ALLY-NEAR-SET: the allies' set, BALANCED_ALLY_NEAR_MAX 4 near by distance, none aimed (the same hold) */
    reset();
    for (unsigned i = 0; i < N; i++) enemy(i, 20.0f - (float)i, 1);   /* here "enemy" marks a friend slot: the caller keeps the two sets in separate arrays */
    CHECK(BALANCED_ALLY_NEAR_MAX == 4u);
    CHECK(balanced_near_pick_n(N, hostile, eligible, dist2, -1, 100, held, near, BALANCED_ALLY_NEAR_MAX) == 4);
    CHECK(near[7] && near[6] && near[5] && near[4] && !near[3] && count_near() == 4);   /* the 4 nearest, the nearest of all among them */
    dist2[0] = 0.25f;   /* 0 walks up next to her: 4 leaves the set but holds BALANCED_NEAR_HOLD_TICKS */
    balanced_near_pick_n(N, hostile, eligible, dist2, -1, 101, held, near, BALANCED_ALLY_NEAR_MAX);
    CHECK(near[0] && near[7] && near[6] && near[5] && near[4] && count_near() == 5);
    balanced_near_pick_n(N, hostile, eligible, dist2, -1, 100 + BALANCED_NEAR_HOLD_TICKS + 2u, held, near, BALANCED_ALLY_NEAR_MAX);
    CHECK(near[0] && near[7] && near[6] && near[5] && !near[4] && count_near() == 4);
    /* fewer than 4 allies: all near (a map with a small party loses nothing); the hostile wrapper still caps at 2 */
    reset();
    enemy(1, 3.0f, 1); enemy(2, 5.0f, 1); enemy(3, 7.0f, 1);
    CHECK(balanced_near_pick_n(N, hostile, eligible, dist2, -1, 100, held, near, BALANCED_ALLY_NEAR_MAX) == 3 && count_near() == 3);
    CHECK(balanced_near_pick(N, hostile, eligible, dist2, -1, 200, held, near) == 2);

    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("balanced near ok\n");
    return 0;
}
