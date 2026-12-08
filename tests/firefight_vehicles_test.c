/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_vehicles_test.c -lm
 * FIREFIGHT / OUTPOST vehicles (FFVEH, Halo: DCE DEPARTURE): the spawn point, the BREAK rules and the Ghost wave rule of src/firefight_vehicles.h. */
#include <stdio.h>
#include <string.h>
#include "firefight_vehicles.h"
#include "firefight_arena_set.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* a world with the kinds of a host (sizes of the d40 barricades, the oxy tank, the field generator) and every prop placed */
static void world_for(ff_world_t *w, int arena, uint32_t seed) {
    memset(w, 0, sizeof(*w)); w->arena = &ff_arenas[arena]; w->seed = seed;
    w->kind[1] = (ff_kind_t){ 1, 0, 30, 216, 0.30f, 0.28f, 0.88f, 0, 0, 0, 0.0f, 0, 0, 0, 0, { 0 } };
    w->kind[2] = (ff_kind_t){ 1, 0, 22, 356, 0.62f, 0.63f, 0.87f, 0, 0, 0, 0.0f, 0, 0, 0, 0, { 0 } };
    w->kind[3] = (ff_kind_t){ 1, 0, 14, 335, 0.51f, 0.51f, 0.83f, 0, 0, 0, 0.0f, 0, 0, 0, 0, { 0 } };
    w->kind[4] = (ff_kind_t){ 1, 1, 4, 1004, 0.40f, 0.16f, 0.83f, 0, 0, 0, 0.0f, 0, 0, 0, 0, { 0 } };
    ff_props_place(w);
}

int main(void) {
    ffas_init();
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
    /* 69 ARENA: on a piece of a real level the vehicles use the arena's baked spots and drive positions (firefight_arenas.h), every arena of the table */
    for (unsigned ai = 0; ai < ffas_n; ai++) {
        const ff_bsp_arena_t *a = ffas_list[ai];
        ff_world_t w;
        memset(&w, 0, sizeof(w)); w.arena = &ff_arenas[a->arena]; w.bsp = a; w.seed = 77u + ai;
        const float player[2] = { a->starts[0][0], a->starts[0][1] };
        float at[3];
        if (ff_bsp_arena_free_play(a) && a->pick < FF_PICK_H2) CHECK(a->vehicle_count >= 1 && a->drive_count >= 6, "%s arena %d: %d vehicle spots, %d drive positions", a->map, a->arena, a->vehicle_count, a->drive_count);
        if (!a->vehicle_count) {   /* OUTPOST M2: a piece with no Warthog ground (a contract piece of rooms, an H2b war game): no vehicle, ever */
            CHECK(!ffvh_spawn_point(&w, 1, player, FFVH_PLAYER_WU, NULL, 0, 1, at), "%s %s: no spots, no Warthog", a->map, a->name);
            continue;
        }
        for (uint32_t salt = 1; salt <= 20; salt++) {   /* the Warthog: a baked spot, the nearest clear one at least FFVH_PLAYER_WU from the player, the baked yaw */
            CHECK(ffvh_spawn_point(&w, salt, player, FFVH_PLAYER_WU, NULL, 0, 1, at), "%s: a Warthog spot", a->map);
            int on = -1;
            for (int i = 0; i < a->vehicle_count; i++) if (a->vehicles[i][0] == at[0] && a->vehicles[i][1] == at[1] && a->vehicles[i][3] == at[2]) on = i;
            CHECK(on >= 0, "%s: the spot is a baked one", a->map);
            const float d = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(at[0], at[1]), shz_vec2_init(player[0], player[1])));
            CHECK(d >= FFVH_PLAYER_WU * 0.5f, "%s: %.1f wu from the player", a->map, (double)d);
            for (int i = 0; i < a->vehicle_count; i++) {   /* nearest: no clear baked spot nearer that keeps the full distance */
                const float di = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(a->vehicles[i][0], a->vehicles[i][1]), shz_vec2_init(player[0], player[1])));
                if (d >= FFVH_PLAYER_WU) CHECK(!(di >= FFVH_PLAYER_WU && di < d - 1e-4f), "%s: spot %d (%.1f) is nearer than the pick (%.1f)", a->map, i, (double)di, (double)d);
            }
        }
        {   /* a wreck (a placed prop) on the pick: the next spot instead; the Warthog there: a Ghost goes elsewhere */
            CHECK(ffvh_spawn_point(&w, 3, player, FFVH_PLAYER_WU, NULL, 0, 1, at), "first pick");
            const float first[2] = { at[0], at[1] };
            w.prop[0] = (ff_prop_t){ 0 };
            w.prop[0].kind = 1; w.prop[0].x = first[0]; w.prop[0].y = first[1]; w.prop[0].hx = 1.3f; w.prop[0].hy = 0.6f;
            w.count = 1;
            if (a->vehicle_count > 1 && ffvh_spawn_point(&w, 3, player, FFVH_PLAYER_WU, NULL, 0, 1, at))
                CHECK(at[0] != first[0] || at[1] != first[1], "%s: a wreck on the spot moves the Warthog", a->map);
            w.count = 0;
            const float hog[1][2] = { { first[0], first[1] } };
            if (ffvh_spawn_point(&w, 5, player, FFVH_GHOST_PLAYER_WU, hog, 1, 0, at))
                CHECK(shz_vec2_distance_sqr(shz_vec2_init(at[0], at[1]), shz_vec2_init(first[0], first[1])) >= FFVH_OTHER_WU * FFVH_OTHER_WU, "%s: the Ghost keeps off the Warthog", a->map);
        }
        {   /* the drive positions: the baked ones in their order (the id is the index), their own height */
            float pos[FFVH_POSITIONS][3];
            int16_t ids[FFVH_POSITIONS];
            const int n = ffvh_positions(&w, pos, ids, FFVH_POSITIONS);
            CHECK(n == (a->drive_count < FFVH_POSITIONS ? a->drive_count : FFVH_POSITIONS), "%s: %d drive positions", a->map, n);
            for (int k = 0; k < n; k++)
                CHECK(ids[k] == k && pos[k][0] == a->drive[k][0] && pos[k][1] == a->drive[k][1] && pos[k][2] == a->drive[k][2], "%s: drive %d", a->map, k);
        }
        {   /* the BREAK's barrier test is from the arena's centre: a Warthog parked at a baked spot is inside; one past the radius is out */
            const float r_in = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(a->vehicles[0][0], a->vehicles[0][1]), shz_vec2_init(ff_origin_x(&w), ff_origin_y(&w))));
            const ffvh_state_t in = { 1, 0, 0, 1.0f, r_in }, out = { 1, 0, 0, 1.0f, ff_radius(&w) + 1.0f };
            CHECK(!ffvh_hog_respawn(&in, ff_radius(&w)), "%s: parked on its spot (%.1f wu from the centre): stays", a->map, (double)r_in);
            CHECK(ffvh_hog_respawn(&out, ff_radius(&w)), "%s: outside the barrier: respawns", a->map);
        }
    }
    {   /* an arena with no vehicle spot (a rooms-only host): no vehicle, ever */
        ff_bsp_arena_t none;
        memset(&none, 0, sizeof(none)); none.radius = 12.0f;
        ff_world_t w;
        memset(&w, 0, sizeof(w)); w.arena = &ff_arenas[0]; w.bsp = &none;
        const float player[2] = { 0, 0 };
        float at[3];
        CHECK(!ffvh_spawn_point(&w, 1, player, FFVH_PLAYER_WU, NULL, 0, 1, at), "no spots: no Warthog");
    }
    /* the barrier for an AI driver: a goal outside the ring is moved onto it FFVH_BARRIER_MARGIN (1.5 wu) inside, along the same ray; a goal inside is left alone */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w)); w.arena = &ff_arenas[FF_ARENA_PURGATORY];
        const float R = ff_radius(&w);
        float g[3] = { 0.0f, 0.0f, 1.0f };
        CHECK(!ffvh_clamp_goal(&w, g) && g[0] == 0.0f && g[1] == 0.0f, "the centre stays");
        float h[3] = { R - FFVH_BARRIER_MARGIN - 0.01f, 0.0f, 1.0f };
        CHECK(!ffvh_clamp_goal(&w, h) && h[0] == R - FFVH_BARRIER_MARGIN - 0.01f, "1.5 wu inside the ring stays (%f)", (double)h[0]);
        float o[3] = { 2.0f * R, 0.0f, 1.0f };
        CHECK(ffvh_clamp_goal(&w, o) && fabsf(o[0] - (R - FFVH_BARRIER_MARGIN)) < 1e-3f && o[1] == 0.0f && o[2] == 1.0f, "twice the radius lands %g wu inside the ring (%f)", (double)FFVH_BARRIER_MARGIN, (double)o[0]);
        float d[3] = { 3.0f * R, 4.0f * R, 5.0f };
        CHECK(ffvh_clamp_goal(&w, d) && fabsf(shz_sqrtf(d[0] * d[0] + d[1] * d[1]) - (R - FFVH_BARRIER_MARGIN)) < 1e-3f && fabsf(d[1] / d[0] - 4.0f / 3.0f) < 1e-4f, "a diagonal keeps its direction (%f, %f)", (double)d[0], (double)d[1]);
        for (unsigned ai = 0; ai < FF_BSP_ARENA_COUNT; ai++) {   /* a real level's arena: the circle is round the baked centre */
            ff_world_t b;
            memset(&b, 0, sizeof(b)); b.arena = &ff_arenas[ff_bsp_arenas[ai].arena]; b.bsp = &ff_bsp_arenas[ai];
            const float cx = ff_origin_x(&b), cy = ff_origin_y(&b), r = ff_radius(&b);
            float p[3] = { cx + 1.5f * r, cy - 0.5f * r, 0.0f };
            CHECK(ffvh_clamp_goal(&b, p), "%s: outside is moved", ff_bsp_arenas[ai].map);
            CHECK(fabsf(shz_sqrtf((p[0] - cx) * (p[0] - cx) + (p[1] - cy) * (p[1] - cy)) - (r - FFVH_BARRIER_MARGIN)) < 1e-3f, "%s: onto the circle %g inside", ff_bsp_arenas[ai].map, (double)FFVH_BARRIER_MARGIN);
            for (unsigned k = 0; k < b.bsp->drive_count; k++) {
                float q[3] = { b.bsp->drive[k][0], b.bsp->drive[k][1], b.bsp->drive[k][2] };
                CHECK(!ffvh_clamp_goal(&b, q), "%s: the baked drive position %u is already inside", ff_bsp_arenas[ai].map, k);
            }
        }
    }
    printf("firefight_vehicles_test: %d checks, %d failures\n", checks, failures);
    if (!failures) printf("firefight_vehicles_test: ok\n");
    return failures ? 1 : 0;
}
