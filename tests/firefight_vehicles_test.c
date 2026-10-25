/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/firefight_vehicles_test.c -lm
 * FIREFIGHT / OUTPOST vehicles (FFVEH, Halo: DCE DEPARTURE): the spawn point, the BREAK rules and the Ghost wave rule of src/firefight_vehicles.h. */
#include <stdio.h>
#include <string.h>
#include "firefight_vehicles.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* a world with the kinds of a host (sizes of the d40 barricades, the oxy tank, the field generator) and every prop placed */
static void world_for(ff_world_t *w, int arena, uint32_t seed) {
    memset(w, 0, sizeof(*w)); w->arena = &ff_arenas[arena]; w->seed = seed;
    w->kind[1] = (ff_kind_t){ 1, 0, 30, 216, 0.30f, 0.28f, 0.88f, 0, 0, 0, 0.0f, 0 };
    w->kind[2] = (ff_kind_t){ 1, 0, 22, 356, 0.62f, 0.63f, 0.87f, 0, 0, 0, 0.0f, 0 };
    w->kind[3] = (ff_kind_t){ 1, 0, 14, 335, 0.51f, 0.51f, 0.83f, 0, 0, 0, 0.0f, 0 };
    w->kind[4] = (ff_kind_t){ 1, 1, 4, 1004, 0.40f, 0.16f, 0.83f, 0, 0, 0, 0.0f, 0 };
    ff_props_place(w);
}

int main(void) {
    ff_world_t w;
    const float origin[2] = { 0, 0 };
    float p[3];
    /* every seed of both arenas: a Warthog point inside the barrier, off every prop, 6 wu or more from the player */
    int found = 0, tried = 0;
    for (int arena = 0; arena < FF_ARENAS; arena++)
        for (uint32_t seed = 1; seed < 400; seed++) {
            world_for(&w, arena, seed * 2654435761u);
            tried++;
            if (!ffvh_spawn_point(&w, 1, origin, FFVH_PLAYER_WU, NULL, 0, 1, p)) continue;
            found++;
            const float r = shz_sqrtf(p[0] * p[0] + p[1] * p[1]);
            CHECK(r < ff_arenas[arena].radius - 2.0f, "inside the barrier (r %f of %f)", r, ff_arenas[arena].radius);
            CHECK(r >= FFVH_PLAYER_WU * 0.5f, "away from the player at the centre (%f)", r);
            CHECK(ffvh_spot_clear(&w, p[0], p[1], FFVH_CLEAR_WU), "clear of the props");
            /* every placed prop: none near it, wherever the player stands */
            CHECK(w.count > 3, "props were placed (%u)", w.count);
            for (unsigned i = 0; i < w.count; i++) {
                const float d = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(w.prop[i].x, w.prop[i].y), shz_vec2_init(p[0], p[1])));
                CHECK(d >= FFVH_CLEAR_WU, "a prop %f wu from the spawn", d);
            }
            const float fx = shz_cosf(p[2]), fy = shz_sinf(p[2]);
            CHECK(fx * -p[0] + fy * -p[1] > 0.9f * r, "it faces the centre");
        }
    CHECK(found * 100 >= tried * 99, "a point is found for at least 99%% of the seeds (%d of %d)", found, tried);
    printf("  spawn points: %d of %d seeds\n", found, tried);
    /* the same seed and salt: the same point; nearest picks the one nearest the player */
    world_for(&w, FF_ARENA_PURGATORY, 12345u);
    float a[3], b[3];
    const float player[2] = { 6.0f, 0.0f };
    int ok = ffvh_spawn_point(&w, 3, player, FFVH_PLAYER_WU, NULL, 0, 1, a) && ffvh_spawn_point(&w, 3, player, FFVH_PLAYER_WU, NULL, 0, 1, b);
    CHECK(ok && a[0] == b[0] && a[1] == b[1], "deterministic");
    /* another live vehicle keeps the next 6 wu away */
    const float others[1][2] = { { a[0], a[1] } };
    if (ffvh_spawn_point(&w, 3, player, FFVH_GHOST_PLAYER_WU, others, 1, 0, b)) {
        const float d = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(a[0], a[1]), shz_vec2_init(b[0], b[1])));
        CHECK(d >= FFVH_OTHER_WU, "a Ghost spawns away from the Warthog (%f)", d);
        const float dp = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(player[0], player[1]), shz_vec2_init(b[0], b[1])));
        CHECK(dp >= FFVH_GHOST_PLAYER_WU * 0.5f, "and away from the player (%f)", dp);
    }
    /* the BREAK rules */
    const float R = ff_arenas[FF_ARENA_PURGATORY].radius;
    ffvh_state_t s = { 1, 0, 0, 1.0f, 5.0f };
    CHECK(!ffvh_hog_respawn(&s, R), "an empty upright Warthog stays");
    s.exists = 0; CHECK(ffvh_hog_respawn(&s, R), "gone: back");
    s.exists = 1; s.dead = 1; CHECK(ffvh_hog_respawn(&s, R), "destroyed: back");
    s.dead = 0; s.up_k = 0.2f; CHECK(ffvh_hog_respawn(&s, R), "abandoned upside down: back");
    s.occupied = 1; CHECK(!ffvh_hog_respawn(&s, R), "occupied: never taken away");
    s.occupied = 0; s.up_k = 1.0f; s.r = R; CHECK(ffvh_hog_respawn(&s, R), "abandoned outside the barrier: back");
    ffvh_state_t g = { 1, 0, 0, 1.0f, 5.0f };
    CHECK(!ffvh_ghost_despawn(&g, 0), "this wave's Ghost stays");
    CHECK(ffvh_ghost_despawn(&g, 1), "an empty prize a wave old goes");
    g.occupied = 1; CHECK(!ffvh_ghost_despawn(&g, 3), "a ridden prize stays");
    /* the Ghost wave */
    unsigned extra = 9;
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 4, 0, 1, 1, 1, &extra) == 1 && extra == 0, "wave 4, COVENANT, host has it: a Ghost");
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 8, 0, 1, 1, 2, &extra) == 1, "wave 8 with the Warthog and wave 4's prize: still under the cap");
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 8, 0, 1, 1, 3, &extra) == 0 && extra == FFVH_GHOST_INFANTRY, "the cap full: infantry");
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 4, 0, 0, 1, 1, &extra) == 0 && extra == FFVH_GHOST_INFANTRY, "d40 / ffmaw (no Ghost): +3 infantry");
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 4, 0, 1, 0, 1, &extra) == 0 && extra == FFVH_GHOST_INFANTRY, "no elite or jackal for the seat: infantry");
    CHECK(ffvh_ghost_wave(FF_SIDE_FLOOD, 4, 0, 1, 1, 1, &extra) == 0 && extra == 0, "FLOOD: nothing, nothing extra");
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 5, 0, 1, 1, 1, &extra) == 0 && extra == 0, "wave 5: nothing");
    CHECK(ffvh_ghost_wave(FF_SIDE_COVENANT, 10, 1, 1, 1, 1, &extra) == 0 && extra == 0, "wave 10 MAYHEM: nothing new");
    /* FFVEH2: the arena firing positions: inside the barrier, off the props, most of them there on every seed */
    int total = 0, runs = 0;
    for (int arena = 0; arena < FF_ARENAS; arena++)
        for (uint32_t seed = 1; seed < 200; seed++) {
            world_for(&w, arena, seed * 40503u);
            float pos[FFVH_POSITIONS][3];
            int16_t ids[FFVH_POSITIONS];
            const int n = ffvh_positions(&w, pos, ids, FFVH_POSITIONS);
            total += n; runs++;
            CHECK(n >= 6, "at least 6 positions on every seed (%d)", n);
            for (int k = 0; k < n; k++) {
                const float r = shz_sqrtf(pos[k][0] * pos[k][0] + pos[k][1] * pos[k][1]);
                CHECK(r < ff_arenas[arena].radius - 2.0f && ffvh_spot_clear(&w, pos[k][0], pos[k][1], FFVH_POSITION_CLEAR), "position %d inside and clear", ids[k]);
                CHECK(ids[k] >= 0 && ids[k] < FFVH_POSITIONS && (k == 0 || ids[k] > ids[k - 1]), "stable ids");
            }
        }
    printf("  firing positions: %.1f of %d on average\n", (double)total / (double)runs, FFVH_POSITIONS);
    {   /* WARTHOG INBOUND: the clock hour from the view (12 ahead, 3 right, 6 behind, 9 left), any yaw, wrapped yaws included */
        const float yaws[] = { 0.0f, 1.0f, -2.5f, 3.14159265f, 7.5f, -13.0f };
        for (unsigned k = 0; k < sizeof(yaws) / sizeof(yaws[0]); k++) {
            const shz_sincos_t f = shz_sincosf(yaws[k]);
            const float fx = f.cos, fy = f.sin, rx = f.sin, ry = -f.cos;   /* forward, right (level.c set_camera) */
            CHECK(ffvh_clock(10.0f * fx, 10.0f * fy, yaws[k]) == 12, "ahead is 12 (yaw %f)", (double)yaws[k]);
            CHECK(ffvh_clock(10.0f * rx, 10.0f * ry, yaws[k]) == 3, "right is 3 (yaw %f)", (double)yaws[k]);
            CHECK(ffvh_clock(-10.0f * fx, -10.0f * fy, yaws[k]) == 6, "behind is 6 (yaw %f)", (double)yaws[k]);
            CHECK(ffvh_clock(-10.0f * rx, -10.0f * ry, yaws[k]) == 9, "left is 9 (yaw %f)", (double)yaws[k]);
            for (int h = 1; h <= 12; h++) {   /* every hour, at its own angle (clockwise from ahead) */
                const shz_sincos_t a = shz_sincosf(yaws[k] - (float)h * (6.2831853f / 12.0f));
                CHECK(ffvh_clock(5.0f * a.cos, 5.0f * a.sin, yaws[k]) == h, "hour %d (yaw %f)", h, (double)yaws[k]);
            }
        }
    }
    printf("firefight_vehicles_test: %d checks, %d failures\n", checks, failures);
    if (!failures) printf("firefight_vehicles_test: ok\n");
    return failures ? 1 : 0;
}
