/* Host test for VEHICLES B piece 1 (docs/archive/feature/VEHICLES.md "Ship collision"): the ships' coll models as feature sources of the biped mover (src/vehcoll.c vehcoll_gather
 * through bipmove.c's object pass), on the real files of one map: vehicles.bin, vehcoll.pak + vehfeat.pak, a structure .dcc / .dcm (only so the mover has a structure:
 * every ship is posed far above it, where no structure feature is near), the seat markers (one line per seat, written by tests/test_vehcoll.py from models.pak) and,
 * optionally, objcoll.pak + objfeat.pak (the part count of a query with the placed scenery).
 *
 *   vehcoll_test <vehicles.bin> <vehcoll.pak> <vehfeat.pak> <bsp.dcc> <bsp.dcm> <markers.txt> [objcoll.pak objfeat.pak]
 *
 * markers.txt: "seat <type> <seat> <px> <py> <pz> <r0..r8>" per seat marker in the model frame (vehicle_marker_t), "jeep <type>" per Warthog-class type.
 * Checked per solid type (a vehicle row with parts): a player pill (radius 0.2, COLL_HEAD 0.3) walked at the hull from 16 headings at two heights and from below stops
 * outside it (it would pass with the hulls off), never ends inside a part (bipmove_test_point), and walks through when the ship is not collideable, carried as cargo, or the
 * ignored object; every enterable seat's entry point (vehicle_seat_points: the Chief's enter offset) is outside the hull. A type with no parts (the Warthog in this piece)
 * blocks nothing. Prints "KEY value" lines for the budget report (parts, the largest gather). vehicle.c is included, not linked. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "../src/vehcoll.h"
#include "../src/objcoll.h"

#define VEHICLE_TYPES_MAX 12   /* level.c's palette limit */

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc(*size + 64);
    uint8_t *a = (uint8_t *)(((uintptr_t)p + 31) & ~(uintptr_t)31);
    if (!p || fread(a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return a;
}
static uint8_t *slurp_owned(const char *path, size_t *size) {   /* malloc'd as is (vehcoll_init takes it over and frees it) */
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc(*size);
    if (!p || fread(p, 1, *size, f) != *size) { free(p); fclose(f); return NULL; }
    fclose(f);
    return p;
}

static vehicle_defs_t defs;
static vehicles_t vs;
static vehcoll_t vc;
static bipmove_bsp_t structure;
static int with_objects, use_objcoll, max_gather, gathers;
static vehicle_marker_t markers[VEHICLE_TYPES_MAX][VEHICLE_MAX_SEATS];
static int jeep[VEHICLE_TYPES_MAX];

static int no_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) { (void)ctx; (void)a; (void)b; (void)radius; (void)out; return 0; }
static const vehicle_world_t world = { no_trace, NULL };

static int gather(void *user, const float center[3], float radius, int ignore, bipmove_object_t *out, int cap) {
    (void)user;
    int n = use_objcoll ? objcoll_gather(NULL, center, radius, ignore, out, cap) : 0;
    if (with_objects) n = vehcoll_gather(&vc, &vs, &defs, center, radius, ignore, out, n, cap);
    gathers++;
    if (n > max_gather) max_gather = n;
    return n;
}

#define PILL_R 0.2f
#define PILL_H 0.3f
#define STEP 0.15f

/* The pill base walked by `dir` * STEP a tick for `ticks` ticks (collision_move_pill per tick, as biped_update_physics does without gravity). */
static void walk(float pos[3], const float dir[3], int ticks, int ignore) {
    bipmove_set_ignore_object(ignore);
    for (int t = 0; t < ticks; t++) {
        float vel[3] = { dir[0] * STEP, dir[1] * STEP, dir[2] * STEP }, np[3], nv[3];
        bipmove_hit_t hits[BIPMOVE_MAX_HITS];
        bipmove_move_pill(&structure, pos, vel, PILL_H, PILL_R, BIPMOVE_MAX_HITS, np, nv, hits);
        memcpy(pos, np, 12);
    }
    bipmove_set_ignore_object(-1);
}
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }

static int placement_of(unsigned type) {
    for (unsigned k = 0; k < defs.placement_count; k++) if (defs.placements[k].type == type) return (int)k;
    return -1;
}
/* a vehicle of `type` posed at `pos` facing +x (no physics: the test sets the pose) */
static int make(unsigned type, const float pos[3]) {
    const int pl = placement_of(type);
    if (pl < 0) return -1;
    const int vi = vehicle_create(&vs, &defs, &world, pl, pos, (const float[3]){ 0, 0, 0 }, 0);
    if (vi < 0) return -1;
    vehicle_t *v = &vs.v[vi];
    memcpy(v->com, pos, 12);
    v->forward[0] = 1; v->forward[1] = 0; v->forward[2] = 0;
    v->up[0] = 0; v->up[1] = 0; v->up[2] = 1;
    memset(v->vel, 0, 12);
    v->at_rest = 1;
    return vi;
}

/* level.c vehicle_exit_fit's hull rule alone (no floor up here): the feet and head spheres' centres outside the vehicle's hull */
typedef struct { int vi; } exit_ctx_t;
static int exit_fit(void *ctx, const float p[3], float feet[3]) {
    const exit_ctx_t *c = ctx;
    const float head[3] = { p[0], p[1], p[2] + COLL_HEAD };
    if (vehcoll_point_inside(&vc, &vs, &defs, c->vi, p) || vehcoll_point_inside(&vc, &vs, &defs, c->vi, head)) return 0;
    memcpy(feet, p, 12);
    return 1;
}

/* The approach of one heading: start outside the bounding sphere, walk at the bounding centre. Returns 1 when the hull stopped the pill short of where it gets
 * without hulls; `inside` gets 1 when the pill ended inside a part. */
static int approach(int vi, const float bc[3], float reach, float angle, float dz, int vertical, int ignore, int *inside) {
    float dir[3], start[3], free_end[3], end[3];
    if (vertical) { dir[0] = 0; dir[1] = 0; dir[2] = 1; start[0] = bc[0]; start[1] = bc[1]; start[2] = bc[2] - reach; }
    else { dir[0] = cosf(angle); dir[1] = sinf(angle); dir[2] = 0; for (int k = 0; k < 3; k++) start[k] = bc[k] - dir[k] * reach; start[2] += dz; }
    const int ticks = (int)(reach / STEP);
    memcpy(free_end, start, 12); memcpy(end, start, 12);
    with_objects = 0; walk(free_end, dir, ticks, ignore);
    with_objects = 1; walk(end, dir, ticks, ignore);
    bipmove_hit_t deep;
    *inside = bipmove_test_point(&structure, end, PILL_H, PILL_R, 0.0f, &deep) && deep.t > 0.05f;
    (void)vi;
    return dist3(start, end) < dist3(start, free_end) - 0.25f;
}

static void test_type(unsigned type, const float at[3]) {
    memset(&vs, 0, sizeof(vs));
    vehicles_init(&vs);
    const int vi = make(type, at);
    CHECK(vi >= 0, "type %u: cannot create", type);
    if (vi < 0) return;
    const vehicle_t *v = &vs.v[vi];
    const int solid = vc.types[type].part_count > 0;
    /* aim at the middle of the hull box (a type with no parts: its bounding sphere) */
    float bc[3], reach;
    if (solid) {
        const float *b = vc.box[type], mid[3] = { 0.5f * (b[0] + b[3]), 0.5f * (b[1] + b[4]), 0.5f * (b[2] + b[5]) };
        vehicle_model_to_world(&defs, v, mid, bc);
        reach = vc.reach[type] + 2.0f;
    } else {
        vehicle_bounding_centre(&defs, v, bc);
        reach = defs.types[type].bounding_radius + 2.0f;
    }
    const float low = solid ? -0.25f * (vc.box[type][5] - vc.box[type][2]) : 0.0f;   /* the second ring a quarter of the hull's height lower */
    int blocked = 0, inside = 0, runs = 0;
    for (int h = 0; h < 2; h++) for (int a = 0; a < 16; a++) {
        int in;
        blocked += approach(vi, bc, reach, (float)a * (6.2831853f / 16.0f), h ? low : 0.0f, 0, -1, &in);
        inside += in; runs++;
    }
    int below = 0;   /* pills rising under a 3 x 3 grid over the hull box (the c_dropship is open between its bays: not every line meets the belly) */
    for (int gx = -1; gx <= 1; gx++) for (int gy = -1; gy <= 1; gy++) {
        float at_xy[3];
        if (solid) {
            const float *b = vc.box[type], m[3] = { 0.5f * (b[0] + b[3]) + gx * 0.3f * (b[3] - b[0]), 0.5f * (b[1] + b[4]) + gy * 0.3f * (b[4] - b[1]), 0.5f * (b[2] + b[5]) };
            vehicle_model_to_world(&defs, v, m, at_xy);
        } else memcpy(at_xy, bc, 12);
        int in_v;
        below += approach(vi, at_xy, reach, 0.0f, 0.0f, 1, -1, &in_v);
        inside += in_v;
    }
    printf("TYPE %u parts %u blocked %d/%d below %d/9 inside %d\n", type, vc.types[type].part_count, blocked, runs, below, inside);
    if (solid) {
        CHECK(blocked >= runs / 2, "type %u: only %d of %d approaches stopped by the hull", type, blocked, runs);
        CHECK(below >= 1, "type %u: none of 9 pills rising under the hull is stopped", type);   /* the coll BSPs are one-sided shells (the Pelican stops 2 of 9): OpenCE's data */
        CHECK(inside == 0, "type %u: %d approaches end inside a hull part", type, inside);
        /* the exemptions: the ignored object, not collideable (object_set_collideable false), carried as cargo */
        int any = 0, in;
        for (int a = 0; a < 16; a++) any += approach(vi, bc, reach, (float)a * (6.2831853f / 16.0f), 0.0f, 0, VEHCOLL_IGNORE_BASE + vi, &in);
        CHECK(any == 0, "type %u: the ignored vehicle still stops %d approaches", type, any);
        vehicle_set_collideable(&vs, vi, 0);
        any = 0;
        for (int a = 0; a < 16; a++) any += approach(vi, bc, reach, (float)a * (6.2831853f / 16.0f), 0.0f, 0, -1, &in);
        CHECK(any == 0, "type %u: a non-collideable vehicle still stops %d approaches", type, any);
        vehicle_set_collideable(&vs, vi, 1);
        vs.v[vi].parent = (uint8_t)(vi + 2);   /* any non-zero parent: an attached object has no cluster */
        any = 0;
        for (int a = 0; a < 16; a++) any += approach(vi, bc, reach, (float)a * (6.2831853f / 16.0f), 0.0f, 0, -1, &in);
        CHECK(any == 0, "type %u: cargo still stops %d approaches", type, any);
        vs.v[vi].parent = 0;
        /* every seat's exit spot (vehicle_exit_position with the hull rule, the player's and the actors'): somewhere outside the hull, never the seat itself */
        {
            const dcvh_type_t *tt = &defs.types[type];
            exit_ctx_t ec = { vi };
            const vehicle_body_t body = { exit_fit, &ec, COLL_RADIUS, 1 };
            int seats = 0, outside = 0;
            for (unsigned s = 0; s < tt->seat_count && s < VEHICLE_MAX_SEATS; s++) {
                if (!markers[type][s].ok) continue;
                float spot[3], seat_w[3];
                seats++;
                vehicle_model_to_world(&defs, v, markers[type][s].pos, seat_w);
                if (vehicle_exit_position(&defs, v, (int)s, &markers[type][s], NULL, &body, spot) && dist3(spot, seat_w) > 0.01f) outside++;
                else printf("EXIT type %u seat %u (%s): no spot outside the hull\n", type, s, defs.seats[tt->first_seat + s].label);
            }
            printf("EXITS type %u %d/%d\n", type, outside, seats);
            CHECK(outside == seats, "type %u: %d of %d seats have no exit spot outside the hull", type, seats - outside, seats);
            /* the point test agrees with the mover: a point the parts call solid is inside, one far off is not */
            const float far[3] = { bc[0] + reach + 5.0f, bc[1], bc[2] };
            CHECK(!vehcoll_point_inside(&vc, &vs, &defs, vi, far), "type %u: a point 5 wu out is inside", type);
            int agree = 1, solid_points = 0;
            for (float x = -reach; x <= reach; x += 0.5f) for (float z = -2.0f; z <= 2.0f; z += 0.5f) {
                const float q[3] = { bc[0] + x, bc[1], bc[2] + z };
                const int a = bipmove_objects_point_solid(q), b = vehcoll_point_inside(&vc, &vs, &defs, vi, q);
                solid_points += b;
                if (a != b) agree = 0;
            }
            CHECK(agree && solid_points > 0, "type %u: vehcoll_point_inside disagrees with the mover (%d solid points)", type, solid_points);
        }
        /* the player's seats (units.c unit_find_nearby_seat: min(entry, seat) to the unit's bounding sphere centre below VEHICLE_ENTER_DISTANCE): a pill walked from 4 wu out
         * at the entry point, level with it, still gets that close with the hull solid */
        const dcvh_type_t *t = &defs.types[type];
        for (unsigned s = 0; s < t->seat_count && s < VEHICLE_MAX_SEATS; s++) {
            const dcvh_seat_t *seat = &defs.seats[t->first_seat + s];
            if (!markers[type][s].ok || (seat->flags & DCVH_SEAT_NOT_ENTERABLE)) continue;
            float entry[3], seat_pos[3];
            if (!vehicle_seat_points(&defs, v, (int)s, &markers[type][s], entry, seat_pos)) continue;
            float out[3] = { entry[0] - bc[0], entry[1] - bc[1], 0.0f };
            const float l = sqrtf(out[0] * out[0] + out[1] * out[1]);
            if (l > 1e-4f) { out[0] /= l; out[1] /= l; } else out[0] = 1.0f;
            float pos[3] = { entry[0] + out[0] * 4.0f, entry[1] + out[1] * 4.0f, entry[2] - 0.5f * PILL_H }, dir[3] = { -out[0], -out[1], 0.0f };
            walk(pos, dir, (int)(4.0f / STEP), -1);
            const float centre[3] = { pos[0], pos[1], pos[2] + 0.5f * PILL_H };
            const float d = fminf(dist3(centre, entry), dist3(centre, seat_pos));
            printf("ENTRY type %u seat %u %s reach %.3f\n", type, s, seat->label, d);
            CHECK(d < VEHICLE_ENTER_DISTANCE, "type %u seat %u (%s): the walk ends %.2f wu from the seat", type, s, seat->label, d);
        }
    } else {
        CHECK(blocked == 0 && !below, "type %u: a type with no parts blocks %d approaches", type, blocked);
    }
}

/* physics_compute_unit_collisions (physics.c:1298, new physics only): a moving Banshee pushes and hurts a pill it meets (vehicle_runover); a Pelican or c_dropship
 * (physics_update_old, no unit pass) never does, at any speed; a Banshee at rest or carried does not either. */
static void test_runover(void) {
    for (unsigned type = 0; type < defs.type_count; type++) {
        const dcvh_type_t *t = &defs.types[type];
        if (placement_of(type) < 0 || !vc.types[type].part_count) continue;
        memset(&vs, 0, sizeof(vs));
        vehicles_init(&vs);
        const float at[3] = { 0.0f, 0.0f, 3000.0f };
        const int vi = make(type, at);
        if (vi < 0) continue;
        vehicle_t *v = &vs.v[vi];
        v->at_rest = 0;
        v->vel[0] = 0.5f;   /* 15 wu/s along +x */
        float bc[3];
        vehicle_bounding_centre(&defs, v, bc);
        int hits = 0, damaging = 0;
        for (unsigned k = 0; k < t->sphere_count; k++) {   /* a pill standing on every hull sphere's centre */
            float c[3];
            vehicle_model_to_world(&defs, v, defs.spheres[t->first_sphere + k].pos, c);
            vehicle_runover_t r;
            const float zero[3] = { 0, 0, 0 };
            if (vehicle_runover(&vs, &defs, vi, c, PILL_H, PILL_R, zero, &r)) { hits++; damaging += r.damage; }
        }
        const int fighter = vehicle_runs_over(t);   /* the flying Banshee, and since piece 2 the simulated Warthog */
        printf("RUNOVER type %u %s hits %d damaging %d of %u spheres\n", type, fighter ? "fighter" : "plane", hits, damaging, t->sphere_count);
        if (fighter) {
            CHECK(hits == (int)t->sphere_count && damaging == hits, "type %u: a flying Banshee pushes %d / hurts %d of %u pills", type, hits, damaging, t->sphere_count);
            vehicle_runover_t r;
            float c[3];
            vehicle_model_to_world(&defs, v, defs.spheres[t->first_sphere].pos, c);
            v->at_rest = 1;
            CHECK(!vehicle_runover(&vs, &defs, vi, c, PILL_H, PILL_R, (const float[3]){ 0, 0, 0 }, &r), "type %u: a Banshee at rest still runs over", type);
            v->at_rest = 0; v->parent = (uint8_t)(vi + 2);
            CHECK(!vehicle_runover(&vs, &defs, vi, c, PILL_H, PILL_R, (const float[3]){ 0, 0, 0 }, &r), "type %u: a carried Banshee still runs over", type);
            v->parent = 0;
        } else CHECK(hits == 0, "type %u: an old-physics ship runs over %d pills", type, hits);
    }
}

int main(int argc, char **argv) {
    if (argc < 7) { printf("usage: vehcoll_test <vehicles.bin> <vehcoll.pak> <vehfeat.pak> <bsp.dcc> <bsp.dcm> <markers.txt> [objcoll.pak objfeat.pak]\n"); return 2; }
    size_t vsize, psize, fsize;
    void *vblob = slurp(argv[1], &vsize);
    if (!vblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK) { printf("cannot load %s\n", argv[1]); return 2; }
    uint8_t *pak = slurp_owned(argv[2], &psize), *feat = slurp_owned(argv[3], &fsize);
    if (vehcoll_init(&vc, pak, psize, feat, fsize, defs.type_count)) { printf("cannot load %s / %s\n", argv[2], argv[3]); return 2; }
    if (bipmove_load_files(&structure, argv[4], argv[5])) { printf("cannot load %s / %s\n", argv[4], argv[5]); return 2; }
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) jeep[i] = 0;
    FILE *mf = fopen(argv[6], "r");
    if (!mf) { printf("cannot read %s\n", argv[6]); return 2; }
    char word[16];
    while (fscanf(mf, "%15s", word) == 1) {
        unsigned t, s;
        if (!strcmp(word, "jeep") && fscanf(mf, "%u", &t) == 1 && t < VEHICLE_TYPES_MAX) jeep[t] = 1;
        else if (!strcmp(word, "seat") && fscanf(mf, "%u %u", &t, &s) == 2 && t < VEHICLE_TYPES_MAX && s < VEHICLE_MAX_SEATS) {
            vehicle_marker_t *m = &markers[t][s];
            m->ok = 1;
            for (int k = 0; k < 3; k++) if (fscanf(mf, "%f", &m->pos[k]) != 1) m->ok = 0;
            for (int k = 0; k < 9; k++) if (fscanf(mf, "%f", &m->r[k]) != 1) m->ok = 0;
        }
    }
    fclose(mf);
    defs.seat_markers = &markers[0][0];
    if (argc > 8) {
        use_objcoll = objcoll_load(argv[7]) == 0 && objcoll_load_features(argv[8]) == 0;
        if (!use_objcoll) printf("no objcoll features (%s)\n", argv[7]);
    }
    bipmove_set_objects(gather, NULL);
    printf("VEHCOLL_BYTES %zu\n", vehcoll_bytes(&vc));
    printf("PARTS %u\n", vc.part_count);
    const float high[3] = { 0.0f, 0.0f, 3000.0f };   /* above every structure: the hull is the only feature source */
    int solid_types = 0;
    for (unsigned t = 0; t < defs.type_count; t++) {
        if (placement_of(t) < 0) continue;
        if (vc.types[t].part_count) solid_types++;
        if (jeep[t]) CHECK(vc.types[t].part_count > 0, "type %u: a Warthog-class type has no hull parts (piece 2: the Warthog is solid)", t);
        test_type(t, high);
    }
    CHECK(solid_types > 0, "no solid type on this map");
    test_runover();
    printf("MAX_GATHER_SHIPS %d\n", max_gather);

    if (use_objcoll) {   /* every solid ship at each of its placements over the real scenery: the largest gather of a pill there */
        max_gather = 0;
        int over = 0, queries = 0;
        for (unsigned k = 0; k < defs.placement_count; k++) {
            const dcvh_placement_t *pl = &defs.placements[k];
            if (pl->type >= vc.type_count || !vc.types[pl->type].part_count) continue;
            memset(&vs, 0, sizeof(vs));
            vehicles_init(&vs);
            const int vi = make(pl->type, pl->pos);
            if (vi < 0) continue;
            float bc[3];
            vehicle_bounding_centre(&defs, &vs.v[vi], bc);
            const float r = defs.types[pl->type].bounding_radius + 1.0f;
            for (float x = -r; x <= r; x += 0.5f) for (float y = -r; y <= r; y += 0.5f) for (float z = -r; z <= r; z += 0.5f) {
                bipmove_object_t out[BIPMOVE_MAX_OBJECT_PARTS * 4];
                const float c[3] = { bc[0] + x, bc[1] + y, bc[2] + z };
                int n = objcoll_gather(NULL, c, 0.6f, -1, out, BIPMOVE_MAX_OBJECT_PARTS * 4);
                n = vehcoll_gather(&vc, &vs, &defs, c, 0.6f, -1, out, n, BIPMOVE_MAX_OBJECT_PARTS * 4);
                queries++;
                if (n > max_gather) max_gather = n;
                if (n > BIPMOVE_MAX_OBJECT_PARTS) over++;
            }
        }
        printf("PLACED_QUERIES %d MAX_GATHER_PLACED %d OVER_CAP %d\n", queries, max_gather, over);
        CHECK(over == 0, "%d queries at the ship placements gather more than %d parts", over, BIPMOVE_MAX_OBJECT_PARTS);
    }
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
