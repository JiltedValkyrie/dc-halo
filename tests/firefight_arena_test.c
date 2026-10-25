/* Host test of FIREFIGHT's BSP arenas (69 ARENA, src/firefight_arenas.h + the BSP parts of src/firefight.h): every baked spot inside its barrier, the barrier round the arena's
 * centre, no plane floor on a BSP arena, the floor from the ground hook, the props round the centre on flat ground only.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/sh4zam/include tests/firefight_arena_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight_arenas.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static float d2(const float *p, const float *c) { return (p[0] - c[0]) * (p[0] - c[0]) + (p[1] - c[1]) * (p[1] - c[1]); }

static const ff_bsp_arena_t *ground_arena;
/* a fake level floor: the centre's height, a 2 wu step up beyond x = centre + 6 (a ledge), nothing (a hole) beyond y = centre + 15 */
static float fake_ground(float x, float y, float *nz) {
    if (y > ground_arena->centre[1] + 15.0f) { *nz = 0.0f; return FF_NO_GROUND; }
    *nz = 1.0f;
    return ground_arena->centre[2] + (x > ground_arena->centre[0] + 6.0f ? 2.0f : 0.0f);
}

static void test_table(void) {
    int seen[2][FF_ARENAS] = { { 0 } };
    CHECK(FF_BSP_ARENA_COUNT >= 4);
    for (unsigned i = 0; i < FF_BSP_ARENA_COUNT; i++) {
        const ff_bsp_arena_t *a = &ff_bsp_arenas[i];
        CHECK(a->arena < FF_ARENAS);
        if (!strcmp(a->map, "b30")) seen[0][a->arena]++;
        if (!strcmp(a->map, "c40")) seen[1][a->arena]++;
        CHECK(a->radius >= 14.0f && a->radius <= 30.0f);
        CHECK(a->start_count == FFAR_STARTS && a->ring_count == FF_RING_ITEMS && a->spawn_count == FFAR_SPAWNS);
        const float r2 = a->radius * a->radius;
        for (unsigned k = 0; k < a->start_count; k++) CHECK(d2(a->starts[k], a->centre) < r2);
        for (unsigned k = 0; k < a->ring_count; k++) CHECK(d2(a->ring[k], a->centre) < r2);
        for (unsigned k = 0; k < a->vehicle_count; k++) CHECK(d2(a->vehicles[k], a->centre) < r2);
        for (unsigned k = 0; k < a->drive_count; k++) CHECK(d2(a->drive[k], a->centre) < r2);
        for (unsigned k = 0; k < a->spawn_count; k++) {
            CHECK(d2(a->spawns[k], a->centre) < r2);
            CHECK(d2(a->spawns[k], a->starts[0]) >= 10.0f * 10.0f - 1e-3f);   /* FF_SPAWN_MIN_DIST from the start */
        }
        for (unsigned k = 0; k < a->vehicle_count; k++)   /* 6 wu from every start, 10 wu from each other (9c) */
            for (unsigned j = 0; j < a->start_count; j++) CHECK(d2(a->vehicles[k], a->starts[j]) >= 36.0f - 1e-3f);
        for (unsigned k = 0; k < a->vehicle_count; k++)
            for (unsigned j = k + 1; j < a->vehicle_count; j++) CHECK(d2(a->vehicles[k], a->vehicles[j]) >= 100.0f - 1e-3f);
    }
    CHECK(seen[0][FF_ARENA_PURGATORY] == 1 && seen[0][FF_ARENA_TERMINUS] == 1);   /* disc 1 Covenant: the b30a beach and plateau */
    CHECK(seen[1][FF_ARENA_PURGATORY] == 1 && seen[1][FF_ARENA_TERMINUS] == 1);   /* disc 2 and the Flood copy: c40_a canyon and snow bowl */
}

static void test_world(const ff_bsp_arena_t *a) {
    ff_world_t w;
    memset(&w, 0, sizeof(w));
    w.arena = &ff_arenas[a->arena];
    w.bsp = a;
    w.seed = 1234u;
    ground_arena = a;
    w.ground = fake_ground;
    CHECK(ff_radius(&w) == a->radius && ff_origin_x(&w) == a->centre[0] && ff_origin_y(&w) == a->centre[1]);
    /* no plane floor: a body far under z 0 falls on (the level's collision holds it, not the arena) */
    ff_hit_t h;
    const float s[3] = { a->centre[0], a->centre[1], -40.0f }, e[3] = { a->centre[0], a->centre[1], -41.0f };
    CHECK(!ff_trace(&w, s, e, 0.3f, &h));
    /* the barrier round the centre: a walk out from the centre stops at radius - body radius */
    const float out_a[3] = { a->centre[0], a->centre[1], 0.0f }, out_b[3] = { a->centre[0] + a->radius + 5.0f, a->centre[1], 0.0f };
    CHECK(ff_trace(&w, out_a, out_b, 0.3f, &h));
    const float stop = out_a[0] + (out_b[0] - out_a[0]) * h.fraction - a->centre[0];
    CHECK(fabsf(stop - (a->radius - 0.3f)) < 0.01f && h.normal[0] < -0.99f);
    /* the same walk at the origin (far from this centre) is outside the barrier at once */
    const float o_a[3] = { 0.0f, 0.0f, 0.0f }, o_b[3] = { 1.0f, 0.0f, 0.0f };
    if (d2(o_a, a->centre) > (a->radius + 2.0f) * (a->radius + 2.0f)) CHECK(ff_trace(&w, o_a, o_b, 0.3f, &h) && h.fraction == 0.0f);
    /* the floor from the hook, the centre's height where it has none */
    CHECK(ff_floor_at(&w, a->centre[0], a->centre[1]) == a->centre[2]);
    CHECK(ff_floor_at(&w, a->centre[0] + 8.0f, a->centre[1]) == a->centre[2] + 2.0f);
    CHECK(ff_floor_at(&w, a->centre[0], a->centre[1] + 18.0f) == a->centre[2]);
    /* the ring: the baked spots */
    for (unsigned i = 0; i < FF_RING_ITEMS; i++) {
        float r[3];
        ff_ring_spot(&w, i, r);
        CHECK(r[0] == a->ring[i][0] && r[1] == a->ring[i][1] && r[2] == a->ring[i][2]);
    }
    /* the props: round the centre, inside the barrier, none on the ledge's edge or over the hole */
    w.kind[1] = (ff_kind_t){ 1, 0, 30, 216, 0.30f, 0.28f, 0.88f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0 };
    w.kind[2] = (ff_kind_t){ 1, 0, 22, 356, 0.62f, 0.63f, 0.87f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0 };
    ff_props_place(&w);
    CHECK(w.count > 10);
    for (unsigned i = 0; i < w.count; i++) {
        const ff_prop_t *p = &w.prop[i];
        const float c[2] = { p->x, p->y };
        CHECK(d2(c, a->centre) < a->radius * a->radius);
        CHECK(!(p->x - p->hx <= a->centre[0] + 6.0f && p->x + p->hx > a->centre[0] + 6.0f));   /* no footprint across the 2 wu step */
        CHECK(p->y + p->hy <= a->centre[1] + 15.0f);
        CHECK(d2(c, a->starts[0]) >= FF_CLEAR_R * FF_CLEAR_R);
    }
}

int main(void) {
    test_table();
    for (unsigned i = 0; i < FF_BSP_ARENA_COUNT; i++) test_world(&ff_bsp_arenas[i]);
    /* the plane is unchanged: no bsp, the floor at z 0 and the barrier round the origin */
    ff_world_t w;
    memset(&w, 0, sizeof(w));
    ff_hit_t h;
    const float s[3] = { 0.0f, 0.0f, 1.0f }, e[3] = { 0.0f, 0.0f, -1.0f };
    CHECK(ff_trace(&w, s, e, 0.3f, &h) && fabsf(h.fraction - 0.35f) < 1e-4f);
    CHECK(ff_floor_at(&w, 3.0f, 4.0f) == 0.0f && ff_radius(&w) == FF_RADIUS);
    if (failures) return 1;
    printf("firefight_arena_test: ok, %u arenas\n", (unsigned)FF_BSP_ARENA_COUNT);
    return 0;
}
