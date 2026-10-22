/* VEHICLES B piece 1 (d): the ground contact of every baked ship path (vehpaths.bin: Pelican, c_dropship, Banshee flights) against the real collision BSPs, measured with
 * the ships' own hulls (vehcoll.pak parts, the bind pose). Measurement only: it changes nothing and fails only on unreadable inputs.
 *
 *   ship_ground_probe <vehicles.bin> <vehpaths.bin> <vehcoll.pak> <vehfeat.pak> <bsp.dcc>...
 *
 * Each path is played AS BAKED (the vehicle starts on the path's own start, so path_off is 0: the runtime's translation of a path that starts elsewhere is not measured)
 * in the BSP whose open space holds its start, every 4th tick. Per path: PEN = the deepest hull vertex under an up facing collision surface while inside solid
 * (coll_point_leaf -1 and a ray down from 6 wu above meets a floor), the number of sampled ticks with any vertex deeper than 0.05 wu, CLEAR_MIN = the smallest gap
 * between a hull vertex and the floor under it over the path, CLEAR_END = that gap at the last pose (where a landing ship sits). The bake's ground model was the
 * collision BSP only (recorded_paths.py PlaneProbe); OpenCE's mass points also stand on scenery and machines (physics.c compute_ground_plane :684-692),
 * which this probe does not load. MP_PEN = the deepest mass point sphere bottom under the floor (the bake's own contact: OpenCE's ground spring lets a point sink by
 * its penetration depth; physics_update_old has no swept test, so a hull that clips where no mass point stands clips in OpenCE too). One line per path: "PATH <row> name <n> rec <r> type <t> bsp <file> ticks <n> PEN <d> PEN_TICKS <n> MP_PEN <d> CLEAR_MIN <d> CLEAR_END <d> OUTSIDE <sampled ticks whose centre left the BSP>". */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "../src/vehcoll.h"
#include "../src/collision.h"

static void *slurp(const char *path, size_t *size, int owned) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc(*size + 64);
    uint8_t *a = owned ? p : (uint8_t *)(((uintptr_t)p + 31) & ~(uintptr_t)31);
    if (!p || fread(a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return a;
}

static vehicle_defs_t defs;
static vehicles_t vs;
static vehcoll_t vc;
static int no_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) { (void)ctx; (void)a; (void)b; (void)radius; (void)out; return 0; }
static const vehicle_world_t world = { no_trace, NULL };

static int placement_named(int name_index) {
    for (unsigned k = 0; k < defs.placement_count; k++) if (defs.placements[k].name_index == name_index) return (int)k;
    return -1;
}

/* the floor under p (an up facing hit of a ray from p + up to p - down), -1e9 none */
static float floor_under(const float p[3], float up, float down) {
    const float a[3] = { p[0], p[1], p[2] + up }, b[3] = { p[0], p[1], p[2] - down };
    coll_trace_t t;
    if (!coll_trace(a, b, 0.0f, &t) || t.fraction >= 1.0f || t.normal[2] < 0.3f) return -1.0e9f;
    return a[2] + (b[2] - a[2]) * t.fraction;
}

typedef struct { float pen, clear, mp_pen; } pose_t;
static pose_t measure(int vi) {
    pose_t m = { 0.0f, 1.0e9f, 0.0f };
    const dcvh_type_t *ty = &defs.types[vs.v[vi].type];
    for (unsigned k = 0; k < ty->point_count; k++) {   /* the mass points the bake's ground spring stood on: how far each sphere's bottom is under the floor */
        float q[3];
        vehicle_point_world(&defs, &vs.v[vi], (int)k, q);
        const float bottom = q[2] - defs.points[ty->first_point + k].radius;
        const float z = coll_point_leaf(q) < 0 ? floor_under(q, 6.0f, 0.0f) : floor_under(q, 0.0f, 6.0f);   /* centre in solid: the floor over it; else the floor under it */
        if (z > -1.0e8f && z - bottom > m.mp_pen) m.mp_pen = z - bottom;
    }
    bipmove_object_t o[16];
    float origin[12];
    vehicle_model_matrix(&defs, &vs.v[vi], origin);
    const float c[3] = { origin[3], origin[7], origin[11] };
    const int n = vehcoll_gather(&vc, &vs, &defs, c, 50.0f, -1, o, 0, 16);
    for (int i = 0; i < n; i++) {
        for (uint32_t k = 0; k < o[i].part->vertices; k++) {
            float q[3], p[3];
            bipmove_vertex(o[i].part, k, q);
            for (int r = 0; r < 3; r++) p[r] = o[i].to_world[r * 4] * q[0] + o[i].to_world[r * 4 + 1] * q[1] + o[i].to_world[r * 4 + 2] * q[2] + o[i].to_world[r * 4 + 3];
            if (coll_point_leaf(p) < 0) {
                const float z = floor_under(p, 6.0f, 0.0f);
                if (z > -1.0e8f && z - p[2] > m.pen) m.pen = z - p[2];
            } else {
                const float z = floor_under(p, 0.0f, 60.0f);
                if (z > -1.0e8f && p[2] - z < m.clear) m.clear = p[2] - z;
            }
        }
    }
    if (m.pen > 0.0f) m.clear = 0.0f;
    return m;
}

int main(int argc, char **argv) {
    if (argc < 6) { printf("usage: ship_ground_probe <vehicles.bin> <vehpaths.bin> <vehcoll.pak> <vehfeat.pak> <bsp.dcc>...\n"); return 2; }
    size_t vsize, psize, csize, fsize;
    void *vblob = slurp(argv[1], &vsize, 0), *pblob = slurp(argv[2], &psize, 0);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { printf("cannot load the vehicle files\n"); return 2; }
    uint8_t *cpak = slurp(argv[3], &csize, 1), *fpak = slurp(argv[4], &fsize, 1);
    if (vehcoll_init(&vc, cpak, csize, fpak, fsize, defs.type_count)) { printf("cannot load the hulls\n"); return 2; }
    uint8_t *done = calloc(defs.path_count ? defs.path_count : 1, 1);
    int measured = 0;
    for (int b = 5; b < argc; b++) {
        if (coll_load(argv[b])) { printf("cannot load %s\n", argv[b]); return 2; }
        const char *bsp = strrchr(argv[b], '/') ? strrchr(argv[b], '/') + 1 : argv[b];
        for (unsigned row = 0; row < defs.path_count; row++) {
            if (done[row]) continue;
            const dcvq_row_t *pr = &defs.path_rows[row];
            const int pl = placement_named(pr->name_index);
            if (pl < 0) continue;
            const unsigned type = defs.placements[pl].type;
            if (type >= vc.type_count || !vc.types[type].part_count) continue;   /* not a solid ship */
            const dcvp_header_t *h = path_header(&defs, (int)row);
            if (coll_point_leaf(h->start) < 0) continue;   /* its start is not in this BSP's open space */
            done[row] = 1;
            memset(&vs, 0, sizeof(vs));
            vehicles_init(&vs);
            const int vi = vehicle_create(&vs, &defs, &world, pl, h->start, NULL, 0);
            if (vi < 0) { printf("PATH %u: cannot create\n", row); continue; }
            vehicle_t *v = &vs.v[vi];
            memcpy(v->com, h->start, 12);   /* as baked: no path_off */
            vehicle_record_play(&vs, &defs, vi, pr->recording, VEH_REC_HOVER);
            float pen = 0.0f, clear_min = 1.0e9f, clear_end = 1.0e9f, mp_pen = 0.0f;
            int pen_ticks = 0, outside = 0;
            for (uint32_t t = 0; t < h->ticks; t++) {
                ship_tick(&vs, &defs, vi);
                if (t % 4 && t + 1 != h->ticks) continue;
                if (coll_point_leaf(v->com) < 0) { outside++; continue; }   /* the ship is in another BSP (or its centre in solid): not measured */
                const pose_t m = measure(vi);
                if (m.pen > pen) pen = m.pen;
                if (m.mp_pen > mp_pen) mp_pen = m.mp_pen;
                if (m.pen > 0.05f) pen_ticks++;
                if (m.clear < clear_min) clear_min = m.clear;
                if (t + 1 == h->ticks) clear_end = m.clear;
            }
            printf("PATH %u name %d rec %d type %u bsp %s ticks %u PEN %.3f PEN_TICKS %d MP_PEN %.3f CLEAR_MIN %.3f CLEAR_END %.3f OUTSIDE %d\n", row, pr->name_index, pr->recording, type, bsp,
                   h->ticks, pen, pen_ticks, mp_pen, clear_min > 1e8f ? -1.0f : clear_min, clear_end > 1e8f ? -1.0f : clear_end, outside);
            measured++;
        }
        coll_free();
    }
    for (unsigned row = 0; row < defs.path_count; row++) {
        const int pl = placement_named(defs.path_rows[row].name_index);
        if (!done[row] && pl >= 0 && defs.placements[pl].type < vc.type_count && vc.types[defs.placements[pl].type].part_count)
            printf("UNPLACED %u name %d rec %d: no BSP holds its start\n", row, defs.path_rows[row].name_index, defs.path_rows[row].recording);
    }
    printf("MEASURED %d\n", measured);
    return 0;
}
