/* Host test of FIREFIGHT's BSP arenas (69 ARENA, src/firefight_arenas.h + the BSP parts of src/firefight.h): every baked spot inside its barrier, the barrier round the arena's
 * centre, no plane floor on a BSP arena, the floor from the ground hook, the props round the centre on flat ground only.
 * OUTPOST M2: the arena model (barrier on / off, the spawn minimum and the floor trace per piece, the free-play four exactly as before), the contract-only pieces, the rooms' props in the
 * play area, the kill volumes and no-go cells (src/firefight_nogo.h), and the scaled spawn distance through ffsp_pick (src/firefight_spawn.h).
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_arena_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight_arena_set.h"
#include "firefight_spawn.h"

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

/* body runs for every baked spot p of a */
#define EACH_SPOT(a, p, ...) do { \
    for (unsigned k_ = 0; k_ < (a)->start_count; k_++) { const float *p = (a)->starts[k_]; __VA_ARGS__; } \
    for (unsigned k_ = 0; k_ < (a)->ring_count; k_++) { const float *p = (a)->ring[k_]; __VA_ARGS__; } \
    for (unsigned k_ = 0; k_ < (a)->spawn_count; k_++) { const float *p = (a)->spawns[k_]; __VA_ARGS__; } \
    for (unsigned k_ = 0; k_ < (a)->vehicle_count; k_++) { const float *p = (a)->vehicles[k_]; __VA_ARGS__; } \
    for (unsigned k_ = 0; k_ < (a)->drive_count; k_++) { const float *p = (a)->drive[k_]; __VA_ARGS__; } } while (0)

static void test_table(void) {
    int seen[2][FF_ARENAS] = { { 0 } }, contract_seen[28] = { 0 };
    unsigned free_play = 0, contract_only = 0, rooms = 0, with_nogo = 0, keep_only = 0;
    CHECK(FF_BSP_ARENA_COUNT == 12);   /* OUTPOST M2: only the free-play rows are resident (the CE four and H2b's war games on c40 and b30); the contract pieces are read from the arenas files (firefight_arena_file.h) */
    CHECK(ffas_loaded == 19 && ffas_n == 31);   /* the 8 free-play rows + the 19 Halo CE contract pieces of docs/archive/outpost/OUTPOST_MISSIONS.md section 12 */
    for (unsigned i = 0; i < ffas_n; i++) {
        const ff_bsp_arena_t *a = ffas_list[i];
        CHECK(a->arena < FF_ARENAS);
        CHECK(a->barrier <= 1);
        if (ff_bsp_arena_free_play(a)) {   /* the four of today, in behaviour: barrier on, 10 wu spawn minimum (scale exactly 1), the trace from 25 wu up, no kill volume */
            free_play++;
            if (a->pick < FF_PICK_H2 && !strcmp(a->map, "b30")) seen[0][a->arena]++;   /* the Halo CE pieces; H2b's war games follow */
            if (a->pick < FF_PICK_H2 && !strcmp(a->map, "c40")) seen[1][a->arena]++;
            CHECK(a->barrier == 1 && a->near_dm == 100 && a->up_dm == 250 && a->nogo == NULL);
            CHECK(ff_bsp_spawn_scale(a) == 1.0f && ff_bsp_ground_up(a) == 25.0f);
            CHECK(a->radius == 22.0f);
            CHECK(a->pick >= FF_PICK_H2 ? a->contract == 0 : (a->contract == 9 || a->contract == 10 || a->contract == 20 || a->contract == 21));
        } else {
            contract_only++;
            CHECK(a->pick == FF_PICK_CONTRACT);
            CHECK(a->contract >= 1 && a->contract <= 27);
            CHECK(a->near_dm >= 40 && a->near_dm <= 100);   /* 4 .. 10 wu */
            CHECK(a->up_dm > 0);
            rooms += !a->barrier;
            with_nogo += a->nogo && a->nogo->boxes;
            keep_only += a->nogo && !a->nogo->boxes;
        }
        if (a->contract && a->contract < 28) contract_seen[a->contract]++;
        CHECK(a->radius >= (a->barrier ? 14.0f : 8.0f) && a->radius <= 30.0f);
        CHECK(a->start_count == FFAR_STARTS && a->ring_count == FF_RING_ITEMS && a->spawn_count <= FFAR_SPAWNS && (a->pick >= FF_PICK_H2 ? a->spawn_count >= 8 : a->spawn_count == FFAR_SPAWNS));   /* a Halo 2 war game is small: fewer spawn spots (level.c walks spawn_count) */
        const float r2 = a->radius * a->radius, near = (float)a->near_dm / 10.0f;
        EACH_SPOT(a, p, CHECK(d2(p, a->centre) < r2));
        for (unsigned k = 0; k < a->spawn_count; k++) CHECK(d2(a->spawns[k], a->starts[0]) >= near * near - 1e-3f);   /* the piece's spawn minimum from the start */
        for (unsigned k = 0; k < a->vehicle_count; k++)   /* 6 wu from every start, 10 wu from each other (9c) */
            for (unsigned j = 0; j < a->start_count; j++) CHECK(d2(a->vehicles[k], a->starts[j]) >= 36.0f - 1e-3f);
        for (unsigned k = 0; k < a->vehicle_count; k++)
            for (unsigned j = k + 1; j < a->vehicle_count; j++) CHECK(d2(a->vehicles[k], a->vehicles[j]) >= 100.0f - 1e-3f);
        if (a->nogo) CHECK(a->vehicle_count == 0 && a->drive_count == 0);
        if (a->nogo) {   /* no spot on a no-go cell, none (feet or eye) in a kill volume */
            CHECK(a->nogo->boxes <= FFNG_BOXES && a->nogo->bits && a->nogo->gw && a->nogo->gh);
            EACH_SPOT(a, p, { const float eye[3] = { p[0], p[1], p[2] + 0.62f }; CHECK(!ff_nogo_cell(a->nogo, p[0], p[1])); CHECK(!ff_nogo_kills(a->nogo, eye)); CHECK(!ff_nogo_kills(a->nogo, p)); });
            CHECK(!ff_nogo_blocks(a->nogo, a->starts[0], a->starts[1][0], a->starts[1][1]));   /* the starts are clear of the shaft */
        }
    }
    CHECK(free_play == 12 && contract_only == 19);
    CHECK(rooms == 8);          /* MESS HALL, LIFEBOAT BAY, SHUTTLE BAY, SECURITY CENTRE, THE GENERATOR, SHUTTLE BAY FLOODED, THE CONTROL DECK, ENGINE ROOM (walls close them in;
                                 * THE STACKS and INDEX VAULT run on past their reach: the barrier contains them) */
    CHECK(with_nogo == 1);      /* INDEX VAULT: c20's fall_killer3 round the Index shaft */
    CHECK(keep_only == 1);      /* LIFEBOAT BAY (#343): no-go cells over the three pod channels, no kill volume (boxes 0) */
    for (unsigned c = 1; c <= 27; c++) CHECK(contract_seen[c] == (c == 6 || c == 14 || c == 19 || c == 25 ? 0 : 1));   /* every Halo CE contract once; the WAR GAMES four are Halo 2 (later) */
    CHECK(seen[0][FF_ARENA_PURGATORY] == 1 && seen[0][FF_ARENA_TERMINUS] == 1);   /* disc 1 Covenant: the b30a beach and plateau */
    CHECK(seen[1][FF_ARENA_PURGATORY] == 1 && seen[1][FF_ARENA_TERMINUS] == 1);   /* disc 2 and the Flood copy: c40_a canyon and snow bowl */
    unsigned vault = 0;
    for (unsigned i = 0; i < ffas_n; i++) {   /* the INDEX VAULT piece carries the shaft */
        const ff_bsp_arena_t *a = ffas_list[i];
        if (strcmp(a->name, "INDEX VAULT")) continue;
        vault++;
        CHECK(a->nogo && a->barrier && a->contract == 18 && !strcmp(a->bsp, "c20_4"));
        CHECK(a->vehicle_count == 0 && a->drive_count == 0);   /* a kill volume piece has no Warthog (the vehicle code has no no-go test) */
        CHECK(a->nogo->holes != NULL);
    }
    CHECK(vault == 1);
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
    CHECK(ff_barrier_on(&w) == a->barrier);
    /* no plane floor: a body far under z 0 falls on (the level's collision holds it, not the arena) */
    ff_hit_t h;
    const float s[3] = { a->centre[0], a->centre[1], -40.0f }, e[3] = { a->centre[0], a->centre[1], -41.0f };
    CHECK(!ff_trace(&w, s, e, 0.3f, &h));
    const float out_a[3] = { a->centre[0], a->centre[1], 0.0f }, out_b[3] = { a->centre[0] + a->radius + 5.0f, a->centre[1], 0.0f };
    if (a->barrier) {   /* the barrier round the centre: a walk out from the centre stops at radius - body radius */
        CHECK(ff_trace(&w, out_a, out_b, 0.3f, &h));
        const float stop = out_a[0] + (out_b[0] - out_a[0]) * h.fraction - a->centre[0];
        CHECK(fabsf(stop - (a->radius - 0.3f)) < 0.01f && h.normal[0] < -0.99f);
        /* the origin (far from this centre) is outside the barrier: a walk further away from the centre stops at once */
        const float o_a[3] = { 0.0f, 0.0f, 0.0f }, o_b[3] = { a->centre[0] > 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f };
        if (d2(o_a, a->centre) > (a->radius + 2.0f) * (a->radius + 2.0f)) CHECK(ff_trace(&w, o_a, o_b, 0.3f, &h) && h.fraction == 0.0f);
    } else {   /* OUTPOST M2, a rooms piece: no barrier anywhere (the level's walls contain the fight) */
        float n[3];
        CHECK(ff_barrier_trace(&w, out_a, out_b, 0.3f, n) == 1.0f);
        CHECK(!ff_trace(&w, out_a, out_b, 0.3f, &h));
    }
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
    /* the floor reference of a rooms piece: the nearest baked spot's floor (a start's own spot gives its own height) */
    CHECK(ff_ground_ref(a, a->starts[0][0], a->starts[0][1]) == a->starts[0][2]);
    /* the props: round the centre, inside the barrier, none on the ledge's edge or over the hole; a rooms piece's only near a baked spot (its play area) */
    w.kind[1] = (ff_kind_t){ 1, 0, 30, 216, 0.30f, 0.28f, 0.88f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
    w.kind[2] = (ff_kind_t){ 1, 0, 22, 356, 0.62f, 0.63f, 0.87f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
    ff_props_place(&w);
    CHECK(w.count > (a->barrier ? 10u : 0u));
    for (unsigned i = 0; i < w.count; i++) {
        const ff_prop_t *p = &w.prop[i];
        const float c[2] = { p->x, p->y };
        CHECK(d2(c, a->centre) < a->radius * a->radius);
        CHECK(!(p->x - p->hx <= a->centre[0] + 6.0f && p->x + p->hx > a->centre[0] + 6.0f));   /* no footprint across the 2 wu step */
        CHECK(p->y + p->hy <= a->centre[1] + 15.0f);
        CHECK(d2(c, a->starts[0]) >= FF_CLEAR_R * FF_CLEAR_R);
        if (!a->barrier) CHECK(ff_bsp_near_spot(a, p->x, p->y, FF_ROOM_PROP_WU));
    }
}

/* Her 2nd playtest, addendum 3 G: "she can walk through the barrier". The OpenCE mover's walk is clipped by ff_barrier_trace (level.c player_clip / bip_world_clip): a body walking
 * straight across the circle, step by step with the slide along the wall, never ends a step past radius - body radius, on the plane and on every barrier BSP arena; one already outside
 * may walk back in, never further out. */
static unsigned test_walk(const ff_world_t *w) {
    const float ox = ff_origin_x(w), oy = ff_origin_y(w), R = ff_radius(w), r = 0.25f;
    unsigned steps = 0;
    for (int dir = 0; dir < 16; dir++) {
        const float a = (float)dir * 0.39269908f, dx = cosf(a) * 0.12f, dy = sinf(a) * 0.12f;   /* 0.12 wu a tick: a sprint */
        float p[3] = { ox - cosf(a) * (R - 2.0f), oy - sinf(a) * (R - 2.0f), 3.0f };
        for (int t = 0; t < 600; t++, steps++) {
            float q[3] = { p[0] + dx + 0.03f * cosf(a + 1.5707963f), p[1] + dy + 0.03f * sinf(a + 1.5707963f), p[2] }, n[3];
            const float f = ff_barrier_trace(w, p, q, r, n);
            if (f < 1.0f) {   /* the mover's answer: stop at the wall, slide the rest along it */
                const float sx = (q[0] - p[0]) * (1.0f - f), sy = (q[1] - p[1]) * (1.0f - f), dot = sx * n[0] + sy * n[1];
                p[0] += (q[0] - p[0]) * f; p[1] += (q[1] - p[1]) * f;
                float s2[3] = { p[0] + sx - dot * n[0], p[1] + sy - dot * n[1], p[2] }, n2[3];
                const float g = ff_barrier_trace(w, p, s2, r, n2);
                p[0] += (s2[0] - p[0]) * g; p[1] += (s2[1] - p[1]) * g;
            } else { p[0] = q[0]; p[1] = q[1]; }
            const float d = sqrtf((p[0] - ox) * (p[0] - ox) + (p[1] - oy) * (p[1] - oy));
            CHECK(d <= R - r + 1e-3f);
        }
    }
    float n[3];
    const float out_a[3] = { ox + R + 1.0f, oy, 0.0f }, out_b[3] = { ox + R + 2.0f, oy, 0.0f }, in_b[3] = { ox + R, oy, 0.0f };
    CHECK(ff_barrier_trace(w, out_a, out_b, r, n) == 0.0f);   /* outside: no further out */
    CHECK(ff_barrier_trace(w, out_a, in_b, r, n) == 1.0f);    /* ... but back in */
    return steps;
}

/* OUTPOST M2, firefight_nogo.h on a made-up shaft: a 6 x 6 grid from (10, 20), the middle 2 x 2 open air (holes) and the lip round it (4 x 4 set); a kill volume (12..14, 22..24, 2..4.8). */
static void test_nogo(void) {
    uint8_t bits[5] = { 0 }, holes[5] = { 0 };
    for (unsigned j = 1; j <= 4; j++)
        for (unsigned i = 1; i <= 4; i++) {
            const unsigned n = j * 6 + i;
            bits[n >> 3] |= (uint8_t)(1u << (n & 7u));
            if (i >= 2 && i <= 3 && j >= 2 && j <= 3) holes[n >> 3] |= (uint8_t)(1u << (n & 7u));
        }
    const ff_nogo_t g = { 1, 6, 6, { { 120, 220, 20, 140, 240, 48 } }, 100, 200, 15, 63, bits, holes };
    CHECK(ff_nogo_hole(&g, 13.0f, 23.0f) && !ff_nogo_hole(&g, 11.5f, 21.5f) && !ff_nogo_hole(NULL, 13.0f, 23.0f));
    /* the cells */
    CHECK(!ff_nogo_cell(&g, 10.5f, 20.5f) && ff_nogo_cell(&g, 11.5f, 21.5f) && ff_nogo_cell(&g, 13.0f, 23.0f) && !ff_nogo_cell(&g, 15.5f, 23.0f));
    CHECK(!ff_nogo_cell(&g, 9.0f, 23.0f) && !ff_nogo_cell(&g, 13.0f, 30.0f) && !ff_nogo_cell(NULL, 13.0f, 23.0f));
    /* the kill volume: the open box, as campaign_contains */
    const float in[3] = { 13.0f, 23.0f, 3.0f }, edge[3] = { 12.0f, 23.0f, 3.0f }, over[3] = { 13.0f, 23.0f, 5.5f };
    CHECK(ff_nogo_kills(&g, in) && !ff_nogo_kills(&g, edge) && !ff_nogo_kills(&g, over) && !ff_nogo_kills(NULL, in));
    /* fallen: in the box's xy under its top (down the shaft, any depth) is lost for good; standing on the floor round it (over the top) is not */
    const float deep[3] = { 13.0f, 23.0f, -30.0f }, floor_over[3] = { 13.0f, 23.0f, 5.0f }, beside[3] = { 9.0f, 23.0f, -30.0f };
    CHECK(ff_nogo_fell(&g, in) && ff_nogo_fell(&g, deep) && !ff_nogo_fell(&g, floor_over) && !ff_nogo_fell(&g, beside) && !ff_nogo_fell(NULL, deep));
    /* the bots' moves from a floor at z 5 (inside the gate 1.5 .. 6.3) */
    const float west[3] = { 9.0f, 23.0f, 5.0f }, lip[3] = { 11.5f, 23.0f, 5.0f }, high[3] = { 9.0f, 23.0f, 9.0f }, low[3] = { 9.0f, 23.0f, 1.0f };
    CHECK(ff_nogo_blocks(&g, west, 13.0f, 23.0f));     /* the goal over the shaft */
    CHECK(ff_nogo_blocks(&g, west, 17.0f, 23.0f));     /* across it to the far side */
    CHECK(!ff_nogo_blocks(&g, west, 9.0f, 27.0f));     /* round it */
    CHECK(!ff_nogo_blocks(&g, lip, 8.0f, 23.0f));      /* on the lip, out to a clear cell */
    CHECK(ff_nogo_blocks(&g, lip, 12.5f, 23.0f));      /* ... but not further in */
    CHECK(ff_nogo_blocks(&g, lip, 17.0f, 23.0f));      /* ... nor across the holes to clear floor on the far side */
    CHECK(!ff_nogo_blocks(&g, (const float[3]){ 11.5f, 21.5f, 5.0f }, 11.5f, 25.5f));   /* along the lip, out to clear floor: no hole on the way */
    CHECK(!ff_nogo_blocks(&g, high, 13.0f, 23.0f) && !ff_nogo_blocks(&g, low, 13.0f, 23.0f));   /* a floor far over or under the volume: nothing counts */
    CHECK(!ff_nogo_blocks(NULL, west, 13.0f, 23.0f));
}

/* OUTPOST M2, ff_nogo_steer: a walk round a shaft. Steps of 0.25 wu towards what the steer gives, each from the new place; 1 when it ends within 0.5 wu of the goal (or of its pulled-back
 * point) in max steps, never standing on a hole cell; 0 when it holds or runs out. */
static int walk_round(const ff_nogo_t *g, const float from[3], const float goal[2], unsigned max, unsigned *holes_hit) {
    float p[3] = { from[0], from[1], from[2] };
    int8_t side = 0;
    for (unsigned k = 0; k < max; k++) {
        float to[2] = { goal[0], goal[1] };
        const int how = ff_nogo_steer(g, p, to, 0, &side);
        if (how == FFNG_HOLD) return 0;
        const float dx = to[0] - p[0], dy = to[1] - p[1], d = sqrtf(dx * dx + dy * dy);
        if (how == FFNG_STRAIGHT && d < 0.5f) return 1;
        const float st = d < 0.25f ? d : 0.25f;
        if (d > 1e-6f) { p[0] += dx / d * st; p[1] += dy / d * st; }
        if (ff_nogo_hole(g, p[0], p[1])) ++*holes_hit;
    }
    return 0;
}

static void test_nogo_steer(void) {
    /* a round shaft: a 24 x 24 grid from (0, 0), holes within 5 wu of (12, 12), the lip one cell round them */
    static uint8_t bits[72], holes[72];
    memset(bits, 0, sizeof(bits)); memset(holes, 0, sizeof(holes));
    for (int j = 0; j < 24; j++)
        for (int i = 0; i < 24; i++) {
            const float dx = (float)i + 0.5f - 12.0f, dy = (float)j + 0.5f - 12.0f;
            if (dx * dx + dy * dy > 25.0f) continue;
            const unsigned n = (unsigned)(j * 24 + i);
            holes[n >> 3] |= (uint8_t)(1u << (n & 7u));
            for (int dj = -1; dj <= 1; dj++)
                for (int di = -1; di <= 1; di++) {
                    const int ii = i + di, jj = j + dj;
                    if (ii < 0 || jj < 0 || ii >= 24 || jj >= 24) continue;
                    const unsigned m = (unsigned)(jj * 24 + ii);
                    bits[m >> 3] |= (uint8_t)(1u << (m & 7u));
                }
        }
    const ff_nogo_t g = { 0, 24, 24, { { 0 } }, 0, 0, -10, 10, bits, holes };
    unsigned hit = 0;
    const float west[3] = { 2.0f, 12.0f, 0.0f }, east[2] = { 22.0f, 12.0f }, near_east[2] = { 21.5f, 12.3f };
    CHECK(ff_nogo_blocks(&g, west, east[0], east[1]));            /* the straight line is over the shaft */
    CHECK(walk_round(&g, west, east, 400, &hit) && hit == 0);      /* ... the walk goes round it, on clear floor */
    CHECK(walk_round(&g, (const float[3]){ 21.5f, 11.7f, 0.0f }, (const float[2]){ 2.5f, 12.3f }, 400, &hit) && hit == 0);   /* and back the other way */
    CHECK(walk_round(&g, west, near_east, 400, &hit) && hit == 0);
    /* the player at the edge: a follow goal on the lip is pulled back to clear floor, and walked */
    float lip_goal[2] = { 12.5f, 6.5f };   /* the lip cell under the shaft's south edge (the holes start at y 7) */
    int8_t side = 0;
    CHECK(ff_nogo_cell(&g, lip_goal[0], lip_goal[1]) && !ff_nogo_hole(&g, lip_goal[0], lip_goal[1]));
    CHECK(ff_nogo_steer(&g, (const float[3]){ 12.5f, 0.5f, 0.0f }, lip_goal, 0, &side) == FFNG_STRAIGHT && !ff_nogo_cell(&g, lip_goal[0], lip_goal[1]) && lip_goal[1] < 6.0f);
    /* a revive walk to a body on the lip goes straight to it when the line meets no hole; a follow goal there is pulled back */
    float body[2] = { 12.5f, 6.5f };
    CHECK(ff_nogo_steer(&g, (const float[3]){ 12.5f, 5.0f, 0.0f }, body, 1, &side) == FFNG_STRAIGHT && body[1] == 6.5f);
    CHECK(!ff_nogo_holes_on(&g, (const float[3]){ 12.5f, 5.0f, 0.0f }, 12.5f, 6.5f) && ff_nogo_holes_on(&g, (const float[3]){ 12.5f, 5.0f, 0.0f }, 12.5f, 9.0f));
    /* a goal over a hole has no clear point: stand */
    float hole_goal[2] = { 12.0f, 12.0f };
    CHECK(ff_nogo_steer(&g, west, hole_goal, 0, &side) == FFNG_HOLD);
    /* no cells: straight, the goal untouched */
    float free_goal[2] = { 22.0f, 12.0f };
    CHECK(ff_nogo_steer(NULL, west, free_goal, 0, &side) == FFNG_STRAIGHT && free_goal[0] == 22.0f && side == 0);

    /* INDEX VAULT's baked shaft: every pair of its baked spots on the chamber's floor (the starts, the ring, the spawns) is walked, going round the shaft where the line is over it
     * (the review's probe: 154 of 3540 straight lines barred), never over a hole */
    for (unsigned i = 0; i < ffas_n; i++) {
        const ff_bsp_arena_t *a = ffas_list[i];
        if (!a->nogo) continue;
        const float *spot[FFAR_STARTS + FF_RING_ITEMS + FFAR_SPAWNS];
        unsigned n = 0, barred = 0, walked = 0;
        for (unsigned k = 0; k < a->start_count; k++) spot[n++] = a->starts[k];
        for (unsigned k = 0; k < a->ring_count; k++) spot[n++] = a->ring[k];
        for (unsigned k = 0; k < a->spawn_count; k++) spot[n++] = a->spawns[k];
        hit = 0;
        for (unsigned p = 0; p < n; p++)
            for (unsigned q = 0; q < n; q++) {
                if (p == q || !ff_nogo_blocks(a->nogo, spot[p], spot[q][0], spot[q][1])) continue;
                barred++;
                walked += (unsigned)walk_round(a->nogo, spot[p], spot[q], 1200, &hit);
            }
        printf("firefight_arena_test: %s: %u of %u barred lines walked round the shaft, %u steps on a hole\n", a->name, walked, barred, hit);
        /* a kill-volume piece (INDEX VAULT): every barred line is walked round the shaft. A keep-out piece (LIFEBOAT BAY, boxes 0, #343: 277 of 282 on the 2026-11-14 bake) has no holes and a strip of cells hard against walls: a free-space walk from a far room to a goal at the strip's edge may hold, so 95 % there, and never a step on a hole */
        CHECK(barred > 0 && hit == 0 && (a->nogo->boxes ? walked == barred : walked * 100u >= barred * 95u));
    }
}

/* OUTPOST M2: the runtime scales ffsp_pick's distances by the piece's spawn minimum (level.c firefight_spawn_spot: ff_bsp_spawn_scale). A spot 6 wu from the only watcher is too near at
 * today's 10 wu (scale 1: the far one wins, tier 0) and allowed for a small room's 5 wu (scale 0.5). */
static void test_spawn_scale(void) {
    const float spots[2][3] = { { 6.0f, 0.0f, 0.0f }, { 0.0f, 12.0f, 0.0f } };
    const ffsp_watcher_t w = { { 0.0f, 0.0f, 0.6f }, { -1.0f, 0.0f }, FFSP_VIEW_WU, 0 };   /* facing away from both */
    unsigned tier;
    int hit6 = 0;
    for (uint32_t c = 0; c < 16; c++) {
        CHECK(ffsp_pick(spots, 2, &w, 1, NULL, 0, NULL, 5u, c, 1.0f, NULL, NULL, &tier) == 1 && tier == 0);
        hit6 |= ffsp_pick(spots, 2, &w, 1, NULL, 0, NULL, 5u, c, 0.5f, NULL, NULL, &tier) == 0;
    }
    CHECK(hit6);
    /* the bake's spawn minimum: every piece's scale is its near_dm / 100, today's 1 for the free-play four */
    for (unsigned i = 0; i < ffas_n; i++) {
        const ff_bsp_arena_t *a = ffas_list[i];
        CHECK(fabsf(ff_bsp_spawn_scale(a) * FFSP_NEAR_WU - (float)a->near_dm / 10.0f) < 1e-4f);
    }
}

int main(void) {
    ffas_init();
    test_table();
    for (unsigned i = 0; i < ffas_n; i++) test_world(ffas_list[i]);
    unsigned walked = 0;
    for (unsigned i = 0; i <= ffas_n; i++) {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        if (i < ffas_n) { w.bsp = ffas_list[i]; w.arena = &ff_arenas[w.bsp->arena]; }
        if (ff_barrier_on(&w)) walked += test_walk(&w);
    }
    test_nogo();
    test_nogo_steer();
    test_spawn_scale();
    /* the plane is unchanged: no bsp, the floor at z 0 and the barrier round the origin */
    ff_world_t w;
    memset(&w, 0, sizeof(w));
    ff_hit_t h;
    const float s[3] = { 0.0f, 0.0f, 1.0f }, e[3] = { 0.0f, 0.0f, -1.0f };
    CHECK(ff_trace(&w, s, e, 0.3f, &h) && fabsf(h.fraction - 0.35f) < 1e-4f);
    CHECK(ff_floor_at(&w, 3.0f, 4.0f) == 0.0f && ff_radius(&w) == FF_RADIUS && ff_barrier_on(&w));
    if (failures) return 1;
    printf("firefight_arena_test: ok, %u arenas, %u barrier steps\n", (unsigned)ffas_n, walked);
    return 0;
}
