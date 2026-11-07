/* src/item_phys.h on analytic worlds: a flat floor at z 0, a 60 degree slope (n.z 0.5: never a rest), a 20 degree slope (rests), a wall (bounces back). */
#include <math.h>
#include <stdio.h>
#include "item_phys.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { float n[3], d; float wall_x; } world_t;   /* plane n . p = d (below it is solid), optional wall at x = wall_x (solid past it) */

static int trace(void *ctx, const float a[3], const float b[3], float *fraction, float normal[3]) {
    const world_t *w = ctx;
    const float da = w->n[0] * a[0] + w->n[1] * a[1] + w->n[2] * a[2] - w->d, db = w->n[0] * b[0] + w->n[1] * b[1] + w->n[2] * b[2] - w->d;
    float best = 2.0f;
    if (da >= 0.0f && db < 0.0f) { best = da / (da - db); normal[0] = w->n[0]; normal[1] = w->n[1]; normal[2] = w->n[2]; }
    if (w->wall_x > 0.0f && a[0] <= w->wall_x && b[0] > w->wall_x) {
        const float f = (w->wall_x - a[0]) / (b[0] - a[0]);
        if (f < best) { best = f; normal[0] = -1.0f; normal[1] = 0.0f; normal[2] = 0.0f; }
    }
    if (best > 1.0f) return 0;
    *fraction = best;
    return 1;
}

static unsigned run(item_phys_t *s, float pos[3], world_t *w) {
    unsigned t = 0;
    while (!s->at_rest && t < 1000) { item_phys_tick(s, pos, trace, w); t++; }
    return t;
}

int main(void) {
    world_t flat = { { 0, 0, 1 }, 0.0f, 0.0f };
    item_phys_t s;
    float pos[3] = { 0, 0, 1.0f };
    item_phys_start(&s, NULL);
    unsigned t = run(&s, pos, &flat);
    CHECK(s.at_rest && fabsf(pos[2]) < 1e-4f, "flat: rest at z %.4f", pos[2]);
    CHECK(t >= 23 && t <= 60, "flat: 1 wu fall lands at tick 23 (1 = g t (t + 1) / 2), one small bounce (closing 0.084 > 0.05), rest by 2 s: %u", t);
    /* a fast drop does not rest on the first contact: it bounces (closing 0.08 > 0.05), then rests */
    pos[0] = pos[1] = 0.0f; pos[2] = 0.05f;
    const float down[3] = { 0, 0, -0.08f };
    item_phys_start(&s, down);
    item_phys_tick(&s, pos, trace, &flat);
    CHECK(!s.at_rest && s.vel[2] > 0.0f, "fast hit bounces up: vz %.4f", s.vel[2]);
    run(&s, pos, &flat);
    CHECK(s.at_rest && fabsf(pos[2]) < 1e-3f, "then rests on the floor: z %.4f", pos[2]);
    /* a gentle slope (20 degrees, n.z 0.94): rests where it lands */
    const float c20 = cosf(20.0f * 3.14159265f / 180.0f), s20 = sinf(20.0f * 3.14159265f / 180.0f);
    world_t gentle = { { s20, 0, c20 }, 0.0f, 0.0f };
    pos[0] = 0; pos[1] = 0; pos[2] = 0.5f;
    item_phys_start(&s, NULL);
    run(&s, pos, &gentle);
    CHECK(s.at_rest, "gentle slope: rests");
    /* a steep slope (60 degrees, n.z 0.5 < 0.7071): never rests on it, slides off down hill until the guard */
    const float c60 = 0.5f, s60 = sinf(60.0f * 3.14159265f / 180.0f);
    world_t steep = { { s60, 0, c60 }, 0.0f, 0.0f };
    pos[0] = 0; pos[1] = 0; pos[2] = 0.5f;
    item_phys_start(&s, NULL);
    for (int k = 0; k < 120; k++) item_phys_tick(&s, pos, trace, &steep);
    CHECK(!s.at_rest && pos[0] > 0.05f, "steep slope: still moving down hill (+x), x %.3f", pos[0]);
    /* a wall: a sideways throw bounces back off x = 0.3 */
    world_t walled = { { 0, 0, 1 }, 0.0f, 0.3f };
    pos[0] = 0; pos[1] = 0; pos[2] = 0.5f;
    const float side[3] = { 0.04f, 0, 0.02f };
    item_phys_start(&s, side);
    run(&s, pos, &walled);
    CHECK(s.at_rest && pos[0] < 0.3f && fabsf(pos[2]) < 1e-3f, "wall: bounced back, rests on the floor at x %.3f z %.4f", pos[0], pos[2]);
    /* no floor: the guard stops it after ITEM_MAX_FALL_TICKS */
    world_t none = { { 0, 0, 1 }, -1e9f, 0.0f };
    pos[0] = pos[1] = pos[2] = 0.0f;
    item_phys_start(&s, NULL);
    t = run(&s, pos, &none);
    CHECK(s.at_rest && t == ITEM_MAX_FALL_TICKS + 1, "no floor: guard after %u ticks", t);
    /* F-PICKUP-STALE-PHYS: one pool slot, the same actor's drop id twice with the pool cleared between (a revert): both fall. Without the clear the second one kept the first one's rest
     * and hung at hand height. */
    {
        item_phys_t slot = { { 0 }, 0, 0, 0 };
        uint32_t slot_id = 0;
        const uint32_t drop = 0x10000u + 7u;
        for (int round = 0; round < 2; round++) {
            float at[3] = { 0, 0, 1.0f };
            CHECK(item_phys_slot(&slot, &slot_id, 1, drop, NULL) == 1, "round %d: the drop starts a fall", round);
            CHECK(item_phys_slot(&slot, &slot_id, 1, drop, NULL) == 0, "round %d: the next frame keeps it", round);
            run(&slot, at, &flat);
            CHECK(slot.at_rest && fabsf(at[2]) < 1e-3f, "round %d: the drop lands, z %.4f", round, at[2]);
            item_phys_slot(&slot, &slot_id, 0, 0, NULL);   /* the pool clears the slot */
            CHECK(slot_id == 0, "round %d: the empty slot forgets the id", round);
        }
    }
    if (!failures) printf("item phys ok\n");
    return failures ? 1 : 0;
}
