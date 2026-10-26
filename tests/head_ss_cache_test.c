/* The FOGGY HILL soft limbs' pack cache on the host (src/head_ss_cache.h, the code level.c head_ss_node_pack and head_ss_part_vertices run): every vertex
 * of a part walked as the game walks it (runs of one node's single-bone vertices cut at HEAD_SS_RUN and at a blend, a blended vertex on its pair's capsule
 * pack, an out of range node on every column), its pack taken from the game's cache, and its darkness compared with the every-column result
 * (sh4dow_strength) within 2e-4 and 1/255 of the colour. Build with -DHEAD_SS_PACKS=1 / 3 to force eviction on every few lookups.
 *   - with no pak: a synthetic skeleton (blends, long runs, out of range ids, more keys than slots), always.
 *   - with paks (assets_build/disc/<map>/models.pak): every skinned model, two lights, and the builds a character-frame takes:
 *     ALL every part of the model (an upper bound: every LOD and permutation at once), TIER <n> what draw_regions draws in gameplay at OBJECT DETAIL n
 *     (each region's first permutation, the near geometry through model_tier.h, opaque parts then the rest), FAR the far geometry (lod1).
 * Usage: head_ss_cache_test [models.pak ...]. Any mismatch or a cache inconsistency: exit 1. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "model_bounds.h"
#include "model_tier.h"
#include "sh4dow_dc.h"
#include "head_ss_cache.h"

#define COLUMNS 14                /* level.c HEAD_SS_MAX */
#define HERO_FIXED 5
#define LIMB_MIN_RADIUS 0.02f     /* shadow_volume.h SV_LIMB_MIN_RADIUS */
static const uint8_t hero_nodes[HERO_FIXED] = { 12, 9, 6, 13, 14 };   /* level.c sv_four_limbs */

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

typedef struct {
    const float *node_c, *node_r;
    unsigned nodes;
    sh4dow_frame_t frame;
    sh4dow_axes_t axes;
    head_ss_cache_t cache;
    sh4dow_packed_t pack[HEAD_SS_PACKS];
    uint16_t built_for[HEAD_SS_PACKS];   /* the test's own record of whose pack each slot holds: a hit on another key's slot is a cache error */
    uint64_t built;
    float ball[HEAD_SS_NODE_MAX][4];
    unsigned long lookups, builds, verts, mismatch, bad_cache;
    double worst;
    uint8_t seen[65536 / 8];
    unsigned distinct;
} walk_t;

/* level.c head_ss_node_ball in the bind pose: the node sphere with model_bounds.h's guard */
static const float *node_ball(walk_t *w, unsigned n) {
    float *b = w->ball[n];
    if (!((w->built >> n) & 1u)) {
        const float *c = &w->node_c[n * 3];
        w->built |= 1ull << n;
        sh4dow_project(&w->frame, c[0], c[1], c[2], b);
        b[3] = w->node_r[n] * MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS + 2.0f * MODEL_BOUNDS_EPS_MAG * (fabsf(c[0]) + fabsf(c[1]) + fabsf(c[2]));
    }
    return b;
}
/* level.c head_ss_node_pack */
static const sh4dow_packed_t *node_pack(walk_t *w, unsigned n, unsigned n1) {
    const uint16_t key = (uint16_t)(n << 8 | n1);
    const int hit = head_ss_cache_find(&w->cache, n, n1);
    w->lookups++;
    if (!(w->seen[key >> 3] >> (key & 7) & 1)) { w->seen[key >> 3] |= (uint8_t)(1u << (key & 7)); w->distinct++; }
    if (hit >= 0) {
        if (w->built_for[hit] != key) w->bad_cache++;
        return &w->pack[hit];
    }
    const unsigned s = head_ss_cache_take(&w->cache, n, n1);
    if (head_ss_cache_find(&w->cache, n, n1) != (int)s) w->bad_cache++;   /* a key just taken is found at its slot */
    w->built_for[s] = key;
    sh4dow_packed_t *pk = &w->pack[s];
    const float *a = node_ball(w, n);
    if (n1 == HEAD_SS_NODE_KEY) {
        if (w->node_r[n] >= 0.0f) sh4dow_ball_pack(&w->frame, a[0], a[1], a[2], a[3], n, pk);
        else pk->count = pk->full = pk->solid = 0;
    } else {
        const float *b = node_ball(w, n1);
        sh4dow_capsule_pack(&w->frame, a, a[3], b, b[3], n, pk);
    }
    w->builds++;
    return pk;
}
static void check(walk_t *w, const uint8_t *vb, float dark) {
    float pos[3];
    memcpy(pos, vb, 12);
    const float ref = sh4dow_strength(&w->frame, &w->axes, pos[0], pos[1], pos[2], vb[20]);
    const float d = fabsf(dark - ref);
    const float cd = fabsf(floorf((1.0f - w->frame.dark * dark) * 255.0f + 0.5f) - floorf((1.0f - w->frame.dark * ref) * 255.0f + 0.5f));
    if (d > w->worst) w->worst = d;
    if (d > 2e-4f || cd > 1.0f) w->mismatch++;
    w->verts++;
}
/* level.c head_ss_part_vertices' walk over one part's vertex records (24 B each, positions in the bind pose) */
static void walk_part(walk_t *w, const uint8_t *src, uint32_t count) {
    static float xyz[HEAD_SS_RUN * 3], dark[HEAD_SS_RUN];
    for (uint32_t i = 0; i < count;) {
        const uint8_t *vb = src + i * 24;
        const unsigned n0 = vb[20], n1 = vb[21];
        if (n0 < w->nodes && !head_ss_blended(vb, w->nodes)) {
            const uint32_t j = head_ss_run_end(src, i, count, w->nodes, n0);
            if (j - i > HEAD_SS_RUN || j <= i) { w->bad_cache++; return; }
            const sh4dow_packed_t *pk = node_pack(w, n0, HEAD_SS_NODE_KEY);
            for (uint32_t k = i; k < j; k++) {
                memcpy(&xyz[(k - i) * 3], src + k * 24, 12);
                if (src[k * 24 + 20] != n0 || head_ss_blended(src + k * 24, w->nodes)) w->bad_cache++;   /* a run holds only n0's single-bone vertices */
            }
            if (pk->count) sh4dow_strength_packed_n(&w->frame, pk, xyz, 12, dark, j - i);
            else for (uint32_t k = 0; k < j - i; k++) dark[k] = 0.0f;
            for (uint32_t k = i; k < j; k++) check(w, src + k * 24, dark[k - i]);
            i = j;
            continue;
        }
        float pos[3], q[3], d;
        memcpy(pos, vb, 12);
        sh4dow_project(&w->frame, pos[0], pos[1], pos[2], q);
        if (n0 < w->nodes) {
            const sh4dow_packed_t *pk = node_pack(w, n0, n1);
            d = pk->count ? sh4dow_strength_packed(pk, q[0], q[1], q[2]) : 0.0f;
        } else d = sh4dow_strength_rel(&w->frame, q[0], q[1], q[2], n0);
        check(w, vb, d);
        i++;
    }
}
static int walk_begin(walk_t *w, const sh4dow_limb_t *limbs, unsigned nl, const float dir[3]) {
    if (sh4dow_prepare(&w->frame, NULL, limbs, nl, dir) <= 0) return 0;
    w->axes = sh4dow_axes(&w->frame);
    head_ss_cache_reset(&w->cache);
    memset(w->built_for, 0xFF, sizeof w->built_for);
    w->built = 0;
    memset(w->seen, 0, sizeof w->seen);
    w->distinct = 0;
    w->lookups = w->builds = 0;
    return 1;
}

/* shadow_volume.c sv_pick_nodes and level.c head_ss_prepare's pick (as tests/sh4dow_census.c) */
static unsigned pick_columns(const float *node_r, unsigned nodes, int hero, uint8_t *pick) {
    unsigned count = 0, fixed, cap, i, n;
    if (hero) for (i = 0; i < HERO_FIXED; i++) if (hero_nodes[i] < nodes && node_r[hero_nodes[i]] > 0.0f) pick[count++] = hero_nodes[i];
    fixed = count;
    for (cap = COLUMNS; fixed < COLUMNS && cap > 0; cap--) {
        uint8_t keep[256] = { 0 }, big[COLUMNS];
        unsigned nb = 0, got = 0, total = fixed;
        while (got < cap) {
            int best = -1;
            for (n = 0; n < nodes; n++) if (!keep[n] && node_r[n] >= LIMB_MIN_RADIUS && (best < 0 || node_r[n] > node_r[best])) best = (int)n;
            if (best < 0) break;
            keep[best] = 1;
            got++;
        }
        for (n = 0; n < nodes; n++) if (keep[n]) big[nb++] = (uint8_t)n;
        for (i = 0; i < nb; i++) {
            unsigned k = 0;
            while (k < fixed && pick[k] != big[i]) k++;
            if (k == fixed) pick[total++] = big[i];
        }
        if (total <= COLUMNS) { count = total; break; }
    }
    return count;
}

#define MODES 6   /* ALL, TIER 0..3, FAR */
static const char *mode_name[MODES] = { "ALL", "TIER 0 (Performance)", "TIER 1 (Balanced)", "TIER 2 (Fidelity)", "TIER 3 (Xtreme)", "FAR" };
typedef struct { unsigned long frames, builds, lookups, distinct, distinct_max, verts; } tally_t;
static tally_t tally[MODES];
static walk_t W;
static unsigned long total_mismatch, total_bad, total_verts;
static double total_worst;

static void finish(int mode) {
    tally_t *t = &tally[mode];
    if (!W.lookups) return;
    t->frames++; t->builds += W.builds; t->lookups += W.lookups; t->distinct += W.distinct;
    if (W.distinct > t->distinct_max) t->distinct_max = W.distinct;
}

/* One model blob: ALL, then what draw_regions draws (variant 0) per tier and far */
static void model(const uint8_t *m, uint32_t sz) {
    static const float lights[2][3] = { { 0.0f, 0.0f, -1.0f }, { 0.6f, 0.0f, -0.8f } };
    const unsigned nodes = rd16(m + 4), regions = rd16(m + 8), perms = rd16(m + 10), shaders = rd16(m + 12), geoms = rd16(m + 14), parts = rd16(m + 16);
    uint32_t off[9];
    for (int i = 0; i < 9; i++) off[i] = rd32(m + 36 + 4 * i);
    if (off[7] > sz || off[8] > sz || off[8] < off[7] || off[6] + (size_t)parts * 40 > sz) return;
    const uint32_t vcount = (off[8] - off[7]) / 24;
    if (!nodes || nodes > MODEL_BOUNDS_MAX_NODES || vcount < 300 || nodes < 10) return;
    float *nc = calloc(nodes * 3, sizeof(float)), *nr = calloc(nodes, sizeof(float));
    uint64_t *pn = calloc(parts, sizeof(uint64_t));
    if (!model_bounds_build(m + off[7], vcount, m + off[6], parts, nodes, nc, nr, pn)) { free(nc); free(nr); free(pn); return; }
    const model_tier_t tier = model_tier_table(m, sz, perms);
    uint8_t pick[COLUMNS + HERO_FIXED];
    sh4dow_limb_t limbs[COLUMNS];
    const int hero = nodes > 14;
    const unsigned cols = pick_columns(nr, nodes, hero, pick);
    for (unsigned i = 0; i < cols; i++) {
        const unsigned k = pick[i];
        memcpy(limbs[i].position, &nc[k * 3], 12);
        limbs[i].radius = nr[k];
        limbs[i].bone = (uint8_t)k;
        limbs[i].flags = !hero ? 0u : k == 12 ? SH4DOW_LIMB_HEAD : k == 9 ? SH4DOW_LIMB_NECK : 0u;
    }
    W.node_c = nc; W.node_r = nr; W.nodes = nodes;
    for (int l = 0; l < 2; l++)
        for (int mode = 0; mode < MODES; mode++) {
            if (!walk_begin(&W, limbs, cols, lights[l])) break;
            if (mode == 0) {
                for (unsigned p = 0; p < parts; p++) {
                    const uint32_t first = rd32(m + off[6] + p * 40 + 4), count = rd32(m + off[6] + p * 40 + 8);
                    if (first <= vcount && count <= vcount - first) walk_part(&W, m + off[7] + (size_t)first * 24, count);
                }
            } else for (int pass = 0; pass < 2; pass++)   /* draw_regions: the opaque pass, then the translucent one */
                for (unsigned r = 0; r < regions; r++) {
                    const unsigned first_perm = rd16(m + off[1] + r * 40 + 32), perm_count = rd16(m + off[1] + r * 40 + 34);
                    if (!perm_count || first_perm >= perms) continue;
                    const int lod = mode == MODES - 1;
                    const int16_t g0 = (int16_t)rd16(m + off[2] + first_perm * 48 + 32 + 2 * lod), g1 = (int16_t)rd16(m + off[2] + first_perm * 48 + 32 + 2 * (1 - lod));
                    int g = g0 >= 0 ? g0 : g1;
                    if (!lod) g = model_tier_geom(&tier, first_perm, (unsigned)(mode - 1), g, geoms);
                    if (g < 0 || g >= (int)geoms) continue;
                    const unsigned fp = rd16(m + off[5] + g * 8), pc = rd16(m + off[5] + g * 8 + 2);
                    for (unsigned q = 0; q < pc && fp + q < parts; q++) {
                        const uint8_t *part = m + off[6] + (fp + q) * 40;
                        const int16_t sh = (int16_t)rd16(part);
                        if (sh < 0 || sh >= (int)shaders || (rd16(part + 2) & 0x8000u)) continue;   /* gameplay: no PART_CINEMATIC_ONLY */
                        if ((rd16(m + off[4] + sh * 16 + 6) != 0) != pass) continue;
                        const uint32_t first = rd32(part + 4), count = rd32(part + 8);
                        if (first <= vcount && count <= vcount - first) walk_part(&W, m + off[7] + (size_t)first * 24, count);
                    }
                }
            finish(mode);
        }
    free(nc); free(nr); free(pn);
}

/* No pak: a synthetic skeleton of 20 nodes in a line, each vertex near its node, runs longer than HEAD_SS_RUN, blends between neighbours and across
 * the line (more pair keys than slots), and out of range node ids. */
static void synthetic(void) {
    enum { NODES = 20, VERTS = 3000 };
    static float nc[NODES * 3], nr[NODES];
    static uint8_t vb[VERTS * 24];
    sh4dow_limb_t limbs[COLUMNS];
    uint32_t seed = 12345u;
    for (unsigned n = 0; n < NODES; n++) { nc[n * 3] = 0.05f * (float)(n % 5); nc[n * 3 + 1] = 0.03f * (float)(n / 5); nc[n * 3 + 2] = 0.6f - 0.03f * (float)n; nr[n] = 0.04f + 0.005f * (float)(n % 3); }
    nr[NODES - 1] = -1.0f;   /* a node no vertex uses */
    for (unsigned v = 0; v < VERTS; v++) {
        uint8_t *b = &vb[v * 24];
        seed = seed * 1103515245u + 12345u;
        const unsigned n0 = (v / 150) % (NODES - 1), kind = (seed >> 16) % 10;
        float p[3];
        for (int a = 0; a < 3; a++) { seed = seed * 1103515245u + 12345u; p[a] = nc[n0 * 3 + a] + nr[n0] * 0.5f * ((float)((seed >> 16) & 0xFF) / 255.0f - 0.5f); }
        memcpy(b, p, 12);
        b[20] = (uint8_t)n0; b[21] = (uint8_t)n0;
        uint16_t w = 32767;
        if (kind == 0) { b[21] = (uint8_t)((n0 + 1 + (seed >> 8) % 7) % (NODES - 1)); w = 16000; }   /* a blend */
        if (kind == 1 && v % 97 == 0) b[20] = 200;   /* an out of range id */
        memcpy(b + 22, &w, 2);
    }
    for (unsigned i = 0; i < COLUMNS; i++) { memcpy(limbs[i].position, &nc[i * 3], 12); limbs[i].radius = nr[i] > 0 ? nr[i] : 0.03f; limbs[i].bone = (uint8_t)i; limbs[i].flags = 0; }
    static const float dir[3] = { 0.3f, 0.1f, -0.9f };
    W.node_c = nc; W.node_r = nr; W.nodes = NODES;
    if (walk_begin(&W, limbs, COLUMNS, dir)) { walk_part(&W, vb, VERTS / 2); walk_part(&W, vb + (VERTS / 2) * 24, VERTS / 2); }
    printf("SYNTHETIC verts %lu lookups %lu builds %lu distinct %u mismatches %lu worst %.6f cache errors %lu\n", W.verts, W.lookups, W.builds, W.distinct, W.mismatch, W.worst, W.bad_cache);
}

int main(int argc, char **argv) {
    printf("HEAD_SS_PACKS %d SH4DOW_COLUMN_MAX %d pack %u B\n", HEAD_SS_PACKS, SH4DOW_COLUMN_MAX, (unsigned)sizeof(sh4dow_packed_t));
    synthetic();
    total_mismatch = W.mismatch; total_bad = W.bad_cache; total_verts = W.verts; total_worst = W.worst;
    W.verts = W.mismatch = W.bad_cache = 0; W.worst = 0.0;
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) { printf("head_ss_cache_test: cannot open %s\n", argv[a]); continue; }
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc((size_t)size);
        if (!d || fread(d, 1, (size_t)size, f) != (size_t)size) { fclose(f); free(d); return 1; }
        fclose(f);
        if (size >= 8 && !memcmp(d, "DCMP", 4))
            for (uint32_t i = 0, n = rd32(d + 4); i < n; i++) {
                const uint32_t o = rd32(d + 12 + 12 * i), sz = rd32(d + 16 + 12 * i);
                if ((size_t)o + sz <= (size_t)size && sz >= 96 && !memcmp(d + o, "DCMD", 4)) model(d + o, sz);
            }
        free(d);
    }
    if (W.verts) {
        for (int k = 0; k < MODES; k++)
            if (tally[k].frames)
                printf("FRAMES %-22s %5lu character-frames: builds %.1f, keys %.1f (most %lu), lookups %.1f a character-frame\n", mode_name[k], tally[k].frames,
                       (double)tally[k].builds / tally[k].frames, (double)tally[k].distinct / tally[k].frames, tally[k].distinct_max, (double)tally[k].lookups / tally[k].frames);
        printf("PAKS verts %lu mismatches %lu worst %.6f cache errors %lu\n", W.verts, W.mismatch, W.worst, W.bad_cache);
    }
    total_mismatch += W.mismatch; total_bad += W.bad_cache; total_verts += W.verts;
    if (W.worst > total_worst) total_worst = W.worst;
    printf("TOTAL verts %lu mismatches %lu worst %.6f cache errors %lu\n", total_verts, total_mismatch, total_worst, total_bad);
    return total_mismatch || total_bad ? 1 : 0;
}
