/* Differential test of the placed objects as FEATURES of collision_move_pill (K2 stage 6: src/objcoll.c objcoll_gather + src/bipmove.c append_part).
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/objfeat_test.c src/objcoll.c src/bipmove.c src/collision.c -lm
 *   objfeat_test <objcoll.pak> <objfeat.pak> <structure.dcc> <structure.dcm> [samples]
 *
 * For random instances of the pak's models (random yaw / pitch / roll and a scale of 1 and 1.3), random points near them and random pill widths and heights, the deepest feature
 * penetration at the point (bipmove_test_point: the objects go through the provider, the matrices of objcoll_gather, the world space feature construction of append_part) is compared with
 * an INDEPENDENT oracle in double precision that never touches the feature lists: every surface polygon of the model's parts is decoded from the .dcm (bipmove_surface / bipmove_vertex),
 * moved to world space with a matrix the test builds itself from the pak's to_node table and the placement, and the distance of the point to it is measured by plain geometry:
 * the slab of thickness `width` over the polygon (lowered by the pill height when it faces down), the cylinder of every marked ring edge and the two vertical prisms of the pill
 * above it, the sphere of every vertex (and their copies one pill height lower). The structure is a real BSP the instances stand far away from, so the list holds the objects only.
 * Also checked: hidden instances and the ignored object give nothing, a point inside a part's solid is solid for fix_pill (bipmove_objects_point_solid), the feature list order
 * is the structure's first. Prints "KEY value" lines. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bipmove.h"
#include "collision.h"
#include "objcoll.h"

static int failed;
#include <stdarg.h>
static void fail_line(int line, const char *expr, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void fail_line(int line, const char *expr, const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "FAIL line %d: %s  ", line, expr);
    va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
    fprintf(stderr, "\n");
    ++failed;
}
#define CHECK(test, ...) do { if (!(test)) fail_line(__LINE__, #test, __VA_ARGS__); } while (0)

static uint8_t *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n + 32);
    uint8_t *a = (uint8_t *)(((uintptr_t)b + 31) & ~(uintptr_t)31);   /* 32 byte aligned view: the DCCB blobs sit at 16 byte offsets */
    if (!b || fread(a, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return NULL; }
    fclose(f);
    *size = (size_t)n;
    return a;
}

static void rotation(float yaw, float pitch, float roll, float *r) {   /* level.c rotation(): Rz(yaw) Ry(pitch) Rx(roll) */
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

static unsigned long long rng = 0x2545F4914F6CDD1Dull;
static double frand(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (double)(rng >> 11) / 9007199254740992.0; }

/* ---- the pak parsed here again (the test's own view of the files) ---- */
typedef struct { uint32_t tag, first, count; float lo[3], hi[3]; } model_t;
typedef struct { float to_node[12]; uint32_t offset, size; } part_t;
static uint8_t *objpak, *featpak;
static size_t objsize, featsize;
static const model_t *models;
static const part_t *parts;
static uint32_t model_count, part_total;
static bipmove_bsp_t *part_bsp;   /* the test's own decode of every part */
static bipmove_cache_t *cache;

/* ---- the oracle ---- */
typedef struct { int n; double v[8][3]; double nrm[3], d; unsigned valid; } poly_t;   /* nrm . x = d is the plane the BSP names for the surface (the polygon's vertices are within a few mm of it, not on it) */
static poly_t *polys;
static int poly_count, poly_cap;

static double dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }

typedef struct { double m[3][3], pos[3], scale; } placed_t;   /* model -> world */

/* all polygons of model `entry`, in world space, for the placement */
static void world_polys(int entry, const placed_t *pl) {
    poly_count = 0;
    const model_t *m = &models[entry];
    for (uint32_t j = 0; j < m->count; j++) {
        uint32_t pi = m->first + j;
        const float *tn = parts[pi].to_node;
        bipmove_bsp_t *pb = &part_bsp[pi];
        for (uint32_t s = 0; s < pb->surfaces; s++) {
            bipmove_surface_t sf;
            bipmove_surface(pb, s, &sf);
            if (poly_count == poly_cap) { poly_cap = poly_cap ? poly_cap * 2 : 1024; polys = realloc(polys, (size_t)poly_cap * sizeof *polys); }
            poly_t *p = &polys[poly_count++];
            p->n = sf.n; p->valid = sf.valid_mask;
            double centroid[3] = { 0, 0, 0 };
            for (int k = 0; k < sf.n; k++) {
                float v[3];
                bipmove_vertex(pb, sf.vertex[k], v);
                double nd[3] = { v[0] - tn[3], v[1] - tn[7], v[2] - tn[11] }, md[3], w[3];
                for (int a = 0; a < 3; a++) md[a] = tn[a] * nd[0] + tn[4 + a] * nd[1] + tn[8 + a] * nd[2];   /* A^T (node - b): node -> model (A is a rotation) */
                for (int a = 0; a < 3; a++) w[a] = pl->pos[a] + pl->scale * (pl->m[a][0] * md[0] + pl->m[a][1] * md[1] + pl->m[a][2] * md[2]);
                for (int a = 0; a < 3; a++) { p->v[k][a] = w[a]; centroid[a] += w[a]; }
            }
            /* the oriented normal from the ring's geometry, signed by the plane the surface names */
            p->nrm[0] = p->nrm[1] = p->nrm[2] = 0.0;   /* Newell's method: the ring's area vector, whatever its first corner looks like */
            for (int k = 0; k < sf.n; k++) {
                const double *a = p->v[k], *b = p->v[(k + 1) % sf.n];
                p->nrm[0] += (a[1] - b[1]) * (a[2] + b[2]); p->nrm[1] += (a[2] - b[2]) * (a[0] + b[0]); p->nrm[2] += (a[0] - b[0]) * (a[1] + b[1]);
            }
            double l = sqrt(dot(p->nrm, p->nrm));
            for (int a = 0; a < 3; a++) p->nrm[a] /= l > 0 ? l : 1.0;
            const float *raw = pb->planes + 4 * (size_t)(sf.plane16 & 0x7FFF);
            double sg = (sf.plane16 & 0x8000) ? -1.0 : 1.0, nn[3] = { raw[0] * sg, raw[1] * sg, raw[2] * sg }, nw[3];
            for (int a = 0; a < 3; a++) nw[a] = pl->m[a][0] * (tn[0] * nn[0] + tn[4] * nn[1] + tn[8] * nn[2]) + pl->m[a][1] * (tn[1] * nn[0] + tn[5] * nn[1] + tn[9] * nn[2]) + pl->m[a][2] * (tn[2] * nn[0] + tn[6] * nn[1] + tn[10] * nn[2]);   /* R A^T n */
            (void)centroid;
            for (int a = 0; a < 3; a++) p->nrm[a] = nw[a];   /* the plane designator decides the side (the ring may run either way round); the same plane the feature uses */
            /* the plane through the world: n_w = M n, d_w = n_w . pos + scale (d - n . b), M = R A^T (derived here from x_w = pos + scale M (x_node - b)) */
            p->d = dot(nw, pl->pos) + pl->scale * (raw[3] * sg - (nn[0] * tn[3] + nn[1] * tn[7] + nn[2] * tn[11]));
            if (l < 1e-9) p->n = 0;   /* a zero area ring bounds nothing (collision_features_from_polygon would still make a prism of it: none exist in the files) */
        }
    }
}

/* tol_in: in-plane tolerance of a polygon's edges (positive grows it, negative shrinks it) */
static int inside_convex(const poly_t *p, const double *q, double tol_in) {
    int pos = 0, neg = 0;
    for (int i = 0; i < p->n; i++) {
        const double *a = p->v[i], *b = p->v[(i + 1) % p->n];
        double e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, d[3] = { q[0] - a[0], q[1] - a[1], q[2] - a[2] }, c[3];
        cross(e, d, c);
        double el = sqrt(dot(e, e)), t = el > 0 ? dot(c, p->nrm) / el : 0.0;   /* signed distance of q from the edge line, in the plane */
        if (t > tol_in) pos = 1;
        if (t < -tol_in) neg = 1;
    }
    return !(pos && neg);
}

/* The deepest penetration of the point P (the pill's lower sphere centre; the pill reaches h above it, a sphere of radius w) into the world space polygons, by plain geometry.
 * eps: the limits of every feature that ends with a jump in depth (the slab of a polygon over its edge and over its plane, the end caps of a cylinder, the vertical prisms of an edge)
 * are moved by eps outwards (+) or inwards (-): the true value of a float evaluation within eps of such a limit is anywhere between the two answers. */
static char why[160];
static double oracle_depth(const double P[3], double h, double w, double eps) {
    double best = -1.0;
    for (int pi = 0; pi < poly_count; pi++) {
        const poly_t *p = &polys[pi];
        if (!p->n) continue;
        double q[3] = { P[0], P[1], P[2] }, c[3] = { 0, 0, 0 };
        if (h > 0 && p->nrm[2] < 0) q[2] += h;   /* a ceiling facing plane is lowered by the pill height: the polygon moved down == the point moved up */
        for (int k = 0; k < p->n; k++) for (int a = 0; a < 3; a++) c[a] += p->v[k][a] / p->n;
        double dd = dot(q, p->nrm) - p->d;
        if (dd >= -eps && dd < w + eps) {
            double on[3] = { q[0] - p->nrm[0] * dd, q[1] - p->nrm[1] * dd, q[2] - p->nrm[2] * dd };
            if (inside_convex(p, on, eps) && w - dd > best) { best = w - dd; snprintf(why, sizeof why, "slab poly %d dd %.4f", pi, dd); }
        }
        for (int k = 0; k < p->n; k++) {
            const double *a = p->v[k], *b = p->v[(k + 1) % p->n];
            for (int pass = 0; pass < (h > 0 ? 2 : 1); pass++) {
                double zs = pass ? -h : 0.0, dv[3] = { P[0] - a[0], P[1] - a[1], P[2] - a[2] - zs };
                double dist = sqrt(dot(dv, dv));
                if (dist < w && w - dist > best) { best = w - dist; snprintf(why, sizeof why, "vertex sphere poly %d k %d pass %d", pi, k, pass); }
            }
            if (h > 0) {   /* collision_features_from_point: the vertical cylinder from the lower sphere's centre up to the vertex */
                double dz = P[2] - a[2] + h;
                if (dz >= -eps && dz <= h + eps) {
                    double dist = hypot(P[0] - a[0], P[1] - a[1]);
                    if (dist < w && w - dist > best) { best = w - dist; snprintf(why, sizeof why, "vertex cylinder poly %d k %d", pi, k); }
                }
            }
            if (!(p->valid >> k & 1)) continue;
            double vec[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
            double hs = dot(vec, vec), hl = sqrt(hs);
            for (int pass = 0; pass < (h > 0 ? 2 : 1); pass++) {
                double zs = pass ? -h : 0.0, dv[3] = { P[0] - a[0], P[1] - a[1], P[2] - a[2] - zs };
                double hd = dot(dv, vec);
                if (hd >= -eps * hl && hd <= hs + eps * hl && hs > 0) {
                    double r[3] = { dv[0] - vec[0] * hd / hs, dv[1] - vec[1] * hd / hs, dv[2] - vec[2] * hd / hs };
                    double dist = sqrt(dot(r, r));
                    if (dist < w && w - dist > best) { best = w - dist; snprintf(why, sizeof why, "edge cylinder poly %d k %d pass %d", pi, k, pass); }
                }
            }
            if (h > 0) {   /* the two vertical prisms of a marked edge: the parallelogram a, b, b - h, a - h, thickness w to each side */
                double nl = hypot(vec[0], vec[1]);
                if (nl > 1e-4) {
                    double nx = -vec[1] / nl, ny = vec[0] / nl;
                    double dpl = (P[0] - a[0]) * nx + (P[1] - a[1]) * ny, ad = fabs(dpl);
                    if (ad < w + eps) {
                        double on[3] = { P[0] - nx * dpl, P[1] - ny * dpl, P[2] };
                        double s = ((on[0] - a[0]) * vec[0] + (on[1] - a[1]) * vec[1]) / (nl * nl);
                        double u = (s * vec[2] - (on[2] - a[2])) / h;
                        if (s >= -eps / nl && s <= 1 + eps / nl && u >= -eps / h && u <= 1 + eps / h && w - ad > best) { best = w - ad; snprintf(why, sizeof why, "edge prism poly %d k %d", pi, k); }
                    }
                }
            }
        }
    }
    return best;
}

/* The number of distinct ring edges a sphere (center, radius) touches in the model's polygons, and what they make of the feature lists. OpenCE keeps 256 of each kind per list
 * (collision_features.h MAXIMUM_COLLISION_FEATURES_PER_TEST) and add_feature (collision_bsp.c:1356) 256 ring edges per query: a sphere that fills one has the features the oracle sees
 * dropped by the engine too (bipmove.c q_add_edge counts every ring edge for it, from_point / from_line stop at the cap), so such a query is not comparable with plain geometry.
 * Returns the largest list the query builds (cylinders: 2 per marked edge and 1 per vertex for a pill; spheres: 2 per vertex; prisms: 2 per marked edge for a pill, plus the polygons)
 * or the ring edge count when that is larger. */
static int edges_touched(const double c[3], double radius, double h) {
    static double keys[4096][6];
    int n = 0, marked = 0, verts = 0;
    static double vkeys[4096][3];
    for (int pi = 0; pi < poly_count; pi++) {
        const poly_t *p = &polys[pi];
        for (int k = 0; k < p->n; k++) {
            const double *a = p->v[k], *b = p->v[(k + 1) % p->n];
            double e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, d[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
            double t = dot(e, e) > 0 ? dot(d, e) / dot(e, e) : 0.0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            double r[3] = { d[0] - e[0] * t, d[1] - e[1] * t, d[2] - e[2] * t };
            if (dot(r, r) > radius * radius) continue;
            double key[6] = { a[0], a[1], a[2], b[0], b[1], b[2] };
            int dup = 0;
            for (int i = 0; i < n && !dup; i++) {
                int same = 1, swapped = 1;
                for (int q = 0; q < 3; q++) {
                    if (fabs(keys[i][q] - key[q]) > 1e-4 || fabs(keys[i][3 + q] - key[3 + q]) > 1e-4) same = 0;
                    if (fabs(keys[i][q] - key[3 + q]) > 1e-4 || fabs(keys[i][3 + q] - key[q]) > 1e-4) swapped = 0;
                }
                dup = same || swapped;
            }
            if (!dup && n < 4096) { memcpy(keys[n++], key, sizeof key); marked += (p->valid >> k & 1); }
        }
        for (int k = 0; k < p->n; k++) {
            double d[3] = { c[0] - p->v[k][0], c[1] - p->v[k][1], c[2] - p->v[k][2] };
            if (dot(d, d) > radius * radius) continue;
            int dup = 0;
            for (int i = 0; i < verts && !dup; i++) dup = fabs(vkeys[i][0] - p->v[k][0]) < 1e-4 && fabs(vkeys[i][1] - p->v[k][1]) < 1e-4 && fabs(vkeys[i][2] - p->v[k][2]) < 1e-4;
            if (!dup && verts < 4096) memcpy(vkeys[verts++], p->v[k], sizeof vkeys[0]);
        }
    }
    int cyl = h > 0 ? 2 * marked + verts : marked, sph = h > 0 ? 2 * verts : verts, prism = (h > 0 ? 2 * marked : 0) + poly_count / 4;
    int big = n;
    if (cyl > big) big = cyl;
    if (sph > big) big = sph;
    if (prism > big) big = prism;
    return big;
}

static int load_all(const char *objcoll_path, const char *objfeat_path) {
    objpak = slurp(objcoll_path, &objsize);
    featpak = slurp(objfeat_path, &featsize);
    if (!objpak || !featpak) return -1;
    uint32_t h[4];
    memcpy(h, objpak, 16);
    model_count = h[2];
    models = (const model_t *)(objpak + 16);
    const uint8_t *parts_at = objpak + 16 + (size_t)model_count * sizeof(model_t) + (size_t)h[3] * 16;
    parts = (const part_t *)parts_at;
    part_total = 0;
    for (uint32_t i = 0; i < model_count; i++) if (models[i].first + models[i].count > part_total) part_total = models[i].first + models[i].count;
    uint32_t fh[4];
    memcpy(fh, featpak, 16);
    if (memcmp(featpak, "DCOF", 4) || fh[2] != part_total) return -2;
    part_bsp = calloc(part_total, sizeof *part_bsp);
    cache = bipmove_cache_new(BIPMOVE_OBJECT_SURF_SLOTS, BIPMOVE_OBJECT_LEAF_SLOTS);
    for (uint32_t i = 0; i < part_total; i++) {
        uint32_t row[2];
        memcpy(row, featpak + 16 + 8 * i, 8);
        if (bipmove_part_init(&part_bsp[i], objpak + parts[i].offset, parts[i].size, featpak + row[0], row[1], cache, i * 3u)) return -3;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage\n"); return 2; }
    int rc = load_all(argv[1], argv[2]);
    if (rc) { fprintf(stderr, "load_all %d\n", rc); return 3; }
    int samples = argc > 5 ? atoi(argv[5]) : 3000;
    static bipmove_bsp_t structure;
    if (coll_load(argv[3]) || bipmove_load_files(&structure, argv[3], argv[4])) { fprintf(stderr, "structure\n"); return 4; }
    CHECK(objcoll_load(argv[1]) == 0 && objcoll_load_features(argv[2]) == 0 && objcoll_features_loaded(), "objcoll / features load");
    CHECK((uint32_t)objcoll_part_count() == part_total, "part count %d vs %u", objcoll_part_count(), part_total);
    CHECK(objcoll_load_features("no/such/objfeat.pak") != 0 && !objcoll_features_loaded(), "a missing objfeat.pak is refused and leaves nothing registered");
    CHECK(objcoll_load_features(argv[2]) == 0 && objcoll_features_loaded(), "reload");

    long compared = 0, bad = 0, hit_agree = 0, capped = 0;
    int dbg_n = 0;
    double worst = 0.0;
    int models_run = 0;
    for (uint32_t e = 0; e < model_count; e++) {
        if (!models[e].count) continue;
        models_run++;
        int entry = objcoll_find_model(models[e].tag);
        CHECK(entry == (int)e, "model lookup %u -> %d", e, entry);
        for (int variant = 0; variant < 4; variant++) {
            float yaw = (float)(frand() * 6.2831853), pitch = variant == 0 ? 0.0f : (float)((frand() - 0.5) * 0.9), roll = variant == 0 ? 0.0f : (float)((frand() - 0.5) * 0.9);
            float scale = variant >= 2 ? 1.3f : 1.0f, r[9];
            float pos[3] = { 20.0f + (float)(frand() * 40), 20.0f + (float)(frand() * 40), 800.0f + (float)(frand() * 40) };   /* above every level (float ulp 6e-5 up there) */
            rotation(yaw, pitch, roll, r);
            objcoll_clear();
            int inst = objcoll_add(entry, pos, r, scale, 7);
            CHECK(inst == 0 && objcoll_build() == 0, "add / build");
            placed_t pl = { { { r[0], r[1], r[2] }, { r[3], r[4], r[5] }, { r[6], r[7], r[8] } }, { pos[0], pos[1], pos[2] }, scale };
            world_polys((int)e, &pl);
            const objcoll_instance_t *in = objcoll_instance(0);
            for (int s = 0; s < samples; s++) {
                float P[3];
                for (int k = 0; k < 3; k++) P[k] = (float)(in->lo[k] - 0.5 + frand() * (in->hi[k] - in->lo[k] + 1.0));
                static const float widths[3] = { 0.12f, 0.2f, 0.3f };
                float w = widths[(int)(frand() * 3) % 3], h = frand() < 0.5 ? 0.0f : (float)(0.2 + frand() * 0.3);
                bipmove_hit_t hit;
                int got = bipmove_test_point(&structure, P, h, w, 0.0f, &hit);
                double Pd[3] = { P[0], P[1], P[2] };
                double lo = oracle_depth(Pd, h, w, -1.0e-3), hi = oracle_depth(Pd, h, w, 1.0e-3);   /* float evaluation within 1 mm of a jump of the depth may land on either side */
                if (lo < 0) lo = 0;
                if (hi < 0) hi = 0;
                if (edges_touched((double[3]){ Pd[0], Pd[1], Pd[2] + h * 0.5 }, h * 0.5 + w + 0.0625, h) >= 235) { capped++; continue; }   /* near the 256 edge cap: see edges_touched */
                compared++;
                int agree = got ? hit.t >= lo - 2.0e-3 && hit.t <= hi + 2.0e-3 : lo < 2.0e-3;
                if (got && agree && lo > 0.01 && hi - lo < 4.0e-3) hit_agree++;
                if (!agree) {
                    bad++;
                    if (getenv("OBJFEAT_DEBUG") && (!getenv("OBJFEAT_MODEL") || atoi(getenv("OBJFEAT_MODEL")) == (int)models[e].tag) && dbg_n++ < 4) {   /* which part and which feature: the same point in the part's own space through the structure path */
                        const model_t *mm = &models[e];
                        bipmove_set_objects(NULL, NULL);
                        for (uint32_t j = 0; j < mm->count; j++) {
                            bipmove_bsp_t *pb = &part_bsp[mm->first + j];
                            const float *tn = parts[mm->first + j].to_node;
                            double dd[3] = { Pd[0] - pos[0], Pd[1] - pos[1], Pd[2] - pos[2] }, md[3], nd[3];
                            for (int a = 0; a < 3; a++) md[a] = (r[0 + a] * dd[0] + r[3 + a] * dd[1] + r[6 + a] * dd[2]) / scale;
                            for (int a = 0; a < 3; a++) nd[a] = tn[a * 4] * md[0] + tn[a * 4 + 1] * md[1] + tn[a * 4 + 2] * md[2] + tn[a * 4 + 3];
                            float pn[3] = { (float)nd[0], (float)nd[1], (float)nd[2] };
                            bipmove_hit_t ph;
                            int pg = bipmove_test_point(pb, pn, h / scale, w / scale, 0.0f, &ph);
                            fprintf(stderr, "  part %u: node P(%.3f %.3f %.3f) own-path hit %d t %.4f (x scale %.4f) surfaces %u leaves %u\n", mm->first + j, nd[0], nd[1], nd[2], pg, pg ? ph.t : 0.0, pg ? ph.t * scale : 0.0, pb->surfaces, pb->leaves);
                        }
                        bipmove_set_objects(objcoll_gather, NULL);
                    }
                    if (bad <= 8) fprintf(stderr, "MISMATCH model %u variant %d P(%.3f %.3f %.3f) h %.2f w %.2f: got %d t %.4f oracle [%.4f, %.4f]\n", models[e].tag, variant, P[0], P[1], P[2], h, w, got, got ? hit.t : 0.0, lo, hi);
                    if (getenv("OBJFEAT_DEBUG")) { oracle_depth(Pd, h, w, 0.0); fprintf(stderr, "  oracle: %s\n", why); }
                    if (getenv("OBJFEAT_DEBUG") && got) for (int pi = 0; pi < poly_count; pi++) {
                        const poly_t *pp = &polys[pi];
                        double dn = fabs(pp->nrm[0] - hit.plane.n[0]) + fabs(pp->nrm[1] - hit.plane.n[1]) + fabs(pp->nrm[2] - hit.plane.n[2]);
                        if (dn < 0.02) {
                            double q[3] = { Pd[0], Pd[1], Pd[2] };
                            if (h > 0 && pp->nrm[2] < 0) q[2] += h;
                            double dd = dot(q, pp->nrm) - pp->d, on[3] = { q[0] - pp->nrm[0] * dd, q[1] - pp->nrm[1] * dd, q[2] - pp->nrm[2] * dd };
                            fprintf(stderr, "  poly %d n=%d nrm(%.3f %.3f %.3f) dd %.4f inside(grow) %d inside(shrink) %d inside(0) %d\n", pi, pp->n, pp->nrm[0], pp->nrm[1], pp->nrm[2], dd, inside_convex(pp, on, 1e-3), inside_convex(pp, on, -1e-3), inside_convex(pp, on, 0.0));
                        }
                    }
                    if (getenv("OBJFEAT_DEBUG") && got) fprintf(stderr, "  hit plane n(%.3f %.3f %.3f) d %.3f flags %d\n", hit.plane.n[0], hit.plane.n[1], hit.plane.n[2], hit.plane.d, hit.flags);
                }
                if (agree && got && lo > 0.01 && hi - lo < 4.0e-3) { double d = fabs(hit.t - 0.5 * (lo + hi)); if (d > worst) worst = d; }
            }
        }
    }
    CHECK(bad == 0, "%ld of %ld samples disagree with the polygon oracle", bad, compared);
    CHECK(hit_agree > compared / 50, "only %ld of %ld samples were inside a feature (the sampling is vacuous)", hit_agree, compared);
    printf("samples %ld models %d agree_inside %ld near_edge_cap_skipped %ld worst_depth_error %.6f\n", compared, models_run, hit_agree, capped, worst);

    /* hidden, ignored, and the solid test, on the first model with parts */
    for (uint32_t e = 0; e < model_count; e++) {
        if (!models[e].count) continue;
        float r[9], pos[3] = { 30, 30, 800 };
        rotation(0.7f, 0.0f, 0.0f, r);
        objcoll_clear();
        int inst = objcoll_add((int)e, pos, r, 1.0f, 3);
        objcoll_build();
        float mid[3] = { pos[0] + (models[e].lo[0] + models[e].hi[0]) * 0.5f * cosf(0.7f) - (models[e].lo[1] + models[e].hi[1]) * 0.5f * sinf(0.7f),
                         pos[1] + (models[e].lo[0] + models[e].hi[0]) * 0.5f * sinf(0.7f) + (models[e].lo[1] + models[e].hi[1]) * 0.5f * cosf(0.7f),
                         pos[2] + (models[e].lo[2] + models[e].hi[2]) * 0.5f };
        bipmove_object_t out[BIPMOVE_MAX_OBJECT_PARTS];
        CHECK(objcoll_gather(NULL, mid, 0.3f, -1, out, BIPMOVE_MAX_OBJECT_PARTS) >= 1, "the model's middle gathers its parts");
        CHECK(objcoll_gather(NULL, mid, 0.3f, inst, out, BIPMOVE_MAX_OBJECT_PARTS) == 0, "the ignored object is not gathered");
        objcoll_set_hidden(inst, 1);
        CHECK(objcoll_gather(NULL, mid, 0.3f, -1, out, BIPMOVE_MAX_OBJECT_PARTS) == 0, "a hidden object is not gathered");
        objcoll_set_hidden(inst, 0);
        float far_away[3] = { mid[0] + 50.0f, mid[1], mid[2] };
        CHECK(objcoll_gather(NULL, far_away, 0.3f, -1, out, BIPMOVE_MAX_OBJECT_PARTS) == 0, "a far sphere gathers nothing");
        /* matrices: node -> world -> node is the identity, and the scale is reported */
        int n = objcoll_gather(NULL, mid, 0.3f, -1, out, BIPMOVE_MAX_OBJECT_PARTS);
        for (int i = 0; i < n; i++) {
            float p[3] = { 0.3f, -0.2f, 0.9f }, w[3], back[3];
            for (int a = 0; a < 3; a++) w[a] = out[i].to_world[a * 4] * p[0] + out[i].to_world[a * 4 + 1] * p[1] + out[i].to_world[a * 4 + 2] * p[2] + out[i].to_world[a * 4 + 3];
            for (int a = 0; a < 3; a++) back[a] = out[i].to_node[a * 4] * w[0] + out[i].to_node[a * 4 + 1] * w[1] + out[i].to_node[a * 4 + 2] * w[2] + out[i].to_node[a * 4 + 3];
            CHECK(fabsf(back[0] - p[0]) < 2e-3f && fabsf(back[1] - p[1]) < 2e-3f && fabsf(back[2] - p[2]) < 2e-3f && out[i].scale == 1.0f, "to_node . to_world is the identity");
        }
        bipmove_set_ignore_object(inst);
        bipmove_hit_t hit;
        float probe[3] = { mid[0], mid[1], pos[2] + models[e].lo[2] + 0.05f };
        int solid_with = bipmove_objects_point_solid(mid);
        bipmove_set_ignore_object(-1);
        CHECK(!solid_with, "the ignored object is not solid");
        (void)hit; (void)probe;
        break;
    }
    printf("failed %d\n", failed);
    return failed ? 1 : 0;
}
