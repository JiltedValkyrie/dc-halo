/* outpost_killz.h: the kill floor numbers (OpenCE bipeds.c:841-871 / objects.c:2004-2024), and the REAL chunk-table loop of level.c's BSP loader
 * (tests/test_outpost_killz.py copies bsp_chunk and the loop out of src/level.c into a generated file that #includes this one with CHUNK_CODE). */
#include <stdio.h>
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>   /* CHUNK_CODE is level.c code: SH4ZAM math */
#include "outpost_killz.h"

typedef struct { uint16_t cluster, material; uint32_t first_index, index_count, first_vertex, vertex_count; float lo[3], hi[3]; uint32_t pad; } bsp_chunk;
#ifdef CHUNK_CODE
static uint32_t counts[7];
static bsp_chunk *chunks;
static float cluster_lo[256][3], cluster_hi[256][3];
static uint32_t max_chunk_vertices;
static void load_loop(void) {
    #include CHUNK_CODE   /* generated: the cluster box reset and the chunk loop of the loader */
}
#endif

static float ground_flat(void *user, float x, float y) { (void)user; (void)x; (void)y; return 22.0f; }
static float ground_none(void *user, float x, float y) { (void)user; (void)x; (void)y; return OKZ_NONE; }
static float ground_with_pit(void *user, float x, float y) {
    const struct { float pit[2], pit_r; } *g = user;
    const float dx = x - g->pit[0], dy = y - g->pit[1];
    return dx * dx + dy * dy <= g->pit_r * g->pit_r ? -9.0f : 22.0f;
}

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static bsp_chunk chunk(uint16_t cluster, uint32_t verts, float lo0, float lo1, float lo2, float hi0, float hi1, float hi2) {
    bsp_chunk c = { cluster, 0, 0, 0, 0, verts, { lo0, lo1, lo2 }, { hi0, hi1, hi2 }, 0 };
    return c;
}

int main(void) {
    const float f = okz_floor(-20.0f);
    CHECK(f == -24.0f, "floor = lowest ground -20 minus the 4 wu margin (%g)", f);
    CHECK(okz_below(-24.5f, f) && !okz_below(-24.0f, f) && !okz_below(0.0f, f), "below only under the floor");
    CHECK(!okz_below(-1.0e6f, okz_floor(OKZ_NONE)), "no BSP seen: the floor never kills");
    okz_safe_t s = {{0}, 0}, fb = {{1, 2, 3}, 1};
    float out[3];
    CHECK(!okz_place(&s, NULL, out), "nothing known: no place");
    CHECK(okz_place(&s, &fb, out) && out[2] == 3.0f, "falls back to the player's ground");
    const float p[3] = { 5, 6, 7 };
    okz_note(&s, p, f, 0);
    CHECK(!s.valid, "not grounded: not remembered");
    okz_note(&s, p, f, 1);
    CHECK(s.valid && okz_place(&s, &fb, out) && out[0] == 5.0f && out[2] == 7.0f, "grounded above the floor: remembered");
    const float under[3] = { 9, 9, -30 };
    okz_note(&s, under, f, 1);
    CHECK(s.pos[2] == 7.0f, "a grounded point under the floor is never remembered");

    /* #398: the deep floor, on the 23 contract / free-play circles measured on the real collision (spots = the lowest baked cell, probe = the lowest probed ground under the circle, area = the lowest
     * area cell of the baker's own flood): the floor never kills walkable ground, and ends the pits */
    {
        static const struct { const char *name; float spots, probe, area; int pit; } arenas[] = {
            { "BEACHHEAD", -0.4f, -0.6f, -0.5f, 0 }, { "HIGH GROUND", 21.8f, 2.6f, 21.7f, 0 }, { "ICEFALL", -0.9f, -1.0f, -1.1f, 0 }, { "WHITEOUT", -1.8f, -1.8f, -1.8f, 0 },
            { "MESS HALL", -0.2f, 0.0f, -0.2f, 0 }, { "LIFEBOAT BAY", 1.8f, -3.4f, 1.8f, 0 }, { "CRASH SITE", 57.3f, 55.9f, 57.3f, 0 }, { "THE CLIFFSIDE", 63.7f, -78.9f, 63.7f, 1 },
            { "THE RUBBLE", 64.6f, 64.6f, 64.5f, 0 }, { "GRAV LIFT FIELD", 101.4f, 51.6f, 101.4f, 1 }, { "SHUTTLE BAY", -27.0f, -199.2f, -27.0f, 1 }, { "SECURITY CENTRE", -13.4f, 2.1f, -13.4f, 0 },
            { "BRIDGE CANYON", 20.0f, 16.7f, 20.0f, 0 }, { "CONTROL ROOM APPROACH", 54.7f, 51.7f, 54.6f, 0 }, { "THE SWAMP", 38.4f, 38.1f, 38.4f, 0 }, { "THE FACILITY YARD", 1.0f, 0.9f, 1.0f, 0 },
            { "THE STACKS", 11.4f, 9.9f, 11.4f, 0 }, { "INDEX VAULT", 43.1f, -5.0f, 43.1f, 1 }, { "THE GENERATOR", 32.0f, 32.0f, 32.0f, 0 }, { "SHUTTLE BAY, FLOODED", -82.6f, -254.7f, -82.6f, 1 },
            { "THE CONTROL DECK", -75.1f, -75.5f, -75.3f, 0 }, { "ENGINE ROOM", 1.0f, 2.0f, 1.0f, 0 }, { "THE LAST RUN", 30.5f, 30.9f, 30.5f, 0 },
        };
        for (unsigned i = 0; i < sizeof(arenas) / sizeof(arenas[0]); i++) {
            const float was = okz_floor((arenas[i].probe < arenas[i].spots ? arenas[i].probe : arenas[i].spots));
            const float now = okz_floor_deep(was, arenas[i].spots);
            CHECK(!okz_below(arenas[i].area, now), "%s: an area cell (%g) is under the deep floor (%g)", arenas[i].name, (double)arenas[i].area, (double)now);
            CHECK(now >= was, "%s: the deep floor never goes under the old one", arenas[i].name);
            CHECK(now >= arenas[i].spots - OKZ_DEEP_WU, "%s: never more than %g under the baked cells (%g)", arenas[i].name, (double)OKZ_DEEP_WU, (double)now);
            if (arenas[i].pit) CHECK(now > arenas[i].probe + 20.0f, "%s: the pit floor (%g) is under the kill floor (%g)", arenas[i].name, (double)arenas[i].probe, (double)now);
            else if (arenas[i].spots - arenas[i].probe < 16.0f) CHECK(now == was, "%s: a floor within 16 wu of the cells stays as it was (%g -> %g)", arenas[i].name, (double)was, (double)now);
        }
        CHECK(okz_floor_deep(okz_floor(-82.9f + 4.0f), 63.7f) == 43.7f, "THE CLIFFSIDE: -82.9 -> 43.7");
        CHECK(okz_floor_deep(-5.0f, OKZ_NONE) == -5.0f, "no baked cell: the floor is the old one");
        CHECK(okz_floor_deep(-OKZ_NONE, 10.0f) == -10.0f, "no ground seen at all: the baked cells give a floor");
    }

    /* the arena's lowest ground over a real chunk table layout: the biggest chunk is neither the lowest nor the last */
    bsp_chunk table[5] = {
        chunk(0, 40, 0, 0, 22, 10, 10, 30),        /* on the plateau, inside the circle */
        chunk(0, 900, -5, -5, 20, 15, 15, 35),     /* the biggest, inside, ground 20 */
        chunk(1, 60, 30, 0, -181, 60, 10, 0),      /* a cliff far outside the 22 wu circle: not the arena's ground */
        chunk(1, 30, 18, 18, 18.5f, 21, 21, 19),   /* inside the circle's bounding box but outside the circle (corner at 25.5 wu): ignored */
        chunk(2, 50, 4, 4, 17, 6, 6, 21)           /* the lowest inside: 17 */
    };
    const float low = okz_lowest_circle(table, sizeof(bsp_chunk), offsetof(bsp_chunk, lo), offsetof(bsp_chunk, hi), 5, 0.0f, 0.0f, 22.0f);
    CHECK(low == 17.0f, "lowest ground inside the circle is 17, not the cliff's -181 nor the corner box (%g)", low);
    CHECK(okz_floor(low) == 13.0f, "arena floor 13");
    CHECK(okz_lowest_circle(table, sizeof(bsp_chunk), offsetof(bsp_chunk, lo), offsetof(bsp_chunk, hi), 0, 0, 0, 22) == OKZ_NONE, "no chunks: none");
    CHECK(okz_floor(okz_lowest_circle(table, sizeof(bsp_chunk), offsetof(bsp_chunk, lo), offsetof(bsp_chunk, hi), 5, 500.0f, 500.0f, 22.0f)) < -1.0e29f, "a circle that touches nothing never kills");

    /* the probed ground of a circle: a plateau at 22 with a pit of 3 wu width at z -9, a cliff beyond the ring; the grid of 2 wu finds the pit, ignores the cliff */
    {
        struct { float pit[2], pit_r; } g = { { 6.0f, 6.0f }, 1.6f };
        const float found = okz_probe_circle(0.0f, 0.0f, 22.0f, 2.0f, ground_with_pit, &g);
        CHECK(found == -9.0f, "the probe finds the pit (%g)", found);
        CHECK(okz_floor(found) == -13.0f, "and the floor under it is -13");
        CHECK(okz_probe_circle(0.0f, 0.0f, 22.0f, 2.0f, ground_flat, NULL) == 22.0f, "a flat plateau: 22");
        CHECK(okz_probe_circle(0.0f, 0.0f, 22.0f, 2.0f, ground_none, NULL) == OKZ_NONE, "no ground anywhere: OKZ_NONE (the chunk boxes decide)");
        CHECK(okz_probe_circle(0.0f, 0.0f, 0.0f, 2.0f, ground_flat, NULL) == OKZ_NONE && okz_probe_circle(0.0f, 0.0f, 22.0f, 0.0f, ground_flat, NULL) == OKZ_NONE, "a zero radius or step probes nothing");
        CHECK(okz_probe_circle(100.0f, -40.0f, 5.0f, 1.0f, ground_flat, NULL) == 22.0f, "the circle can be anywhere");
    }
#ifdef CHUNK_CODE
    chunks = table; counts[1] = 3; counts[2] = 5;
    load_loop();
    CHECK(max_chunk_vertices == 900, "the loader's chunk loop keeps the LARGEST vertex count (900), not the last chunk's (%u)", (unsigned)max_chunk_vertices);
    CHECK(cluster_lo[0][2] == 20.0f && cluster_hi[0][2] == 35.0f, "cluster 0 box z %g..%g", cluster_lo[0][2], cluster_hi[0][2]);
    CHECK(cluster_lo[1][2] == -181.0f && cluster_lo[2][2] == 17.0f, "cluster 1 and 2 lows");
    /* the biggest chunk first and last, the lowest in the middle */
    bsp_chunk t2[3] = { chunk(0, 700, 0, 0, 1, 1, 1, 2), chunk(0, 10, 0, 0, -9, 1, 1, 0), chunk(0, 20, 0, 0, 2, 1, 1, 3) };
    max_chunk_vertices = 0; chunks = t2; counts[1] = 1; counts[2] = 3;
    load_loop();
    CHECK(max_chunk_vertices == 700, "largest first: 700 (%u)", (unsigned)max_chunk_vertices);
#endif
    printf("%d failures\n", failures);
    return failures != 0;
}
