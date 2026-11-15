/* Host test for #284 (her b40 boot 2026-11-13: leaving the Warthog puts the Chief inside it, not seated, stuck in the hull's middle): level.c's own exit spot
 * (vehicle_exit_sphere_touches, vehicle_exit_fit, vehicle_exit_spot_of, pasted from src/level.c by tests/test_vehcoll.py) on a map's real hulls (vehcoll.pak / vehfeat.pak)
 * and seat markers, every solid type parked on a flat floor (collision.c's analytic world: the floor is the extra hook, far above a real structure .dcc / .dcm that the
 * mover needs), open on every side.
 *
 *   exit_spot_test <vehicles.bin> <vehcoll.pak> <vehfeat.pak> <bsp.dcc> <bsp.dcm> <markers.txt>
 *
 * Checked per seat with a marker: the spot's feet and head sphere centres are outside the hull, no hull part over the feet (a spot under the hull), and the mover
 * (bipmove_move_pill, the player's) finds the pill in no part there and walks it off the spot in at least 8 of 16 headings. Prints "SPOT type seat label x y z"
 * (world; the vehicle sits at x y 0 facing +x, z over the floor). vehicle.c is included, not linked. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "../src/vehcoll.h"
#include "../src/collision.h"
#include "../src/bipmove.h"

#define VEHICLE_TYPES_MAX 12   /* level.c's palette limit */
#define FLOOR_Z 3000.0f        /* above every structure: the hull is the mover's only feature source */
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int failures, checks;
static vehicle_defs_t vehicle_defs;
static vehicles_t vehicles;
static vehcoll_t vehicle_coll;
static bipmove_bsp_t structure;
static vehicle_marker_t vehicle_seat_marker[VEHICLE_TYPES_MAX][VEHICLE_MAX_SEATS];
typedef struct { float seat[3]; int vi; int relaxed; float centre[3]; } vehicle_exit_ctx_t;   /* level.c's */

static int no_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) { (void)ctx; (void)a; (void)b; (void)radius; (void)out; return 0; }
static const vehicle_world_t world = { no_trace, NULL };

static int gather(void *user, const float center[3], float radius, int ignore, bipmove_object_t *out, int cap) {
    (void)user;
    return vehcoll_gather(&vehicle_coll, &vehicles, &vehicle_defs, center, radius, ignore, out, 0, cap);
}

/* the level: a floor plane through FLOOR_Z at x y 0, rising floor_slope wu per wu of y (0: flat), nothing else (as the campaign's coll_trace, it knows no vehicle) */
static float floor_slope;
static float floor_height(const float p[3]) {   /* signed distance of p over the floor plane */
    return (p[2] - FLOOR_Z - floor_slope * p[1]) / sqrtf(1.0f + floor_slope * floor_slope);
}
/* #377: an optional pit around the vehicle: a solid wall ring WALL_T thick, the inside |x| < pit[0], |y| < pit[1] (0 0: none), full height; past it the floor goes on
 * (the map's other side) */
#define WALL_T 0.3f
static float pit[2];
static int in_wall(const float p[3]) {
    if (pit[0] <= 0.0f) return 0;
    const float x = fabsf(p[0]), y = fabsf(p[1]);
    return x <= pit[0] + WALL_T && y <= pit[1] + WALL_T && !(x < pit[0] && y < pit[1]);
}
/* entering a face whose outward distance goes da -> db; the hit counts when the crossing's other horizontal coordinate (axis o) is within the face (|.| <= reach) */
static void hit_plane(float da, float db, float radius, const float n[3], const float a[3], const float b[3], int o, float reach, float *best, float bn[3]) {
    if (da < radius || db >= radius) return;
    const float f = (da - radius) / (da - db);
    if (o >= 0 && fabsf(a[o] + (b[o] - a[o]) * f) > reach + radius) return;
    if (f < *best) { *best = f; bn[0] = n[0]; bn[1] = n[1]; bn[2] = n[2]; }
}
static int floor_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    if (in_wall(a)) return 0;   /* a start in solid misses, as a BSP trace */
    const float k = 1.0f / sqrtf(1.0f + floor_slope * floor_slope);
    float best = 2.0f, bn[3] = { 0, 0, 1 };
    hit_plane(floor_height(a), floor_height(b), radius, (const float[3]){ 0.0f, -floor_slope * k, k }, a, b, -1, 0.0f, &best, bn);
    if (pit[0] > 0.0f)
        for (int ax = 0; ax < 2; ax++)
            for (int side = -1; side <= 1; side += 2) {   /* each wall's inner face (from inside the pit) and outer face (from the map's other side) */
                const float sg = (float)side, inner = sg * pit[ax], outer = sg * (pit[ax] + WALL_T);
                float ni[3] = { 0, 0, 0 }, no[3] = { 0, 0, 0 };
                ni[ax] = -sg; no[ax] = sg;
                hit_plane((inner - a[ax]) * sg, (inner - b[ax]) * sg, radius, ni, a, b, 1 - ax, pit[1 - ax] + WALL_T, &best, bn);
                hit_plane((a[ax] - outer) * sg, (b[ax] - outer) * sg, radius, no, a, b, 1 - ax, pit[1 - ax] + WALL_T, &best, bn);
            }
    if (best > 1.0f) return 0;
    t->fraction = best;
    t->normal[0] = bn[0]; t->normal[1] = bn[1]; t->normal[2] = bn[2];
    t->push[0] = t->push[1] = 0.0f;
    t->material = COLL_MATERIAL_NONE;
    return 1;
}
/* level.c's cluster of a point: none under the floor or in a wall (OpenCE scenario_leaf_index_from_point is NONE in solid) */
static int cluster_at(const float p[3]) { return floor_height(p) >= -0.001f && !in_wall(p) ? 0 : -1; }

#include "exit_spot_level.inc"   /* level.c vehicle_hull_solid, vehicle_hull_inside, vehicle_hull_pill, vehicle_exit_sphere_touches, vehicle_exit_fit, vehicle_exit_spot_of */

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc((size_t)n + 1);
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); p = NULL; }
    fclose(f);
    *size = (size_t)n;
    return p;
}

static int placement_of(unsigned type) {
    for (unsigned k = 0; k < vehicle_defs.placement_count; k++) if (vehicle_defs.placements[k].type == type) return (int)k;
    return -1;
}

static void test_type(unsigned type) {
    memset(&vehicles, 0, sizeof(vehicles));
    vehicles_init(&vehicles);
    const float *b = vehicle_coll.box[type];
    float at[3] = { 0.0f, 0.0f, FLOOR_Z };
    const int vi = vehicle_create(&vehicles, &vehicle_defs, &world, placement_of(type), at, (const float[3]){ 0, 0, 0 }, 0);
    CHECK(vi >= 0, "type %u: cannot create", type);
    if (vi < 0) return;
    vehicle_t *v = &vehicles.v[vi];
    v->forward[0] = 1; v->forward[1] = 0; v->forward[2] = 0;
    v->up[0] = 0; v->up[1] = 0; v->up[2] = 1;
    memset(v->vel, 0, 12);
    v->at_rest = 1;
    float lo[3], hi[3];
    memcpy(v->com, at, 12);
    vehicle_model_to_world(&vehicle_defs, v, (const float[3]){ b[0], b[1], b[2] }, lo);
    at[2] += FLOOR_Z - lo[2];   /* parked: the hull's lowest point on the floor */
    memcpy(v->com, at, 12);
    vehicle_model_to_world(&vehicle_defs, v, (const float[3]){ b[0], b[1], b[2] }, lo);
    vehicle_model_to_world(&vehicle_defs, v, (const float[3]){ b[3], b[4], b[5] }, hi);
    printf("TYPE %u box x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f\n", type, lo[0], hi[0], lo[1], hi[1], lo[2] - FLOOR_Z, hi[2] - FLOOR_Z);
    const uint64_t skip = ~(1ull << vi);
    for (unsigned s = 0; s < vehicle_defs.types[type].seat_count && s < VEHICLE_MAX_SEATS; s++) {
        if (!vehicle_seat_marker[type][s].ok) continue;
        float feet[3];
        vehicle_exit_spot_of(vi, (int)s, NULL, feet);
        const char *label = vehicle_defs.seats[vehicle_defs.types[type].first_seat + s].label;
        printf("SPOT type %u seat %u %s %.3f %.3f %.3f\n", type, s, label, feet[0], feet[1], feet[2] - FLOOR_Z);
        const float head[3] = { feet[0], feet[1], feet[2] + COLL_HEAD };
        CHECK(!vehicle_hull_inside(vi, feet) && !vehicle_hull_inside(vi, head), "type %u seat %u (%s): the exit spot is inside the hull", type, s, label);
        coll_trace_t t;
        const float up[3] = { feet[0], feet[1], feet[2] + 2.0f };
        const int roof = vehcoll_trace(&vehicle_coll, &vehicles, &vehicle_defs, feet, up, 0.05f, -1, skip, &t) && t.fraction < 1.0f;
        CHECK(!roof, "type %u seat %u (%s): the exit spot is under the hull (a part %.2f wu over the feet)", type, s, label, roof ? t.fraction * 2.0f : 0.0f);
        /* the mover: the pill at the spot is in no part, and walks off it (0.9 wu) in at least 8 of 16 headings */
        bipmove_hit_t deep;
        const int in = bipmove_test_point(&structure, feet, COLL_HEAD, COLL_RADIUS, 0.0f, &deep) && deep.t > 0.02f;
        int free_ways = 0;
        for (int a = 0; a < 16; a++) {
            const float dir[3] = { cosf((float)a * 0.39269908f), sinf((float)a * 0.39269908f), 0.0f };
            float pos[3];
            memcpy(pos, feet, 12);
            for (int k = 0; k < 6; k++) {
                float vel[3] = { dir[0] * 0.15f, dir[1] * 0.15f, 0.0f }, np[3], nv[3];
                bipmove_hit_t hits[BIPMOVE_MAX_HITS];
                bipmove_move_pill(&structure, pos, vel, COLL_HEAD, COLL_RADIUS, BIPMOVE_MAX_HITS, np, nv, hits);
                memcpy(pos, np, 12);
            }
            const float dx = pos[0] - feet[0], dy = pos[1] - feet[1];
            free_ways += dx * dx + dy * dy > 0.6f * 0.6f;
        }
        printf("  pill in a part %d (%.3f), walks off %d/16\n", in, in ? deep.t : 0.0f, free_ways);
        CHECK(!in, "type %u seat %u (%s): the pill at the exit spot is in the hull (%.3f wu)", type, s, label, deep.t);
        CHECK(free_ways >= 8, "type %u seat %u (%s): the body walks off the exit spot only %d of 16 ways", type, s, label, free_ways);
    }
    /* every spot vehicle_exit_fit accepts (the hint of the exit clip lands anywhere beside the seat) is free to the mover: a 0.1 wu grid over the hull box + 1 wu */
    vehicle_exit_ctx_t ctx = { { 0, 0, 0 }, vi, 0, { 0, 0, 0 } };
    vehicle_model_to_world(&vehicle_defs, v, vehicle_seat_marker[type][0].ok ? vehicle_seat_marker[type][0].pos : (const float[3]){ 0, 0, 0 }, ctx.seat);
    vehicle_bounding_centre(&vehicle_defs, v, ctx.centre);
    int accepted = 0, bad = 0;
    for (float x = lo[0] - 1.0f; x <= hi[0] + 1.0f; x += 0.1f) for (float y = lo[1] - 1.0f; y <= hi[1] + 1.0f; y += 0.1f) {
        const float p[3] = { x, y, ctx.seat[2] };
        float feet[3];
        ctx.relaxed = 2;
        if (!vehicle_exit_fit(&ctx, p, feet)) continue;
        accepted++;
        bipmove_hit_t deep;
        if (bipmove_test_point(&structure, feet, COLL_HEAD, COLL_RADIUS, 0.0f, &deep) && deep.t > 0.02f) {
            if (bad++ < 12) printf("  ACCEPTED IN HULL type %u at %.2f %.2f %.2f (%.3f wu)\n", type, feet[0], feet[1], feet[2] - FLOOR_Z, deep.t);
        }
    }
    printf("  scan type %u: %d spots accepted, %d of them in the hull\n", type, accepted, bad);
    CHECK(bad == 0, "type %u: vehicle_exit_fit accepts %d spots where the pill is in the hull", type, bad);
}

/* #377 (her d40 screenshot 25: the Warthog flipped and the exit put her through the map): the type on its back on a 25 deg slope, its top on the floor. Every seat's
 * spot is over the floor, in a cluster, with a clear line to the bounding centre (OpenCE units/bipeds.c:1249-1291 biped_fix_position). */
static void test_flipped(unsigned type) {
    floor_slope = tanf(25.0f * 0.017453293f);
    memset(&vehicles, 0, sizeof(vehicles));
    vehicles_init(&vehicles);
    const float *b = vehicle_coll.box[type];
    float at[3] = { 0.0f, 0.0f, FLOOR_Z + 3.0f };
    const int vi = vehicle_create(&vehicles, &vehicle_defs, &world, placement_of(type), at, (const float[3]){ 0, 0, 0 }, 0);
    CHECK(vi >= 0, "type %u: cannot create (flipped)", type);
    if (vi < 0) { floor_slope = 0.0f; return; }
    vehicle_t *v = &vehicles.v[vi];
    const float k = 1.0f / sqrtf(1.0f + floor_slope * floor_slope);
    v->forward[0] = 1; v->forward[1] = 0; v->forward[2] = 0;
    v->up[0] = 0; v->up[1] = floor_slope * k; v->up[2] = -k;   /* on its back: up is the floor's normal, reversed */
    memset(v->vel, 0, 12);
    v->at_rest = 1;
    memcpy(v->com, at, 12);
    float low = 1e9f;
    for (int c = 0; c < 8; c++) {
        float w[3];
        vehicle_model_to_world(&vehicle_defs, v, (const float[3]){ b[(c & 1) ? 3 : 0], b[(c & 2) ? 4 : 1], b[(c & 4) ? 5 : 2] }, w);
        if (floor_height(w) < low) low = floor_height(w);
    }
    v->com[2] -= low / k;   /* lowered until the hull's lowest corner touches the floor */
    float centre[3];
    vehicle_bounding_centre(&vehicle_defs, v, centre);
    for (unsigned s = 0; s < vehicle_defs.types[type].seat_count && s < VEHICLE_MAX_SEATS; s++) {
        if (!vehicle_seat_marker[type][s].ok) continue;
        float feet[3], seat[3];
        vehicle_model_to_world(&vehicle_defs, v, vehicle_seat_marker[type][s].pos, seat);
        vehicle_exit_spot_of(vi, (int)s, NULL, feet);
        const char *label = vehicle_defs.seats[vehicle_defs.types[type].first_seat + s].label;
        printf("FLIP type %u seat %u %s seat %+.2f over the floor, spot %.3f %.3f %.3f (%+.3f over the floor)\n", type, s, label, floor_height(seat), feet[0], feet[1], feet[2] - FLOOR_Z,
               floor_height(feet));
        CHECK(floor_height(feet) >= COLL_RADIUS - 0.02f, "type %u seat %u (%s) flipped: the exit spot is under the floor (%+.3f)", type, s, label, floor_height(feet));
        const float head[3] = { feet[0], feet[1], feet[2] + COLL_HEAD };
        CHECK(cluster_at(feet) >= 0 && cluster_at(head) >= 0, "type %u seat %u (%s) flipped: the exit spot is in no cluster", type, s, label);
        coll_trace_t t;
        CHECK(!(coll_trace(centre, feet, 0.0f, &t) && t.fraction < 1.0f), "type %u seat %u (%s) flipped: the floor is between the spot and the vehicle", type, s, label);
    }
    floor_slope = 0.0f;
}

/* #377: the type on its back on a flat floor in a pit whose walls are 0.1 wu off its hull on every side (no room to stand beside it: a flipped Warthog wedged in
 * the d40 tunnel). No exit spot fits, so the body must stay on this side of the walls (in the pit, in a cluster, over the floor). Before #377 the third resort's
 * ring took a spot past the wall (no line test there) or its unchecked last spot: through the map. */
static void test_pit(unsigned type) {
    memset(&vehicles, 0, sizeof(vehicles));
    vehicles_init(&vehicles);
    const float *b = vehicle_coll.box[type];
    float at[3] = { 0.0f, 0.0f, FLOOR_Z + 3.0f };
    const int vi = vehicle_create(&vehicles, &vehicle_defs, &world, placement_of(type), at, (const float[3]){ 0, 0, 0 }, 0);
    CHECK(vi >= 0, "type %u: cannot create (pit)", type);
    if (vi < 0) return;
    vehicle_t *v = &vehicles.v[vi];
    v->forward[0] = 1; v->forward[1] = 0; v->forward[2] = 0;
    v->up[0] = 0; v->up[1] = 0; v->up[2] = -1;
    memset(v->vel, 0, 12);
    v->at_rest = 1;
    memcpy(v->com, at, 12);
    float low = 1e9f, side[2] = { 0.0f, 0.0f };
    for (int c = 0; c < 8; c++) {
        float w[3];
        vehicle_model_to_world(&vehicle_defs, v, (const float[3]){ b[(c & 1) ? 3 : 0], b[(c & 2) ? 4 : 1], b[(c & 4) ? 5 : 2] }, w);
        if (w[2] < low) low = w[2];
        for (int k = 0; k < 2; k++) if (fabsf(w[k]) > side[k]) side[k] = fabsf(w[k]);
    }
    v->com[2] -= low - FLOOR_Z;
    pit[0] = side[0] + 0.1f; pit[1] = side[1] + 0.1f;
    float centre[3];
    vehicle_bounding_centre(&vehicle_defs, v, centre);
    for (unsigned s = 0; s < vehicle_defs.types[type].seat_count && s < VEHICLE_MAX_SEATS; s++) {
        if (!vehicle_seat_marker[type][s].ok) continue;
        float feet[3];
        vehicle_exit_spot_of(vi, (int)s, NULL, feet);
        const char *label = vehicle_defs.seats[vehicle_defs.types[type].first_seat + s].label;
        printf("PIT type %u seat %u %s walls at x +-%.2f y +-%.2f, spot %.3f %.3f %.3f\n", type, s, label, pit[0], pit[1], feet[0], feet[1], feet[2] - FLOOR_Z);
        CHECK(fabsf(feet[0]) < pit[0] && fabsf(feet[1]) < pit[1], "type %u seat %u (%s) flipped in a pit: the exit spot is past the wall (%.2f %.2f)", type, s, label, feet[0], feet[1]);
        const float head[3] = { feet[0], feet[1], feet[2] + COLL_HEAD };
        CHECK(cluster_at(feet) >= 0 && cluster_at(head) >= 0, "type %u seat %u (%s) flipped in a pit: the exit spot is in no cluster", type, s, label);
        CHECK(floor_height(feet) >= COLL_RADIUS - 0.02f, "type %u seat %u (%s) flipped in a pit: the exit spot is under the floor", type, s, label);
    }
    pit[0] = pit[1] = 0.0f;
}

int main(int argc, char **argv) {
    if (argc < 7) { printf("usage: exit_spot_test <vehicles.bin> <vehcoll.pak> <vehfeat.pak> <bsp.dcc> <bsp.dcm> <markers.txt>\n"); return 2; }
    size_t vsize, psize, fsize;
    void *vblob = slurp(argv[1], &vsize);
    if (!vblob || vehicles_load(&vehicle_defs, vblob, vsize) != VEHICLE_LOAD_OK) { printf("cannot load %s\n", argv[1]); return 2; }
    uint8_t *pak = slurp(argv[2], &psize), *feat = slurp(argv[3], &fsize);
    if (vehcoll_init(&vehicle_coll, pak, psize, feat, fsize, vehicle_defs.type_count)) { printf("cannot load %s / %s\n", argv[2], argv[3]); return 2; }
    if (bipmove_load_files(&structure, argv[4], argv[5])) { printf("cannot load %s / %s\n", argv[4], argv[5]); return 2; }
    bipmove_set_objects(gather, NULL);
    FILE *mf = fopen(argv[6], "r");
    if (!mf) { printf("cannot read %s\n", argv[6]); return 2; }
    char word[16];
    while (fscanf(mf, "%15s", word) == 1) {
        unsigned t, s;
        if (!strcmp(word, "jeep") && fscanf(mf, "%u", &t) == 1) continue;
        if (!strcmp(word, "seat") && fscanf(mf, "%u %u", &t, &s) == 2 && t < VEHICLE_TYPES_MAX && s < VEHICLE_MAX_SEATS) {
            vehicle_marker_t *m = &vehicle_seat_marker[t][s];
            m->ok = 1;
            for (int k = 0; k < 3; k++) if (fscanf(mf, "%f", &m->pos[k]) != 1) m->ok = 0;
            for (int k = 0; k < 9; k++) if (fscanf(mf, "%f", &m->r[k]) != 1) m->ok = 0;
        }
    }
    fclose(mf);
    vehicle_defs.seat_markers = &vehicle_seat_marker[0][0];
    coll_set_extra(floor_trace);
    coll_set_analytic(1);
    int solid = 0;
    for (unsigned t = 0; t < vehicle_defs.type_count && t < VEHICLE_TYPES_MAX; t++) {
        if (placement_of(t) < 0 || !vehicle_hull_solid(t)) continue;
        solid++;
        test_type(t);
        test_flipped(t);
        test_pit(t);
    }
    CHECK(solid > 0, "no solid type on this map");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
