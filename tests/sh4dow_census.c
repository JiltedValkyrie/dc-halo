/* FOGGY HILL census on the shipped models (host, docs/PERF_NOTES.md "FOGGY HILL fast path"): for every skinned model of a models.pak (DCMP of
 * DCMD blobs, tools/assets/convert_models.py), in the bind pose, the columns head_ss_prepare would pick (the hero's five fixed nodes when the skeleton
 * has more than 14 nodes, then the largest spheres, 14 in all: level.c head_ss_prepare, shadow_volume.c sv_pick_nodes), a light straight down and one
 * leaning 37 degrees, and every vertex of every part:
 *   - the ball-list strength (sh4dow_ball_columns from model_bounds.h's node sphere, sh4dow_strength_list) must equal the generic strength
 *     (sh4dow_strength) within 2e-4 and within 1/255 of the colour (a two-bone blended vertex takes the generic path, as level.c does);
 *   - the census: how many columns the old loop visited (every column), the sorted loop (the columns above the vertex), the list loop (its
 *     iterations), how many vertices have an empty list, the blended share, the darkened share, and the SH-4 cycle model of docs/PERF_NOTES.md.
 *   - the packed lists the game uses since 2026-10-25 (sh4dow_ball_pack / sh4dow_capsule_pack, sh4dow_strength_packed, sh4dow_strength_packed_n): against the
 *     generic strength (the same 2e-4 / 1/255 bound) AND against the old list loop it replaced (old-vs-packed: the same bound), the pack's count against the
 *     old list's, empty and solid packs counted;
 *   - with --bench first: host timings of the old list loop, the packed per-vertex loop and the packed run loop over the rigid vertices (the lists and packs
 *     built before the clock starts; a PC, not an SH-4: only the ratio means anything, and the SH-4 one is the VERBOSE FOGGY row's).
 * Usage: sh4dow_census [--bench] <models.pak> [...]. No pak: exit 0 with a note (the Python test skips). Any mismatch: exit 1. */
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "model_bounds.h"
#include "sh4dow_dc.h"

#define HERO_FIXED 5
#define COLUMNS 14
#define LIMB_MIN_RADIUS 0.02f   /* shadow_volume.h SV_LIMB_MIN_RADIUS */
static const uint8_t hero_nodes[HERO_FIXED] = { 12, 9, 6, 13, 14 };   /* level.c sv_four_limbs */

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

/* shadow_volume.c sv_pick_nodes: the cap largest spheres, by node index */
static unsigned pick_nodes(const float *radius, unsigned nodes, unsigned cap, uint8_t *out) {
    uint8_t keep[256] = { 0 };
    unsigned count = 0, k = 0, n;
    if (nodes > 256) nodes = 256;
    while (count < cap) {
        int best = -1;
        for (n = 0; n < nodes; n++)
            if (!keep[n] && radius[n] >= LIMB_MIN_RADIUS && (best < 0 || radius[n] > radius[best])) best = (int)n;
        if (best < 0) break;
        keep[best] = 1;
        count++;
    }
    for (n = 0; n < nodes; n++) if (keep[n]) out[k++] = (uint8_t)n;
    return k;
}

/* level.c head_ss_prepare's pick: the fixed hero nodes (nodes > 14), then the largest spheres, `want` in all */
static unsigned pick_columns(const float *node_r, unsigned nodes, int hero, unsigned want, uint8_t *pick) {
    unsigned count = 0, fixed, cap, i;
    if (hero) for (i = 0; i < HERO_FIXED; i++) if (hero_nodes[i] < nodes && node_r[hero_nodes[i]] > 0.0f) pick[count++] = hero_nodes[i];
    fixed = count;
    for (cap = want; fixed < want && cap > 0; cap--) {
        uint8_t big[COLUMNS];
        const unsigned nb = pick_nodes(node_r, nodes, cap, big);
        unsigned total = fixed;
        for (i = 0; i < nb; i++) {
            unsigned k = 0;
            while (k < fixed && pick[k] != big[i]) k++;
            if (k == fixed) pick[total++] = big[i];
        }
        if (total <= want) { count = total; break; }
    }
    return count;
}

/* The counted copies of the three loops (the real ones are inline in sh4dow_dc.h and are what the equivalence check calls). */
static unsigned visits_old(const sh4dow_frame_t *f) { return (unsigned)f->count; }   /* the loop before the sort: every column, every vertex */
static unsigned visits_sorted(const sh4dow_frame_t *f, float vt) {
    unsigned n = 0;
    int j;
    if (vt <= f->first || vt >= f->last) return 0;
    for (j = 0; j < f->count; j++) { if (vt - f->column[j].t0 <= 0.0f) break; n++; }
    return n;
}
static unsigned visits_list(const sh4dow_frame_t *f, float vt, float vu, float vw, const uint8_t *list, unsigned n) {
    const float vv = vu * vu + vw * vw;
    float dark = 0.0f;
    unsigned k, it = 0;
    for (k = 0; k < n; k++) {
        const unsigned e = list[k];
        const sh4dow_disc_t *d = &f->disc[e & SH4DOW_LIST_INDEX];
        const float r = d->c[0] * vu + d->c[1] * vw + d->c[2] * vv + d->c[3];
        it++;
        if (r >= 0.0f) continue;
        if (!(e & SH4DOW_LIST_FULL)) {
            const float t = vt - f->t0r[e & SH4DOW_LIST_INDEX];
            if (t <= 0.0f) break;
            if (t >= f->length) continue;
        }
        if (r <= d->core) dark = 1.0f;
        if (dark >= 1.0f) break;
    }
    return it;
}

typedef struct {
    unsigned verts, blended, empty, darkened, mismatch;
    double v_old, v_sorted, v_list, listed, worst;
    double cyc_old, cyc_sorted, cyc_new;
    unsigned pk_mismatch, ovp_mismatch, pk_count_off, pk_empty, pk_solid, pk_built;
    double pk_worst, ovp_worst;
    double t_list, t_packed, t_packed_n;   /* --bench: seconds */
} census_t;
static int bench;

static double now_s(void) { return (double)clock() / (double)CLOCKS_PER_SEC; }

/* --bench: the rigid vertices of the model, each node's old list and its pack built first, then each loop timed over all of them, repeated */
#define BENCH_REPS 40
static void bench_model(const uint8_t *d, const uint32_t *off, unsigned parts, unsigned nodes, uint32_t vcount, const float *node_c, const float *node_r,
                        const sh4dow_frame_t *frame, census_t *c) {
    static uint8_t list[MODEL_BOUNDS_MAX_NODES][SH4DOW_COLUMN_MAX];
    static unsigned nlist[MODEL_BOUNDS_MAX_NODES];
    static sh4dow_packed_t pk[MODEL_BOUNDS_MAX_NODES];
    float *pos = malloc((size_t)vcount * 12), *q = malloc((size_t)vcount * 12), *out = malloc((size_t)vcount * 4);
    uint8_t *node = malloc(vcount);
    unsigned n, rv = 0, rep;
    uint32_t p, v;
    volatile float sink = 0.0f;
    double t;
    for (n = 0; n < nodes; n++) {
        float cp[3];
        const float r = node_r[n] * MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS + 2.0f * MODEL_BOUNDS_EPS_MAG * (fabsf(node_c[n * 3]) + fabsf(node_c[n * 3 + 1]) + fabsf(node_c[n * 3 + 2]));
        sh4dow_project(frame, node_c[n * 3], node_c[n * 3 + 1], node_c[n * 3 + 2], cp);
        nlist[n] = sh4dow_ball_columns(frame, cp[0], cp[1], cp[2], r, n, list[n]);
        sh4dow_ball_pack(frame, cp[0], cp[1], cp[2], r, n, &pk[n]);
    }
    for (p = 0; p < parts; p++) {   /* the rigid vertices in part order (grouped by node as the game draws them) */
        const uint32_t first = rd32(d + off[6] + p * 40 + 4), count = rd32(d + off[6] + p * 40 + 8);
        if (first > vcount || count > vcount - first) continue;
        for (v = first; v < first + count; v++) {
            const uint8_t *vb = d + off[7] + (size_t)v * 24;
            const unsigned n0 = vb[20], n1 = vb[21];
            if (n0 >= nodes || (n1 != n0 && n1 < nodes && rd16(vb + 22) < 32735u)) continue;
            memcpy(&pos[rv * 3], vb, 12);
            sh4dow_project(frame, pos[rv * 3], pos[rv * 3 + 1], pos[rv * 3 + 2], &q[rv * 3]);
            node[rv++] = (uint8_t)n0;
        }
    }
    t = now_s();
    for (rep = 0; rep < BENCH_REPS; rep++)
        for (v = 0; v < rv; v++) if (nlist[node[v]]) sink += sh4dow_strength_list(frame, q[v * 3], q[v * 3 + 1], q[v * 3 + 2], list[node[v]], nlist[node[v]]);
    c->t_list += now_s() - t;
    t = now_s();
    for (rep = 0; rep < BENCH_REPS; rep++)
        for (v = 0; v < rv; v++) if (pk[node[v]].count) sink += sh4dow_strength_packed(&pk[node[v]], q[v * 3], q[v * 3 + 1], q[v * 3 + 2]);
    c->t_packed += now_s() - t;
    t = now_s();
    for (rep = 0; rep < BENCH_REPS; rep++)
        for (v = 0; v < rv;) {   /* runs of one node, as level.c head_ss_part_vertices (the projection is inside the call here) */
            uint32_t j = v + 1;
            while (j < rv && node[j] == node[v] && j - v < 64) j++;
            sh4dow_strength_packed_n(frame, &pk[node[v]], &pos[v * 3], 12, &out[v], j - v);
            sink += out[v];
            v = j;
        }
    c->t_packed_n += now_s() - t;
    (void)sink;
    free(pos); free(q); free(out); free(node);
}

/* SH-4 cycle model (docs/PERF_NOTES.md "FOGGY HILL fast path", estimate): the per vertex fixed cost and the per visited column cost of each loop. */
#define CYC_OLD_FIXED 152.0      /* the measured 544 cycles a vertex at 14 visits, less 14 x 28 */
#define CYC_OLD_VISIT 28.0
#define CYC_SORTED_FIXED 110.0   /* 9 axis reloads, 3 FIPR, first / last, loop set up */
#define CYC_SORTED_VISIT 28.0
#define CYC_NEW_EMPTY 8.0        /* the bone byte, the run compare, the loop */
#define CYC_NEW_FIXED 30.0       /* 3 loads + FTRV (5) + vv (6) + bone / blend checks + loop set up */
#define CYC_NEW_VISIT 10.0       /* 4 loads, FIPR (4), FCMP (2), branch: a FULL reject */
#define CYC_NEW_GENERAL 22.0     /* a general entry: + t, length */
#define CYC_PACK 35.0            /* a darkened vertex: the multiply, pack_rgb, the stores */

static int census_model(const uint8_t *d, uint32_t size, int index, const float dir[3], const char *light, census_t *tot, int verbose) {
    const unsigned nodes = rd16(d + 4), parts = rd16(d + 16);
    uint32_t off[9];
    unsigned i, n, cols;
    uint32_t vcount, p;
    float *node_c, *node_r;
    uint64_t *part_nodes, all;
    sh4dow_limb_t limbs[COLUMNS];
    uint8_t pick[COLUMNS + HERO_FIXED];
    sh4dow_frame_t frame;
    sh4dow_axes_t axes;
    census_t c;
    const int hero = nodes > 14;
    const unsigned want = COLUMNS;
    for (i = 0; i < 9; i++) off[i] = rd32(d + 36 + 4 * i);
    if (off[7] > size || off[8] > size || off[8] < off[7] || off[6] + (size_t)parts * 40 > size) return 0;
    vcount = (off[8] - off[7]) / 24;
    if (!nodes || nodes > MODEL_BOUNDS_MAX_NODES || vcount < 300 || nodes < 10) return 0;
    node_c = calloc(nodes * 3, sizeof(float));
    node_r = calloc(nodes, sizeof(float));
    part_nodes = calloc(parts, sizeof(uint64_t));
    all = model_bounds_build(d + off[7], vcount, d + off[6], parts, nodes, node_c, node_r, part_nodes);
    if (!all) { free(node_c); free(node_r); free(part_nodes); return 0; }
    cols = pick_columns(node_r, nodes, hero, want, pick);
    for (i = 0; i < cols; i++) {
        const unsigned k = pick[i];
        limbs[i].position[0] = node_c[k * 3]; limbs[i].position[1] = node_c[k * 3 + 1]; limbs[i].position[2] = node_c[k * 3 + 2];
        limbs[i].radius = node_r[k];
        limbs[i].bone = (uint8_t)k;
        limbs[i].flags = !hero ? 0u : k == 12 ? SH4DOW_LIMB_HEAD : k == 9 ? SH4DOW_LIMB_NECK : 0u;
    }
    if (sh4dow_prepare(&frame, NULL, limbs, cols, dir) <= 0) { free(node_c); free(node_r); free(part_nodes); return 0; }
    axes = sh4dow_axes(&frame);
    memset(&c, 0, sizeof c);
    for (p = 0; p < parts; p++) {
        const uint32_t first = rd32(d + off[6] + p * 40 + 4), count = rd32(d + off[6] + p * 40 + 8);
        unsigned cur = 0xFFFFu, nlist = 0;
        uint8_t list[SH4DOW_COLUMN_MAX];
        sh4dow_packed_t pk;
        uint32_t v;
        pk.count = pk.full = pk.solid = 0;
        if (first > vcount || count > vcount - first) continue;
        for (v = first; v < first + count; v++) {
            const uint8_t *vb = d + off[7] + (size_t)v * 24;
            float pos[3], q[3], vt, a, b, ca, cb;
            unsigned n0 = vb[20], n1 = vb[21];
            const int blended = n1 != n0 && n1 < nodes && rd16(vb + 22) < 32735u;
            memcpy(pos, vb, 12);
            if (n0 >= nodes) n0 = 0;
            vt = pos[0] * frame.dir[0] + pos[1] * frame.dir[1] + pos[2] * frame.dir[2];
            sh4dow_project(&frame, pos[0], pos[1], pos[2], q);
            a = sh4dow_strength(&frame, &axes, pos[0], pos[1], pos[2], vb[20]);
            c.verts++;
            c.v_old += visits_old(&frame);
            c.v_sorted += visits_sorted(&frame, vt);
            c.cyc_old += CYC_OLD_FIXED + CYC_OLD_VISIT * visits_old(&frame) + (a > 0.0f ? CYC_PACK : 0.0);
            c.cyc_sorted += CYC_SORTED_FIXED + CYC_SORTED_VISIT * visits_sorted(&frame, vt) + (a > 0.0f ? CYC_PACK : 0.0);
            if (a > 0.0f) c.darkened++;
            if (vb[20] >= nodes) {   /* an out of range node id: the generic path, as level.c */
                c.cyc_new += CYC_SORTED_FIXED - 60.0 + CYC_SORTED_VISIT * visits_sorted(&frame, vt) + (a > 0.0f ? CYC_PACK : 0.0);   /* FTRV, no axis reloads */
                continue;
            }
            if (blended) {   /* level.c: the pair's capsule list (the hull of the two node balls), cached per pair; counted here as a list of its own */
                float ca0[3], cb1[3];
                const float r0 = node_r[n0] * MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS + 2.0f * MODEL_BOUNDS_EPS_MAG * (fabsf(node_c[n0 * 3]) + fabsf(node_c[n0 * 3 + 1]) + fabsf(node_c[n0 * 3 + 2]));
                const float r1 = node_r[n1] * MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS + 2.0f * MODEL_BOUNDS_EPS_MAG * (fabsf(node_c[n1 * 3]) + fabsf(node_c[n1 * 3 + 1]) + fabsf(node_c[n1 * 3 + 2]));
                sh4dow_project(&frame, node_c[n0 * 3], node_c[n0 * 3 + 1], node_c[n0 * 3 + 2], ca0);
                sh4dow_project(&frame, node_c[n1 * 3], node_c[n1 * 3 + 1], node_c[n1 * 3 + 2], cb1);
                nlist = sh4dow_capsule_columns(&frame, ca0, r0, cb1, r1, n0, list);
                sh4dow_capsule_pack(&frame, ca0, r0, cb1, r1, n0, &pk);   /* level.c: the pair's capsule pack */
                c.pk_built++;
                cur = 0xFFFFu;   /* the rigid list is rebuilt on the next rigid vertex (level.c keeps both; the count here is of visits, not builds) */
                c.blended++;
                c.cyc_new += 10.0;   /* the pair lookup */
            } else if (n0 != cur) {
                float cp[3];
                const float r = node_r[n0] * MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS +
                                2.0f * MODEL_BOUNDS_EPS_MAG * (fabsf(node_c[n0 * 3]) + fabsf(node_c[n0 * 3 + 1]) + fabsf(node_c[n0 * 3 + 2]));
                cur = n0;
                sh4dow_project(&frame, node_c[n0 * 3], node_c[n0 * 3 + 1], node_c[n0 * 3 + 2], cp);
                nlist = sh4dow_ball_columns(&frame, cp[0], cp[1], cp[2], r, n0, list);
                sh4dow_ball_pack(&frame, cp[0], cp[1], cp[2], r, n0, &pk);   /* level.c: the node's pack */
                c.pk_built++;
                if (!pk.count) c.pk_empty++;
                if (pk.solid) c.pk_solid++;
            }
            if (pk.count != nlist) c.pk_count_off++;
            {   /* the packed strength (per vertex, and through the run call for a rigid vertex) against the generic one and the old list's */
                float pa = pk.count ? sh4dow_strength_packed(&pk, q[0], q[1], q[2]) : 0.0f, pn = pa, oldb, cpa, cg, cob;
                if (!blended) sh4dow_strength_packed_n(&frame, &pk, pos, 12, &pn, 1);
                oldb = nlist ? sh4dow_strength_list(&frame, q[0], q[1], q[2], list, nlist) : 0.0f;
                cpa = floorf((1.0f - frame.dark * pa) * 255.0f + 0.5f);
                cg = floorf((1.0f - frame.dark * a) * 255.0f + 0.5f);
                cob = floorf((1.0f - frame.dark * oldb) * 255.0f + 0.5f);
                if (fabs(pa - a) > c.pk_worst) c.pk_worst = fabs(pa - a);
                if (fabs(pa - oldb) > c.ovp_worst) c.ovp_worst = fabs(pa - oldb);
                if (fabsf(pa - a) > 2e-4f || fabsf(cpa - cg) > 1.0f || fabsf(pn - pa) > 1e-6f) c.pk_mismatch++;
                if (fabsf(pa - oldb) > 2e-4f || fabsf(cpa - cob) > 1.0f) c.ovp_mismatch++;
            }
            c.listed += nlist;
            if (!nlist) { c.empty++; c.cyc_new += CYC_NEW_EMPTY; if (a > 0.0f) { c.mismatch++; } continue; }
            b = sh4dow_strength_list(&frame, q[0], q[1], q[2], list, nlist);
            {
                unsigned it = visits_list(&frame, q[0], q[1], q[2], list, nlist), k, general = 0;
                for (k = 0; k < it && k < nlist; k++) if (!(list[k] & SH4DOW_LIST_FULL)) general++;
                c.v_list += it;
                c.cyc_new += CYC_NEW_FIXED + CYC_NEW_VISIT * it + (CYC_NEW_GENERAL - CYC_NEW_VISIT) * general + (b > 0.0f ? CYC_PACK : 0.0);
            }
            ca = floorf((1.0f - frame.dark * a) * 255.0f + 0.5f);
            cb = floorf((1.0f - frame.dark * b) * 255.0f + 0.5f);
            if (fabs(a - b) > c.worst) c.worst = fabs(a - b);   /* the largest difference, inside the tolerance or not */
            if (fabsf(a - b) > 2e-4f || fabsf(ca - cb) > 1.0f) c.mismatch++;
        }
    }
    if (bench) bench_model(d, off, parts, nodes, vcount, node_c, node_r, &frame, &c);
    if (verbose)
        printf("model %4d nodes %2u cols %2u verts %6u %s: blended %4.1f%% empty-list %4.1f%% dark %4.1f%% | visits old %5.2f sorted %5.2f list %5.2f (listed %4.2f) | "
               "cycles/vertex old %5.0f sorted %5.0f new %5.0f (%.1fx vs sorted) | mismatches %u worst %.6f\n",
               index, nodes, cols, c.verts, light, 100.0 * c.blended / c.verts, 100.0 * c.empty / c.verts, 100.0 * c.darkened / c.verts,
               c.v_old / c.verts, c.v_sorted / c.verts, c.v_list / c.verts, c.listed / c.verts,
               c.cyc_old / c.verts, c.cyc_sorted / c.verts, c.cyc_new / c.verts, c.cyc_sorted / (c.cyc_new > 0 ? c.cyc_new : 1), c.mismatch, c.worst);
    tot->verts += c.verts; tot->blended += c.blended; tot->empty += c.empty; tot->darkened += c.darkened; tot->mismatch += c.mismatch;
    tot->v_old += c.v_old; tot->v_sorted += c.v_sorted; tot->v_list += c.v_list; tot->listed += c.listed;
    tot->cyc_old += c.cyc_old; tot->cyc_sorted += c.cyc_sorted; tot->cyc_new += c.cyc_new;
    tot->pk_mismatch += c.pk_mismatch; tot->ovp_mismatch += c.ovp_mismatch; tot->pk_count_off += c.pk_count_off; tot->pk_empty += c.pk_empty; tot->pk_solid += c.pk_solid; tot->pk_built += c.pk_built;
    if (c.pk_worst > tot->pk_worst) tot->pk_worst = c.pk_worst;
    if (c.ovp_worst > tot->ovp_worst) tot->ovp_worst = c.ovp_worst;
    tot->t_list += c.t_list; tot->t_packed += c.t_packed; tot->t_packed_n += c.t_packed_n;
    if (c.worst > tot->worst) tot->worst = c.worst;
    free(node_c); free(node_r); free(part_nodes);
    (void)n;
    return 1;
}

int main(int argc, char **argv) {
    static const float lights[2][3] = { { 0.0f, 0.0f, -1.0f }, { 0.6f, 0.0f, -0.8f } };
    static const char *names[2] = { "down", "lean" };
    census_t tot;
    int a, models = 0;
    memset(&tot, 0, sizeof tot);
    if (argc > 1 && !strcmp(argv[1], "--bench")) { bench = 1; argv++; argc--; }
    if (argc < 2) { printf("sh4dow_census: no models.pak given\n"); return 0; }
    for (a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        uint8_t *d;
        long size;
        uint32_t n, i;
        if (!f) { printf("sh4dow_census: cannot open %s\n", argv[a]); continue; }
        fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
        d = malloc((size_t)size);
        if (!d || fread(d, 1, (size_t)size, f) != (size_t)size) { fclose(f); free(d); return 1; }
        fclose(f);
        if (size < 8 || memcmp(d, "DCMP", 4) != 0) { printf("sh4dow_census: %s is not a DCMP pak\n", argv[a]); free(d); continue; }
        n = rd32(d + 4);
        for (i = 0; i < n; i++) {
            const uint32_t idx = rd32(d + 8 + 12 * i), off = rd32(d + 12 + 12 * i), sz = rd32(d + 16 + 12 * i);
            int l;
            if ((size_t)off + sz > (size_t)size || sz < 80 || memcmp(d + off, "DCMD", 4) != 0) continue;
            for (l = 0; l < 2; l++) models += census_model(d + off, sz, (int)idx, lights[l], names[l], &tot, 1);
        }
        free(d);
    }
    if (!tot.verts) { printf("sh4dow_census: no skinned model found\n"); return 0; }
    printf("TOTAL %d model-lights, %u vertices: blended %.1f%% empty-list %.1f%% dark %.1f%% | visits old %.2f sorted %.2f list %.2f | cycles/vertex old %.0f sorted %.0f new %.0f | mismatches %u worst %.6f\n",
           models, tot.verts, 100.0 * tot.blended / tot.verts, 100.0 * tot.empty / tot.verts, 100.0 * tot.darkened / tot.verts,
           tot.v_old / tot.verts, tot.v_sorted / tot.verts, tot.v_list / tot.verts, tot.cyc_old / tot.verts, tot.cyc_sorted / tot.verts, tot.cyc_new / tot.verts,
           tot.mismatch, tot.worst);
    printf("PACKED %u packs (%u empty, %u solid): packed mismatches %u worst %.6f | old-vs-packed mismatches %u worst %.6f | count differs %u\n",
           tot.pk_built, tot.pk_empty, tot.pk_solid, tot.pk_mismatch, tot.pk_worst, tot.ovp_mismatch, tot.ovp_worst, tot.pk_count_off);
    if (bench)
        printf("BENCH host, rigid vertices x %d: list %.1f ms  packed %.1f ms (%.2fx)  packed_n %.1f ms (%.2fx, its projection included)\n", BENCH_REPS,
               tot.t_list * 1e3, tot.t_packed * 1e3, tot.t_list / (tot.t_packed > 0 ? tot.t_packed : 1), tot.t_packed_n * 1e3, tot.t_list / (tot.t_packed_n > 0 ? tot.t_packed_n : 1));
    return tot.mismatch || tot.pk_mismatch || tot.ovp_mismatch || tot.pk_count_off ? 1 : 0;
}
