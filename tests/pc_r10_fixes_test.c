/* Host unit tests for PC vehicle settling, Banshee floor-clamp/leveling, and PC spawn caps.
 *
 * Build & run via tests/test_pc_r10_fixes.py.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "../src/mp_level.h"

static int checks, failures;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    uintptr_t a = ((uintptr_t)p + 3) & ~(uintptr_t)3;
    if (fread((void *)a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return (void *)a;
}

/* Mock world replicating coll_trace's exact start-in-solid bottom-pole miss behavior. */
static float flat_floor_z = 20.972f;
static int coll_trace_mimic(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    if (radius > 0.0f) {
        /* Bottom pole at z - radius: only hits if it starts STRICTLY above floor (not inside solid). */
        const float pa = a[2] - radius - flat_floor_z;
        const float pb = b[2] - radius - flat_floor_z;
        if (pa > 0.0f && pb <= 0.0f) {
            out->fraction = pa / (pa - pb);
            out->normal[0] = 0.0f; out->normal[1] = 0.0f; out->normal[2] = 1.0f;
            out->material = 0;
            return 1;
        }
        /* Equator ring at z: catches the vehicle 0.60 wu lower if the bottom pole missed! */
        const float ea = a[2] - flat_floor_z;
        const float eb = b[2] - flat_floor_z;
        if (ea > 0.0f && eb <= 0.0f) {
            out->fraction = ea / (ea - eb);
            out->normal[0] = 0.0f; out->normal[1] = 0.0f; out->normal[2] = 1.0f;
            out->material = 0;
            return 1;
        }
        return 0;
    }
    const float da = a[2] - flat_floor_z;
    const float db = b[2] - flat_floor_z;
    if (da >= 0.0f && db < 0.0f) {
        out->fraction = da / (da - db);
        out->normal[0] = 0.0f; out->normal[1] = 0.0f; out->normal[2] = 1.0f;
        out->material = 0;
        return 1;
    }
    return 0;
}

/* Mock 15-degree sloped ground plane: z = -x * tan(15 deg), normal = (sin 15, 0, cos 15). */
static const float SLOPE_RAD = 15.0f * 3.1415926535f / 180.0f;
static int slope_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    const float nx = sinf(SLOPE_RAD), ny = 0.0f, nz = cosf(SLOPE_RAD);
    const float da = a[0] * nx + a[1] * ny + a[2] * nz - radius;
    const float db = b[0] * nx + b[1] * ny + b[2] * nz - radius;
    if (da >= 0.0f && db < 0.0f) {
        out->fraction = da / (da - db);
        out->normal[0] = nx; out->normal[1] = ny; out->normal[2] = nz;
        out->material = 0;
        return 1;
    }
    return 0;
}

static void test_banshee_start_in_solid_and_leveling(const vehicle_defs_t *defs) {
    vehicles_t vs;
    vehicles_init(&vs);
    const vehicle_world_t world = { coll_trace_mimic, NULL };
    flat_floor_z = 20.972f;

    /* Death Island pl[0] (tilted Banshee p=+20.6 deg, r=-16.3 deg) and pl[1] (flat Banshee) */
    const int b0 = vehicle_create(&vs, defs, &world, 0, NULL, NULL, 0);
    const int b1 = vehicle_create(&vs, defs, &world, 1, NULL, NULL, 0);
    CHECK(b0 >= 0 && b1 >= 0, "created Death Island pl[0] and pl[1] Banshees");
    CHECK(defs->types[vs.v[b0].type].vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER, "pl[0] is Banshee");
    CHECK(vs.v[b0].up[2] < 0.95f, "pl[0] starts tilted in retail deathisland.map (up.z=%.3f)", vs.v[b0].up[2]);

    for (int k = 0; k < 30; k++) vehicles_update(&vs, defs, &world, NULL, NULL);

    CHECK(vs.v[b0].at_rest == 1, "pl[0] settled to rest");
    CHECK(vs.v[b1].at_rest == 1, "pl[1] settled to rest");
    CHECK(fabsf(vs.v[b0].com[2] - (flat_floor_z + VEHICLE_WRECK_RADIUS)) < 0.01f,
          "pl[0] did NOT sink into floor (com.z=%.3f, expect %.3f)", vs.v[b0].com[2], flat_floor_z + VEHICLE_WRECK_RADIUS);
    CHECK(fabsf(vs.v[b1].com[2] - (flat_floor_z + VEHICLE_WRECK_RADIUS)) < 0.01f,
          "pl[1] did NOT sink into floor (com.z=%.3f, expect %.3f)", vs.v[b1].com[2], flat_floor_z + VEHICLE_WRECK_RADIUS);
    CHECK(vs.v[b0].up[2] > 0.999f, "pl[0] leveled onto flat pad (up.z=%.4f)", vs.v[b0].up[2]);
    CHECK(vs.v[b1].up[2] > 0.999f, "pl[1] stayed level on flat pad (up.z=%.4f)", vs.v[b1].up[2]);
}

static void test_drop_to_ground_on_slope(const vehicle_defs_t *defs) {
    vehicles_t vs;
    vehicles_init(&vs);
    vs.has_focus = 1;
    vs.focus[0] = 1000.0f; vs.focus[1] = 1000.0f; vs.focus[2] = 0.0f; /* force gated drop_to_ground */
    const vehicle_world_t world = { slope_trace, NULL };
    const float nx = sinf(SLOPE_RAD), nz = cosf(SLOPE_RAD);

    /* Find one placement each for Ghost(4), Warthog(1), Scorpion(0), Turret(6) */
    const int want_vt[4] = { DCVH_VEHICLE_ALIEN_SCOUT, DCVH_VEHICLE_HUMAN_JEEP, DCVH_VEHICLE_HUMAN_TANK, DCVH_VEHICLE_TURRET };
    for (int w = 0; w < 4; w++) {
        int pl = -1;
        for (unsigned i = 0; i < defs->placement_count; i++) {
            if (defs->types[defs->placements[i].type].vehicle_type == want_vt[w]) { pl = (int)i; break; }
        }
        CHECK(pl >= 0, "found placement for vehicle_type %d", want_vt[w]);
        if (pl < 0) continue;
        const float pos[3] = { 0.0f, 0.0f, 0.05f };
        const float rot[3] = { 0.7f, 0.0f, 0.0f };
        const int vi = vehicle_create(&vs, defs, &world, pl, pos, rot, 0);
        CHECK(vi >= 0, "created gated vehicle_type %d", want_vt[w]);
        if (vi < 0) continue;
        const vehicle_t *v = &vs.v[vi];
        const dcvh_type_t *t = &defs->types[v->type];
        const dcvh_physics_t *ph = &defs->physics[v->type];
        const dcvh_point_t *pts = defs->points + t->first_point;
        const float dot_up = v->up[0] * nx + v->up[2] * nz;
        CHECK(v->at_rest == 1, "vt=%d at_rest after drop_to_ground", want_vt[w]);
        CHECK(dot_up > 0.999f, "vt=%d up aligned to 15-deg slope (dot=%.4f)", want_vt[w], dot_up);

        float max_pen = -1e9f;
        for (unsigned k = 0; k < t->point_count; k++) {
            float wp[3];
            vehicle_point_world(defs, v, (int)k, wp);
            const float dist_to_plane = wp[0] * nx + wp[2] * nz;
            const float pen = pts[k].radius - dist_to_plane;
            if (pen > max_pen) max_pen = pen;
        }
        const float eq_pen = ph->ground_depth / (float)(v->ground_points > 0 ? v->ground_points : 1);
        CHECK(max_pen <= eq_pen + 0.03f && max_pen >= eq_pen - 0.03f,
              "vt=%d max point pen=%.4f matches equilibrium %.4f (no bury, no float)", want_vt[w], max_pen, eq_pen);
    }
}

static void test_pc_slayer_start_caps(const char *dc_mpgame, const char *if_mpgame) {
#if defined(WPN_PC_KINDS) && WPN_PC_KINDS >= 2
    CHECK(MP_LEVEL_MAX_STARTS >= 96, "PC MP_LEVEL_MAX_STARTS >= 96 (%d)", MP_LEVEL_MAX_STARTS);
    const char *paths[2] = { dc_mpgame, if_mpgame };
    const int expect_total[2] = { 86, 66 };
    const int expect_team[2] = { 43, 33 };
    for (int i = 0; i < 2; i++) {
        size_t sz = 0;
        void *buf = slurp(paths[i], &sz);
        CHECK(buf != NULL, "loaded %s", paths[i]);
        if (!buf) continue;
        mp_netgame_t ng;
        CHECK(mp_netgame_parse(buf, (uint32_t)sz, &ng) == 0, "parsed %s", paths[i]);
        mp_match_t m;
        const unsigned got = mp_match_load_starts(&m, &ng, MP_GT_SLAYER);
        CHECK((int)got == expect_total[i] && m.dropped_starts == 0,
              "%s: got %u Slayer starts (expect %d), dropped %u", paths[i], got, expect_total[i], m.dropped_starts);
        int t0 = 0, t1 = 0;
        for (unsigned k = 0; k < m.starts; k++) {
            if (m.start[k].team == 0) t0++;
            else if (m.start[k].team == 1) t1++;
        }
        CHECK(t0 == expect_team[i] && t1 == expect_team[i],
              "%s: balanced teams red=%d blue=%d (expect %d/%d)", paths[i], t0, t1, expect_team[i], expect_team[i]);
    }
#else
    (void)dc_mpgame; (void)if_mpgame;
    CHECK(MP_LEVEL_MAX_STARTS == 64, "vanilla MP_LEVEL_MAX_STARTS == 64 (%d)", MP_LEVEL_MAX_STARTS);
#endif
}

int main(int argc, char **argv) {
    if (argc < 4) {
        printf("usage: pc_r10_fixes_test <deathisland/vehicles.bin> <dangercanyon/mpgame.bin> <icefields/mpgame.bin>\n");
        return 2;
    }
    size_t vsz = 0;
    void *vbuf = slurp(argv[1], &vsz);
    CHECK(vbuf != NULL, "loaded %s", argv[1]);
    vehicle_defs_t defs;
    CHECK(vbuf && vehicles_load(&defs, vbuf, vsz) == VEHICLE_LOAD_OK, "vehicles_load deathisland");
    if (vbuf) {
        test_banshee_start_in_solid_and_leveling(&defs);
        test_drop_to_ground_on_slope(&defs);
    }
    test_pc_slayer_start_caps(argv[2], argv[3]);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
