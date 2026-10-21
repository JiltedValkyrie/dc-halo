/* Differential test of the swept-box prefix descent in src/collision.c trace_tree: the old trace_tree (every point trace starts at the
 * hull root) is kept below as ref_trace_tree and compared field for field (memcmp of fraction, normal, push, material, plus the return
 * value) with the new one on random sphere sweeps over real collision BSPs, and over the baked door models swapped in like
 * coll_model_trace does.   collision_prefix_test <map.dcc> [more.dcc ...] [--pak doorcoll.pak]
 * collision.c is included so the test can reach its statics (the BSP, point_trace, hull) and count hull node visits via COLL_VISIT. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static unsigned long visits;
#define COLL_VISIT() (visits++)
#include "../src/collision.c"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* The trace_tree of the commit before the prefix descent, verbatim apart from the name (point_trace starts at the root). */
static int ref_trace_tree(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->material = COLL_MATERIAL_NONE;
    t->push[0] = t->push[1] = 0;
    if (!nodes)
        return 0;
    static float ring[RING][2];
    static int ring_ready;
    if (!ring_ready) {
        for (int i = 0; i < RING; i++) {
            shz_sincos_t sc = shz_sincosf(i * 6.2831853f / RING);
            ring[i][0] = sc.cos;
            ring[i][1] = sc.sin;
        }
        ring_ready = 1;
    }
    float hx = b[0] - a[0], hy = b[1] - a[1];
    float hlen2 = hx * hx + hy * hy;
    float hinv = hlen2 > 1e-10f ? shz_inv_sqrtf(hlen2) : 0.0f;
    hx *= hinv; hy *= hinv;
    for (int i = 0; i < RING + 2; i++) {
        float o[3] = { 0, 0, 0 };
        if (radius > 0) {
            if (i < RING) {
                o[0] = ring[i][0] * radius;
                o[1] = ring[i][1] * radius;
            } else {
                o[2] = (i == RING ? 1.0f : -1.0f) * radius;
            }
        } else if (i > 0) {
            break;
        }
        float pa[3] = { a[0] + o[0], a[1] + o[1], a[2] + o[2] }, pb[3] = { b[0] + o[0], b[1] + o[1], b[2] + o[2] };
        coll_trace_t pt;
        point_trace(pa, pb, &pt);
        int head_on = pt.normal[0] * hx + pt.normal[1] * hy < HEAD_ON;
        if (pt.fraction < t->fraction && i < RING && hinv != 0.0f && head_on &&
            ring[i][0] * hx + ring[i][1] * hy < SIDE_COS) {
            float so[3] = { o[0] * SIDE_PULL, o[1] * SIDE_PULL, 0 };
            float sa[3] = { a[0] + so[0], a[1] + so[1], a[2] }, sb[3] = { b[0] + so[0], b[1] + so[1], b[2] };
            point_trace(sa, sb, &pt);
            if (pt.fraction < 1.0f && pt.normal[0] * hx + pt.normal[1] * hy < HEAD_ON) {
                pt.push[0] = -ring[i][0];
                pt.push[1] = -ring[i][1];
            }
        }
        if (pt.fraction < t->fraction)
            *t = pt;
    }
    trace_sheets(a, b, radius, t);
    return t->fraction < 1.0f;
}

static uint64_t rng_state = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rng_state ^= rng_state << 13; rng_state ^= rng_state >> 7; rng_state ^= rng_state << 17; return (uint32_t)(rng_state >> 16); }
static float frnd(void) { return (float)(rnd() & 0xFFFFFF) / 16777216.0f; }
static float range(float lo, float hi) { return lo + (hi - lo) * frnd(); }

static unsigned long n_cmp, n_hit, n_solid_start, n_zero, n_graze, n_below_root, n_mismatch, n_flank;
static unsigned long vis_old, vis_new;
static unsigned long long fnv;

static int same(const coll_trace_t *x, const coll_trace_t *y, int hx, int hy) {
    return hx == hy && !memcmp(&x->fraction, &y->fraction, sizeof(float)) && !memcmp(x->normal, y->normal, sizeof(x->normal)) &&
           !memcmp(x->push, y->push, sizeof(x->push)) && x->material == y->material;
}

/* One sweep, old and new. Returns the old trace's fraction. */
static float compare(const float a[3], const float b[3], float radius, coll_trace_t *out) {
    coll_trace_t o, n;
    memset(&o, 0xA5, sizeof o); memset(&n, 0x5A, sizeof n);
    unsigned long v0 = visits;
    int ho = ref_trace_tree(a, b, radius, &o);
    unsigned long v1 = visits;
    int hn = trace_tree(a, b, radius, &n);
    unsigned long v2 = visits;
    vis_old += v1 - v0; vis_new += v2 - v1;
    n_cmp++;
    if (!same(&o, &n, ho, hn)) {
        if (n_mismatch++ < 8)
            printf("MISMATCH a %.6f %.6f %.6f b %.6f %.6f %.6f r %.4f: old f %.9g n %.3f %.3f %.3f push %.2f %.2f mat %u / new f %.9g n %.3f %.3f %.3f push %.2f %.2f mat %u\n",
                   a[0], a[1], a[2], b[0], b[1], b[2], radius, o.fraction, o.normal[0], o.normal[1], o.normal[2], o.push[0], o.push[1], o.material,
                   n.fraction, n.normal[0], n.normal[1], n.normal[2], n.push[0], n.push[1], n.material);
    }
    if (ho) n_hit++;
    if (o.push[0] != 0 || o.push[1] != 0) n_flank++;
    if (trace_prefix(a, b, radius) != 0) n_below_root++;
    uint32_t w[4]; memcpy(w, &o.fraction, 4);
    fnv = (fnv ^ w[0]) * 1099511628211ull;
    if (out) *out = o;
    return o.fraction;
}

static const float radii[] = { 0.0f, 0.0f, 0.2f, 0.2f, 0.2f, 0.2f, 0.05f, 0.35f, 0.5f, 1.0f, -0.3f, 3.0f };
static const float lengths[] = { 0.0f, 0.0f, 1e-6f, 1e-4f, 0.01f, 0.05f, 0.12f, 0.3f, 0.3f, 0.8f, 1.5f, 4.0f, 12.0f, 40.0f };

static void random_dir(float d[3]) {
    switch (rnd() % 6) {
    case 0: d[0] = (rnd() & 1) ? 1.0f : -1.0f; d[1] = d[2] = 0; return;   /* axis aligned: lands on planes and ties */
    case 1: d[1] = (rnd() & 1) ? 1.0f : -1.0f; d[0] = d[2] = 0; return;
    case 2: d[2] = (rnd() & 1) ? 1.0f : -1.0f; d[0] = d[1] = 0; return;
    case 3: { float a = range(0, 6.2831853f); d[0] = cosf(a); d[1] = sinf(a); d[2] = 0; return; }   /* horizontal: the walking case */
    default: {
        float len;
        do { d[0] = range(-1, 1); d[1] = range(-1, 1); d[2] = range(-1, 1); len = d[0] * d[0] + d[1] * d[1] + d[2] * d[2]; } while (len > 1 || len < 1e-4f);
        len = sqrtf(len);
        d[0] /= len; d[1] /= len; d[2] /= len;
    }
    }
}

static void snap(float p[3]) {   /* now and then a multiple of 1/16 wu: sweeps that start exactly on authored planes */
    if (rnd() % 5 == 0) for (int k = 0; k < 3; k++) p[k] = floorf(p[k] * 16.0f + 0.5f) / 16.0f;
}

/* Random sweeps in the box lo..hi. mode 0 free anywhere (a start in solid is allowed: the all_solid path), 1 start in empty space. */
static void run_box(const float lo[3], const float hi[3], unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        float a[3], b[3], d[3];
        int tries = 0;
        int want_empty = rnd() % 4 != 0;
        do {
            for (int k = 0; k < 3; k++) a[k] = range(lo[k], hi[k]);
            snap(a);
        } while (want_empty && coll_point_leaf(a) < 0 && ++tries < 200);
        if (coll_point_leaf(a) < 0) n_solid_start++;
        random_dir(d);
        float len = lengths[rnd() % (sizeof lengths / sizeof *lengths)], r = radii[rnd() % (sizeof radii / sizeof *radii)];
        for (int k = 0; k < 3; k++) b[k] = a[k] + d[k] * len;
        if (len == 0.0f) n_zero++;
        coll_trace_t t;
        float f = compare(a, b, r, &t);
        compare(b, a, r, NULL);   /* the way back */
        if (r > 0) {   /* the body: the head sphere above (COLL_HEAD, crouched, a tall one) */
            static const float heads[] = { COLL_HEAD, COLL_CROUCH_HEAD, 0.7f };
            float h = heads[rnd() % 3];
            float ah[3] = { a[0], a[1], a[2] + h }, bh[3] = { b[0], b[1], b[2] + h };
            compare(ah, bh, r, NULL);
        }
        if (f < 1.0f && t.fraction < 1.0f) {
            /* grazing: from the hit, slide along the wall at the sphere radius +- 0.004 off it, tilted a hair into or out of it */
            float q[3], nrm[3] = { t.normal[0], t.normal[1], t.normal[2] }, tang[3];
            for (int k = 0; k < 3; k++) q[k] = a[k] + (b[k] - a[k]) * f;
            float up[3] = { 0, 0, 1 };
            if (fabsf(nrm[2]) > 0.9f) { up[0] = 1; up[2] = 0; }
            tang[0] = nrm[1] * up[2] - nrm[2] * up[1]; tang[1] = nrm[2] * up[0] - nrm[0] * up[2]; tang[2] = nrm[0] * up[1] - nrm[1] * up[0];
            float tl = sqrtf(tang[0] * tang[0] + tang[1] * tang[1] + tang[2] * tang[2]);
            if (tl > 1e-3f) {
                for (int k = 0; k < 3; k++) tang[k] /= tl;
                for (int g = 0; g < 6; g++) {
                    float off = (r > 0 ? r : 0) + (g - 2.5f) * 0.0016f, tilt = (float)(g % 3 - 1) * 0.004f, l = range(0.05f, 2.0f);
                    float s[3], e[3];
                    for (int k = 0; k < 3; k++) {
                        s[k] = q[k] + nrm[k] * off - tang[k] * l * 0.5f;
                        e[k] = q[k] + nrm[k] * (off - tilt * l) + tang[k] * l * 0.5f;
                    }
                    compare(s, e, r, NULL);
                    n_graze++;
                }
            }
        }
    }
}

static void level_bounds(float lo[3], float hi[3]) {
    for (int k = 0; k < 3; k++) { lo[k] = 1e30f; hi[k] = -1e30f; }
    for (uint32_t i = 0; i < sheet_count; i++)
        for (int k = 0; k < 3; k++) {
            if (sheets[i].lo[k] < lo[k]) lo[k] = sheets[i].lo[k];
            if (sheets[i].hi[k] > hi[k]) hi[k] = sheets[i].hi[k];
        }
    if (lo[0] > hi[0]) for (int k = 0; k < 3; k++) { lo[k] = -50; hi[k] = 50; }
    for (int k = 0; k < 3; k++) { float m = 0.1f * (hi[k] - lo[k]); lo[k] -= m; hi[k] += m; }
}

static void report(const char *name) {
    printf("%s: %lu compared, %lu hits, %lu start in solid, %lu zero length, %lu grazing, %lu with flank push, %lu started below the root, "
           "%lu mismatches; hull node visits old %lu new %lu (%.1f%%)\n",
           name, n_cmp, n_hit, n_solid_start, n_zero, n_graze, n_flank, n_below_root, n_mismatch, vis_old, vis_new,
           vis_old ? 100.0 * ((double)vis_new - (double)vis_old) / (double)vis_old : 0.0);
    CHECK(n_mismatch == 0, "%s: old and new trace_tree differ", name);
    CHECK(n_cmp > 1000, "%s: too few traces", name);
    n_cmp = n_hit = n_solid_start = n_zero = n_graze = n_mismatch = n_flank = n_below_root = vis_old = vis_new = 0;
}

typedef struct { uint32_t tag, first, count; } entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } part_t;

/* The swapped tree, as coll_model_trace does it (the sheets of a model get the linear scan: sheets != grid_sheets). */
static void run_pak(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("no %s, door models skipped\n", path); return; }
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)size + 32);
    uint8_t *base = (uint8_t *)(((uintptr_t)buf + 15) & ~(uintptr_t)15);
    CHECK(buf && fread(base, 1, (size_t)size, f) == (size_t)size && !memcmp(base, "DCD2", 4), "pak read");
    fclose(f);
    if (failures) return;
    uint32_t count; memcpy(&count, base + 4, 4);
    const entry_t *entries = (const entry_t *)(base + 8);
    const part_t *parts = (const part_t *)(base + 8 + count * 12);
    node_t *s_nodes = nodes; plane_t *s_planes = planes; const sheet_t *s_sheets = sheets; uint32_t s_sc = sheet_count;
    const uint8_t *s_pm = plane_material; int s_sm = sheet_material;
    unsigned models = 0;
    for (uint32_t e = 0; e < count; e++)
        for (uint32_t j = 0; j < entries[e].count; j++) {
            const part_t *p = &parts[entries[e].first + j];
            coll_model_t m;
            if (coll_model_parse(base + p->offset, p->size, &m)) { CHECK(0, "parse part"); continue; }
            nodes = (node_t *)m.nodes; planes = (plane_t *)m.planes; sheets = m.sheets; sheet_count = m.sheet_count;
            plane_material = NULL; sheet_material = 0;
            float lo[3], hi[3];
            for (int k = 0; k < 3; k++) { float mg = 0.5f + 0.5f * (p->hi[k] - p->lo[k]); lo[k] = p->lo[k] - mg; hi[k] = p->hi[k] + mg; }
            run_box(lo, hi, 400);
            models++;
        }
    nodes = s_nodes; planes = s_planes; sheets = s_sheets; sheet_count = s_sc; plane_material = s_pm; sheet_material = s_sm;
    printf("(%u door model parts) ", models);
    report("doorcoll models swapped in");
    free(buf);
}

int main(int argc, char **argv) {
    const char *pak = NULL;
    int maps = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--pak") && i + 1 < argc) { pak = argv[++i]; continue; }
        if (coll_load(argv[i]) < 0) { printf("skip %s: cannot load\n", argv[i]); continue; }
        float lo[3], hi[3];
        level_bounds(lo, hi);
        printf("%s: %u nodes %u planes %u sheets, box %.1f %.1f %.1f .. %.1f %.1f %.1f\n", argv[i], node_count, plane_count, sheet_count,
               lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        run_box(lo, hi, 30000);
        float wlo[3], whi[3];   /* the sheet bounds can be a small part of the level (a10a): a box 3 times as large, most starts in empty space */
        for (int k = 0; k < 3; k++) { float m = 0.5f * (lo[k] + hi[k]), h = 1.5f * (hi[k] - lo[k]); wlo[k] = m - h; whi[k] = m + h; }
        run_box(wlo, whi, 15000);
        /* a tighter box around the middle: more hits, more corridors */
        for (int k = 0; k < 3; k++) { float m = 0.5f * (lo[k] + hi[k]), h = 0.15f * (hi[k] - lo[k]); lo[k] = m - h; hi[k] = m + h; }
        run_box(lo, hi, 15000);
        report(argv[i]);
        /* the same level with the sheet grid off: the linear sheet scan must agree too */
        coll_debug_sheet_grid(0);
        run_box(lo, hi, 3000);
        coll_debug_sheet_grid(1);
        report("  (linear sheet scan)");
        maps++;
    }
    if (pak) run_pak(pak);
    CHECK(maps > 0, "no map loaded");
    coll_free();
    printf("%s (checksum %llx)\n", failures ? "FAILED" : "ok", fnv);
    return failures ? 1 : 0;
}
