#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "../third_party/SH4DER-PVR/third_party/kosmaths/include/ksma_bsp.h"   /* by path from src/, not -I: 40+ host harnesses compile collision.c with their own flags */
#include "collision.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define NONE 0xFFFFFFFFu
#define LEAF 0x80000000u
#define EPS 0.002f
#ifndef COLL_VISIT
#define COLL_VISIT() ((void)0)   /* host tests count BSP node visits here (tests/collision_prefix_test.c); no code on the target */
#endif

typedef struct { uint32_t plane, back, front; } node_t;
typedef struct { float a, b, c, d; } plane_t;
typedef struct { float a[3], u[3], v[3]; plane_t plane; float lo[3], hi[3], pad; } sheet_t;

static node_t *nodes;
static plane_t *planes;
static uint32_t node_count, plane_count;
static void *file_buf;
static const sheet_t *sheets;
static uint32_t sheet_count;
static const uint8_t *plane_material;   /* DCCB v4: one material type per plane, NULL for v2/v3 files and coll models */
static int sheet_material;              /* DCCB v4: the sheets' last word is a material type */

/* Sheet grid (PERF_PLAN phase 3): a 16 x 16 XY grid over the level's sheets, built at load. The sheets are static and a trace used to scan
 * all of them (up to 912 x 80 B per trace against a 16 KB data cache). A trace now tests the sheets listed in the cells its swept box
 * covers, still in ascending sheet order (a bitmap), so the hit and the tie-breaking are the linear scan's. */
#define SHEET_GRID 16
#define SHEET_GRID_MIN 32                /* fewer sheets than this: the linear scan is cheaper than the grid */
static uint32_t *grid_start;             /* SHEET_GRID * SHEET_GRID + 1 offsets into grid_items */
static uint16_t *grid_items;
static uint32_t *grid_bits;              /* scratch: one bit per sheet, all clear between traces */
static uint32_t grid_words;
static float grid_lo[2], grid_inv[2];
static const sheet_t *grid_sheets;       /* the sheet array the grid describes: a swapped in coll model's sheets get the linear scan */
static int grid_enabled = 1;

static int analytic_on;   /* FIREFIGHT (firefight.h): the world is the extra hook alone, no BSP; collision "is loaded" for every caller that only needs coll_trace */
int coll_loaded(void) { return nodes != NULL || analytic_on; }
void coll_set_analytic(int on) { analytic_on = on != 0; }

int coll_tables(const uint32_t **out_nodes, uint32_t *out_node_count, const float **out_planes, uint32_t *out_plane_count) {
    if (!nodes || !planes) return -1;
    *out_nodes = (const uint32_t *)nodes; *out_node_count = node_count;
    *out_planes = (const float *)planes; *out_plane_count = plane_count;
    return 0;
}

void coll_free(void) {
    free(file_buf);
    file_buf = NULL; nodes = NULL; planes = NULL; node_count = plane_count = 0;
    sheets = NULL; sheet_count = 0;
    plane_material = NULL; sheet_material = 0;
    free(grid_start); free(grid_items); free(grid_bits);
    grid_start = NULL; grid_items = NULL; grid_bits = NULL; grid_words = 0; grid_sheets = NULL;
}

static int grid_cell(float x, float lo, float inv) {
    int c = (int)((x - lo) * inv);
    return c < 0 ? 0 : c >= SHEET_GRID ? SHEET_GRID - 1 : c;
}

/* A sheet is listed in every cell that its bounds, widened by 2 EPS (trace_sheets tests with EPS), touch. */
static void sheet_cells(const sheet_t *s, int *x0, int *x1, int *y0, int *y1) {
    *x0 = grid_cell(s->lo[0] - 2 * EPS, grid_lo[0], grid_inv[0]); *x1 = grid_cell(s->hi[0] + 2 * EPS, grid_lo[0], grid_inv[0]);
    *y0 = grid_cell(s->lo[1] - 2 * EPS, grid_lo[1], grid_inv[1]); *y1 = grid_cell(s->hi[1] + 2 * EPS, grid_lo[1], grid_inv[1]);
}

static void build_sheet_grid(void) {
    if (sheet_count < SHEET_GRID_MIN || sheet_count > 0xFFFF) return;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    for (uint32_t i = 0; i < sheet_count; i++)
        for (int k = 0; k < 2; k++) {
            lo[k] = shz_fminf(lo[k], sheets[i].lo[k]);
            hi[k] = shz_fmaxf(hi[k], sheets[i].hi[k]);
        }
    for (int k = 0; k < 2; k++) {
        if (!(hi[k] - lo[k] > 1e-3f)) return;   /* degenerate (or NaN) bounds: keep the linear scan */
        grid_lo[k] = lo[k] - 2 * EPS;
        grid_inv[k] = (float)SHEET_GRID / (hi[k] - lo[k] + 4 * EPS);
    }
    const uint32_t cells = SHEET_GRID * SHEET_GRID;
    uint32_t *start = calloc(cells + 1, sizeof(uint32_t)), *cursor = calloc(cells, sizeof(uint32_t));
    uint32_t words = (sheet_count + 31) / 32;
    uint32_t *bits = calloc(words, sizeof(uint32_t));
    uint16_t *items = NULL;
    if (!start || !cursor || !bits) goto fail;
    for (uint32_t i = 0; i < sheet_count; i++) {   /* pass 1: how many sheets each cell lists */
        int x0, x1, y0, y1;
        sheet_cells(&sheets[i], &x0, &x1, &y0, &y1);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) start[y * SHEET_GRID + x]++;
    }
    uint32_t total = 0;
    for (uint32_t c = 0; c < cells; c++) { uint32_t n = start[c]; start[c] = total; total += n; }
    start[cells] = total;
    items = malloc(total ? total * sizeof(uint16_t) : 1);
    if (!items) goto fail;
    for (uint32_t i = 0; i < sheet_count; i++) {   /* pass 2: fill, ascending sheet order within a cell */
        int x0, x1, y0, y1;
        sheet_cells(&sheets[i], &x0, &x1, &y0, &y1);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                uint32_t c = (uint32_t)(y * SHEET_GRID + x);
                items[start[c] + cursor[c]++] = (uint16_t)i;
            }
    }
    free(cursor);
    grid_start = start; grid_items = items; grid_bits = bits; grid_words = words; grid_sheets = sheets;
    return;
fail:
    free(start); free(cursor); free(bits); free(items);
}

int coll_load(const char *path) {
    coll_free();
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t *buf = n >= 16 ? memalign(32, (size_t)n) : NULL;
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n || memcmp(buf, "DCCB", 4) ||
        (buf[1] != 2 && buf[1] != 3 && buf[1] != 4)) {
        fclose(f);
        free(buf);
        return -1;
    }
    fclose(f);
    size_t base = 16 + (((size_t)buf[2] * 12 + 15) & ~(size_t)15) + (size_t)buf[3] * 16;
    uint32_t count = 0;
    if (base > (size_t)n || !buf[2] || !buf[3]) { free(buf); return -1; }
    if (buf[1] >= 3) {
        /* v4 appends plane_material u8[plane_count], padded to 4 bytes, after the sheets (tools/assets/convert_collision.py) */
        size_t tail = buf[1] == 4 ? ((size_t)buf[3] + 3) & ~(size_t)3 : 0;
        if ((size_t)n - base < 16 + tail) { free(buf); return -1; }
        dce_memcpy(&count, (uint8_t *)buf + base, 4);
        if (count > ((size_t)n - base - 16 - tail) / sizeof(sheet_t) ||
            (size_t)n - base - 16 - tail != (size_t)count * sizeof(sheet_t)) { free(buf); return -1; }
        sheets = (const sheet_t *)((uint8_t *)buf + base + 16);
        sheet_count = count;
        if (buf[1] == 4) {
            plane_material = (const uint8_t *)buf + base + 16 + (size_t)count * sizeof(sheet_t);
            sheet_material = 1;
        }
    } else if (base != (size_t)n) { free(buf); return -1; }
    file_buf = buf;
    node_count = buf[2];
    plane_count = buf[3];
    nodes = (node_t *)(buf + 4);
    planes = (plane_t *)((uint8_t *)buf + 16 + (((size_t)node_count * 12 + 15) & ~(size_t)15));   /* 16 byte aligned: FIPR */
    build_sheet_grid();
    return 0;
}

/* A DCCB v3 blob inside caller owned memory (16 byte aligned, like coll_load's buffer). */
int coll_model_parse(const void *data, size_t size, coll_model_t *m) {
    const uint32_t *buf = data;
    if (size < 32 || ((uintptr_t)data & 15) || memcmp(buf, "DCCB", 4) || buf[1] != 3 || !buf[2] || !buf[3])
        return -1;
    size_t base = 16 + (((size_t)buf[2] * 12 + 15) & ~(size_t)15) + (size_t)buf[3] * 16;
    if (base > size || size - base < 16)
        return -1;
    uint32_t count;
    dce_memcpy(&count, (const uint8_t *)data + base, 4);
    if (count > (size - base - 16) / sizeof(sheet_t))
        return -1;
    m->nodes = buf + 4;
    m->planes = (const uint8_t *)data + 16 + (((size_t)buf[2] * 12 + 15) & ~(size_t)15);
    m->sheets = (const uint8_t *)data + base + 16;
    m->sheet_count = count;
    return 0;
}

/* signed distance a*x + b*y + c*z - d: one FIPR of (a b c d) . (x y z -1) */
static inline __attribute__((always_inline)) float dist(const plane_t *p, const float v[3]) { return shz_vec4_dot(shz_vec4_init(p->a, p->b, p->c, p->d), shz_vec4_init(v[0], v[1], v[2], -1.0f)); }

int coll_point_leaf(const float p[3]) {
    if (!nodes) return -1;
    uint32_t n = 0;
    for (uint32_t steps = 0; steps <= node_count; steps++) {
        if (n == NONE) return -1;
        if (n & LEAF) return (int)(n & ~LEAF);
        if (n >= node_count || nodes[n].plane >= plane_count) return -1;
        const node_t *nd = &nodes[n];
        n = dist(&planes[nd->plane], p) >= 0 ? nd->front : nd->back;
    }
    return -1;
}

/* Contents of a point: 1 when inside solid. */
static int point_solid(const float p[3]) {
    uint32_t n = 0;
    while (n != NONE && !(n & LEAF)) {
        const node_t *nd = &nodes[n];
        COLL_VISIT();
        n = dist(&planes[nd->plane], p) >= 0 ? nd->front : nd->back;
    }
    return n == NONE;
}

typedef struct { coll_trace_t *t; int all_solid; } ctx_t;

/* OpenCE collisions.c collision_structure_material_type: the hit surface's material. Here the plane's (convert_collision.py). */
static uint8_t plane_type(uint32_t plane) {
    uint8_t m = plane_material && plane < plane_count ? plane_material[plane] : COLL_MATERIAL_NONE;
    return m < 32 ? m : COLL_MATERIAL_NONE;
}

/* 1 when the far side of split plane `pl` is solid at the crossing (hull): the subtree q is walked at mid (EPS on the near side), except a
 * near-duplicate of pl (parallel, |n . n| > FAR_PARALLEL, FAR_TIE..FAR_BAND from the crossing `on`) is read at `on` (#375). */
#define FAR_PARALLEL 0.9999f
#define FAR_TIE 1.0e-5f   /* closer than this the plane is pl again (float noise): mid decides */
#define FAR_BAND EPS   /* #395: up to EPS (d40h 1181 / 1308 cross 0.0004-0.0017 wu apart over the trench ramp); the crossing read only clears (far_solid: air at mid stays air), so a10a plane 1613 (0.0005-0.002 wu, a mid read of air) is unchanged */
static int far_solid(uint32_t q, const plane_t *pl, const float mid[3], const float on[3]) {
    for (uint32_t m = q; ; ) {   /* #395: the crossing reading only clears a sliver; air at mid stays air (d40h planes 1181 / 1308 cross over the trench ramp: read at the
                                  * crossing, 1308's solid side made a ceiling 0.4 wu over the ramp, a Warthog stuck under it) */
        if (m == NONE) break;
        if (m & LEAF) return 0;
        const node_t *mn = &nodes[m];
        COLL_VISIT();
        m = dist(&planes[mn->plane], mid) >= 0 ? mn->front : mn->back;
    }
    while (q != NONE && !(q & LEAF)) {
        const node_t *qn = &nodes[q];
        const plane_t *qp = &planes[qn->plane];
        COLL_VISIT();
        const float d_on = dist(qp, on);
        const float par = shz_vec3_dot(shz_vec3_init(qp->a, qp->b, qp->c), shz_vec3_init(pl->a, pl->b, pl->c));
        const float a_on = shz_fabsf(d_on);
        const int dup = (par > FAR_PARALLEL || par < -FAR_PARALLEL) && a_on < FAR_BAND && a_on > FAR_TIE;
        q = (dup ? d_on : dist(qp, mid)) >= 0 ? qn->front : qn->back;
    }
    return q == NONE;
}

/* Quake hull check on the solid-leaf tree for a single point. Returns 0 once the trace ended on a hit. */
static int hull(ctx_t *c, uint32_t n, float f1, float f2, const float p1[3], const float p2[3]) {
    if (n == NONE)
        return 1;
    if (n & LEAF) {
        c->all_solid = 0;
        return 1;
    }
    const node_t *nd = &nodes[n];
    const plane_t *pl = &planes[nd->plane];
    COLL_VISIT();
    float d1 = dist(pl, p1), d2 = dist(pl, p2);
    if (d1 >= 0 && d2 >= 0)
        return hull(c, nd->front, f1, f2, p1, p2);
    if (d1 < 0 && d2 < 0)
        return hull(c, nd->back, f1, f2, p1, p2);

    int side = d1 < 0;
    float inv = shz_invf(d1 - d2), cross = d1 * inv;
    float frac = (d1 + (side ? EPS : -EPS)) * inv;
    frac = frac < 0.0001f ? 0.0001f : frac > 0.9999f ? 0.9999f : frac;
    float mid[3], midf = shz_lerpf(f1, f2, frac);
    shz_vec3_t crossing = shz_vec3_lerp(shz_vec3_init(p1[0], p1[1], p1[2]),
                                        shz_vec3_init(p2[0], p2[1], p2[2]), frac);
    mid[0] = crossing.x; mid[1] = crossing.y; mid[2] = crossing.z;
    uint32_t near_child = side ? nd->back : nd->front, far_child = side ? nd->front : nd->back;
    if (!hull(c, near_child, f1, midf, p1, mid))
        return 0;
    /* the far side is empty at the crossing: carry on through it. Read at mid, EPS on the near side (the Quake hull rule: a trace that
     * grazes a face by less than EPS goes on; read at the exact crossing a walk along the a30 bridge top 0.00004 wu under it caught the
     * side face's corner, tests/bridge_test.c, and test_ai_walk lost a wall-rubbing walk). #375: a plane parallel to this one and within
     * EPS of the crossing (d40f planes 1765 / 1767, 0.0004 wu apart) is read AT the crossing, the way OpenCE starts the far child at
     * t = -distance / dot (physics/collision_bsp.c collision_bsp_test_vector_recursive): at mid its sliver read as solid, a phantom wall
     * across the d40 tunnel. A real face behind the plane is still hit by the far recursion below. */
    shz_vec3_t at = shz_vec3_lerp(shz_vec3_init(p1[0], p1[1], p1[2]), shz_vec3_init(p2[0], p2[1], p2[2]), cross);
    const float on[3] = { at.x, at.y, at.z };
    if (!far_solid(far_child, pl, mid, on))
        return hull(c, far_child, midf, f2, mid, p2);
    if (c->all_solid)
        return 0;   /* started inside solid */
    float sgn = side ? -1.0f : 1.0f;
    /* back off until the point is out of solid (float noise at corners) */
    while (point_solid(mid)) {
        frac -= 0.05f;
        if (frac < 0) {
            midf = f1;
            break;
        }
        midf = shz_lerpf(f1, f2, frac);
        crossing = shz_vec3_lerp(shz_vec3_init(p1[0], p1[1], p1[2]),
                                 shz_vec3_init(p2[0], p2[1], p2[2]), frac);
        mid[0] = crossing.x; mid[1] = crossing.y; mid[2] = crossing.z;
    }
    c->t->normal[0] = sgn * pl->a; c->t->normal[1] = sgn * pl->b; c->t->normal[2] = sgn * pl->c;
    c->t->material = plane_type(nd->plane);
    c->t->fraction = midf;
    return 0;
}

static coll_stats_t coll_stats;   /* phase 0 perf counters (docs/plans/PERF_PLAN.md), read and reset once per frame */
#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#if SERIAL_VERBOSE   /* F-FRAMETIME-CATCHUP phase 2: PARITYTEST images only; the macros are empty in a release image, whose object code is unchanged */
static coll_observer_fn observer;
void coll_stats_peek(coll_stats_t *out) { *out = coll_stats; }
void coll_set_observer(coll_observer_fn fn) { observer = fn; }
#define COLL_OBS(phase, arg) do { if (observer) observer((phase), (arg)); } while (0)
#define COLL_OBS_WON_DECL int extra_won = 0;
#define COLL_OBS_WON() (extra_won = 1)
#else
#define COLL_OBS(phase, arg) ((void)0)
#define COLL_OBS_WON_DECL
#define COLL_OBS_WON() ((void)0)
#endif
void coll_stats_read_reset(coll_stats_t *out) {
    if (out) *out = coll_stats;
    coll_stats = (coll_stats_t){ 0 };
}

/* One point swept through the hull tree, starting at node `start` (0 = the root). A start below the root is only valid when every node
 * above it sends the whole segment to the same child (trace_prefix); hull() would descend through them with f1, f2, p1, p2 unchanged. */
static void point_trace_from(const float a[3], const float b[3], coll_trace_t *t, uint32_t start) {
    coll_stats.point_traces++;
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->material = COLL_MATERIAL_NONE;
    t->push[0] = t->push[1] = 0;
    ctx_t c = { t, 1 };
    hull(&c, start, 0.0f, 1.0f, a, b);
}

static void point_trace(const float a[3], const float b[3], coll_trace_t *t) { point_trace_from(a, b, t, 0); }

/* Swept-box prefix descent (exact, docs/PERF_NOTES.md). A sphere trace is 12 ring points + 2 poles (+ flank retries), 14 hull descents
 * that all start at the root, and for the first few levels they all take the same branch: the whole sweep lies on one side of the
 * plane. Test the sweep's AABB (a to b, widened by the radius: every ring, pole and retry point of both ends is inside) against the
 * node planes once and start every point at the first node whose plane splits the box. Where the box clears the plane by PREFIX_MARGIN
 * (plus a term for float rounding at large coordinates) each point has d1, d2 on that side by more than the rounding of dist(), so
 * hull() would take the same child with the same arguments: fraction, normal, material and push are bit-identical. A box that
 * splits at the root, a leaf or solid start (hull handles NONE / LEAF on entry) and NaN (no test passes) all start where hull would. */
#define PREFIX_MARGIN 0.001f
static uint32_t trace_prefix(const float a[3], const float b[3], float radius) {
    float r = radius > 0 ? radius : 0;   /* a non-positive radius is a single point (trace_tree) */
    float c[3], h[3], mag = 0;
    for (int k = 0; k < 3; k++) {
        float lo = shz_fminf(a[k], b[k]) - r, hi = shz_fmaxf(a[k], b[k]) + r;
        c[k] = 0.5f * (lo + hi); h[k] = 0.5f * (hi - lo);
        mag = shz_fmaxf(mag, shz_fmaxf(shz_fabsf(lo), shz_fabsf(hi)));
    }
    float margin = PREFIX_MARGIN + 2e-6f * mag;   /* dist() rounds at about 2^-23 of its terms, which grow with the coordinates */
    uint32_t n = 0;
    while (n != NONE && !(n & LEAF)) {
        const node_t *nd = &nodes[n];
        const plane_t *pl = &planes[nd->plane];
        COLL_VISIT();
        float mid = dist(pl, c), ext = shz_fabsf(pl->a) * h[0] + shz_fabsf(pl->b) * h[1] + shz_fabsf(pl->c) * h[2];
        if (mid - ext >= margin) n = nd->front;
        else if (mid + ext < -margin) n = nd->back;
        else break;
    }
    return n;
}

#define RING 12
#define SIDE_COS 0.6f    /* ring points at 60 degrees or more off the travel direction are flank points */
#define HEAD_ON -0.8f    /* hit normal within ~37 degrees of square to the travel (horizontal dot) */
#define SIDE_PULL 0.7f   /* flank points retry at 70% of the radius: bumps up to 0.06 wu (0.18 m) deep slide past */

/* Authored two-sided sheets have empty leaves on both sides. The solid hull
 * cannot hit them. Sweep the sphere against their faces, with one bounds test
 * per triangle (not per ring sample). OpenCE uses leaf BSP2D surface tests. */
static inline __attribute__((always_inline)) void trace_one_sheet(const sheet_t *s, const float a[3], const float b[3], float radius,
                                                                   const float lo[3], const float hi[3], coll_trace_t *t) {
    coll_stats.sheet_boxtests++;
    for (int k = 0; k < 3; k++)
        if (lo[k] > s->hi[k] + EPS || hi[k] < s->lo[k] - EPS) return;   /* the swept box (hoisted: min - radius, max + radius) misses the sheet */
    float d1 = dist(&s->plane, a), d2 = dist(&s->plane, b);
    float sign = d1 < 0 ? -1.0f : 1.0f;
    float travel = (d1 - d2) * sign;
    if (travel <= 1e-8f || d2 * sign > radius + EPS) return;
    float f = shz_divf_fsrra(shz_fabsf(d1) - radius - EPS, travel);   /* travel > 0 above */
    if (f < 0) f = 0;
    if (f >= t->fraction) return;
    coll_stats.sheet_facetests++;
    shz_vec3_t normal = shz_vec3_init(s->plane.a, s->plane.b, s->plane.c);
    shz_vec3_t u_axis = shz_vec3_init(s->u[0], s->u[1], s->u[2]);
    shz_vec3_t v_axis = shz_vec3_init(s->v[0], s->v[1], s->v[2]);
    shz_vec3_t point = shz_vec3_sub(
        shz_vec3_sub(shz_vec3_lerp(shz_vec3_init(a[0], a[1], a[2]),
                                   shz_vec3_init(b[0], b[1], b[2]), f),
                     shz_vec3_scale(normal, sign * radius)),
        shz_vec3_init(s->a[0], s->a[1], s->a[2]));
    float uu=shz_vec3_dot(u_axis,u_axis), uv=shz_vec3_dot(u_axis,v_axis);
    float vv=shz_vec3_dot(v_axis,v_axis), pu=shz_vec3_dot(point,u_axis), pv=shz_vec3_dot(point,v_axis);
    float det = shz_vec2_cross(shz_vec2_init(uu, uv), shz_vec2_init(uv, vv)),
          u = shz_vec2_cross(shz_vec2_init(pu, pv), shz_vec2_init(uv, vv)),
          v = shz_vec2_cross(shz_vec2_init(pv, pu), shz_vec2_init(uv, uu));
    if (det <= 1e-12f || u < -det*1e-5f || v < -det*1e-5f || u+v > det*1.00001f) return;
    t->fraction = f;
    normal = shz_vec3_scale(normal, sign);
    t->normal[0] = normal.x; t->normal[1] = normal.y; t->normal[2] = normal.z;
    t->push[0] = t->push[1] = 0;
    uint32_t kind = COLL_MATERIAL_NONE;
    if (sheet_material) dce_memcpy(&kind, &s->pad, 4);   /* v4: the pad word is the sheet's material type */
    t->material = kind < 32 ? (uint8_t)kind : COLL_MATERIAL_NONE;
}

static void trace_sheets(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    float lo[3], hi[3];
    for (int k = 0; k < 3; k++) { lo[k] = shz_fminf(a[k], b[k]) - radius; hi[k] = shz_fmaxf(a[k], b[k]) + radius; }
    if (grid_enabled && grid_start && sheets == grid_sheets) {
        int x0 = grid_cell(lo[0], grid_lo[0], grid_inv[0]), x1 = grid_cell(hi[0], grid_lo[0], grid_inv[0]);
        int y0 = grid_cell(lo[1], grid_lo[1], grid_inv[1]), y1 = grid_cell(hi[1], grid_lo[1], grid_inv[1]);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                uint32_t c = (uint32_t)(y * SHEET_GRID + x);
                for (uint32_t k = grid_start[c]; k < grid_start[c + 1]; k++)
                    grid_bits[grid_items[k] >> 5] |= 1u << (grid_items[k] & 31);
            }
        for (uint32_t w = 0; w < grid_words; w++)   /* ascending sheet order, as the linear scan: ties break the same way */
            while (grid_bits[w]) {
                uint32_t bit = (uint32_t)__builtin_ctz(grid_bits[w]);
                grid_bits[w] &= grid_bits[w] - 1;
                trace_one_sheet(&sheets[w * 32 + bit], a, b, radius, lo, hi, t);
            }
        return;
    }
    for (uint32_t i = 0; i < sheet_count; i++)
        trace_one_sheet(&sheets[i], a, b, radius, lo, hi, t);
}

/* Host tests: compare the grid against the linear scan on the same level. */
void coll_debug_sheet_grid(int enable) { grid_enabled = enable; }

static float coll_ring[RING][2];
static int coll_ring_ready;
static void coll_ring_init(void) {
    if (coll_ring_ready) return;
    for (int i = 0; i < RING; i++) {
        shz_sincos_t sc = shz_sincosf(i * 6.2831853f / RING);
        coll_ring[i][0] = sc.cos;
        coll_ring[i][1] = sc.sin;
    }
    coll_ring_ready = 1;
}

/* F-AI-COLL-RAY: SH-4 FIPR single-sided segment descent for campaign/Firefight AI callers only.
 * Collapses all consecutive single-sided BSP nodes into ksma_bsp_descend_segment (2x FIPR + PREF,
 * fv8/fv0 pinned in caller-saved FPU regs, zero recursion on non-splitting nodes). Error bound:
 * (P + |R|) * 2^-21 (4 ulp at 1.0, unverified on SH-4 hardware) per endpoint; player and MP never call this path.
 * One noinline leaf wrapper keeps hull_fast's recursive frame <= hull's and avoids 3x asm duplication. */
static __attribute__((noinline)) uint32_t descend_seg_fast(uint32_t n, const float p1[3], const float p2[3]) {
    return ksma_bsp_descend_segment((const uint32_t *)nodes, node_count, (const float *)planes, plane_count, n, p1, p2, (int)node_count, NULL);
}

static int point_solid_fast(const float p[3]) {
    return descend_seg_fast(0u, p, p) == NONE;
}

static __attribute__((noinline)) int far_solid_fast(uint32_t q, const plane_t *pl, const float mid[3],
                                                  const float p1[3], const float p2[3], float cross) {
    uint32_t m = descend_seg_fast(q, mid, mid);
    if (m != NONE && (m & LEAF)) return 0;
    const float on[3] = { shz_lerpf(p1[0], p2[0], cross), shz_lerpf(p1[1], p2[1], cross), shz_lerpf(p1[2], p2[2], cross) };
    while (q != NONE && !(q & LEAF)) {
        const node_t *qn = &nodes[q];
        const plane_t *qp = &planes[qn->plane];
        COLL_VISIT();
        const float d_on = dist(qp, on);
        const float par = shz_vec3_dot(shz_vec3_init(qp->a, qp->b, qp->c), shz_vec3_init(pl->a, pl->b, pl->c));
        const float a_on = shz_fabsf(d_on);
        const int dup = (par > FAR_PARALLEL || par < -FAR_PARALLEL) && a_on < FAR_BAND && a_on > FAR_TIE;
        q = (dup ? d_on : dist(qp, mid)) >= 0 ? qn->front : qn->back;
    }
    return q == NONE;
}

static int hull_fast(ctx_t *c, uint32_t n, float f1, float f2, const float p1[3], const float p2[3]) {
    n = descend_seg_fast(n, p1, p2);
    if (n == NONE)
        return 1;
    if (n & LEAF) {
        c->all_solid = 0;
        return 1;
    }
    const node_t *nd = &nodes[n];
    const plane_t *pl = &planes[nd->plane];
    COLL_VISIT();
    float d1 = dist(pl, p1), d2 = dist(pl, p2);
    if (d1 >= 0 && d2 >= 0)
        return hull_fast(c, nd->front, f1, f2, p1, p2);
    if (d1 < 0 && d2 < 0)
        return hull_fast(c, nd->back, f1, f2, p1, p2);

    int side = d1 < 0;
    float inv = shz_invf(d1 - d2), cross = d1 * inv;
    float frac = (d1 + (side ? EPS : -EPS)) * inv;
    frac = frac < 0.0001f ? 0.0001f : frac > 0.9999f ? 0.9999f : frac;
    float mid[3] = { shz_lerpf(p1[0], p2[0], frac), shz_lerpf(p1[1], p2[1], frac), shz_lerpf(p1[2], p2[2], frac) };
    float midf = shz_lerpf(f1, f2, frac);
    uint32_t near_child = side ? nd->back : nd->front, far_child = side ? nd->front : nd->back;
    if (!hull_fast(c, near_child, f1, midf, p1, mid))
        return 0;
    if (!far_solid_fast(far_child, pl, mid, p1, p2, cross))
        return hull_fast(c, far_child, midf, f2, mid, p2);
    if (c->all_solid)
        return 0;
    float sgn = side ? -1.0f : 1.0f;
    while (point_solid_fast(mid)) {
        frac -= 0.05f;
        if (frac < 0) {
            midf = f1;
            break;
        }
        midf = shz_lerpf(f1, f2, frac);
        mid[0] = shz_lerpf(p1[0], p2[0], frac);
        mid[1] = shz_lerpf(p1[1], p2[1], frac);
        mid[2] = shz_lerpf(p1[2], p2[2], frac);
    }
    c->t->normal[0] = sgn * pl->a; c->t->normal[1] = sgn * pl->b; c->t->normal[2] = sgn * pl->c;
    c->t->material = plane_type(nd->plane);
    c->t->fraction = midf;
    return 0;
}

static void point_trace_fast_from(const float a[3], const float b[3], coll_trace_t *t, uint32_t start) {
    coll_stats.point_traces++;
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->material = COLL_MATERIAL_NONE;
    t->push[0] = t->push[1] = 0;
    ctx_t c = { t, 1 };
    hull_fast(&c, start, 0.0f, 1.0f, a, b);
}

static int trace_tree_fast(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->material = COLL_MATERIAL_NONE;
    t->push[0] = t->push[1] = 0;
    if (!nodes)
        return 0;
    coll_ring_init();
    float hx = b[0] - a[0], hy = b[1] - a[1];
    float hlen2 = shz_vec2_magnitude_sqr(shz_vec2_init(hx, hy));
    float hinv = hlen2 > 1e-10f ? shz_inv_sqrtf(hlen2) : 0.0f;
    shz_vec2_t hdir = shz_vec2_scale(shz_vec2_init(hx, hy), hinv);
    hx = hdir.x; hy = hdir.y;
    uint32_t start = trace_prefix(a, b, radius);
    for (int i = 0; i < RING + 2; i++) {
        float o[3] = { 0, 0, 0 };
        if (radius > 0) {
            if (i < RING) {
                o[0] = coll_ring[i][0] * radius;
                o[1] = coll_ring[i][1] * radius;
            } else {
                o[2] = (i == RING ? 1.0f : -1.0f) * radius;
            }
        } else if (i > 0) {
            break;
        }
        float pa[3] = { a[0] + o[0], a[1] + o[1], a[2] + o[2] }, pb[3] = { b[0] + o[0], b[1] + o[1], b[2] + o[2] };
        coll_trace_t pt;
        point_trace_fast_from(pa, pb, &pt, start);
        int head_on = shz_vec2_dot(shz_vec2_init(pt.normal[0], pt.normal[1]), shz_vec2_init(hx, hy)) < HEAD_ON;
        if (pt.fraction < t->fraction && i < RING && hinv != 0.0f && head_on &&
            shz_vec2_dot(shz_vec2_init(coll_ring[i][0], coll_ring[i][1]), shz_vec2_init(hx, hy)) < SIDE_COS) {
            float so[3] = { o[0] * SIDE_PULL, o[1] * SIDE_PULL, 0 };
            float sa[3] = { a[0] + so[0], a[1] + so[1], a[2] }, sb[3] = { b[0] + so[0], b[1] + so[1], b[2] };
            point_trace_fast_from(sa, sb, &pt, start);
            if (pt.fraction < 1.0f && shz_vec2_dot(shz_vec2_init(pt.normal[0], pt.normal[1]), shz_vec2_init(hx, hy)) < HEAD_ON) {
                pt.push[0] = -coll_ring[i][0];
                pt.push[1] = -coll_ring[i][1];
            }
        }
        if (pt.fraction < t->fraction)
            *t = pt;
    }
    trace_sheets(a, b, radius, t);
    return t->fraction < 1.0f;
}

/* A sphere is approximated by a ring of points around its equator plus the two poles, each swept as an exact point.
 * Anything thinner than the ring spacing (about 0.08 wu at r = 0.2) can slip between the points.
 * Sweeps only the tree currently swapped in (the level BSP, or a collision model inside coll_model_trace). */
static int trace_tree(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->material = COLL_MATERIAL_NONE;
    t->push[0] = t->push[1] = 0;
    if (!nodes)
        return 0;
    coll_ring_init();
    /* Horizontal travel direction, for the side-point rule below. Vertical moves keep the full ring. */
    float hx = b[0] - a[0], hy = b[1] - a[1];
    float hlen2 = shz_vec2_magnitude_sqr(shz_vec2_init(hx, hy));
    float hinv = hlen2 > 1e-10f ? shz_inv_sqrtf(hlen2) : 0.0f;
    shz_vec2_t hdir = shz_vec2_scale(shz_vec2_init(hx, hy), hinv);
    hx = hdir.x; hy = hdir.y;
    uint32_t start = trace_prefix(a, b, radius);   /* every point of this sphere starts its hull descent here */
    for (int i = 0; i < RING + 2; i++) {
        float o[3] = { 0, 0, 0 };
        if (radius > 0) {
            if (i < RING) {
                o[0] = coll_ring[i][0] * radius;
                o[1] = coll_ring[i][1] * radius;
            } else {
                o[2] = (i == RING ? 1.0f : -1.0f) * radius;
            }
        } else if (i > 0) {
            break;
        }
        float pa[3] = { a[0] + o[0], a[1] + o[1], a[2] + o[2] }, pb[3] = { b[0] + o[0], b[1] + o[1], b[2] + o[2] };
        coll_trace_t pt;
        point_trace_from(pa, pb, &pt, start);
        int head_on = shz_vec2_dot(shz_vec2_init(pt.normal[0], pt.normal[1]), shz_vec2_init(hx, hy)) < HEAD_ON;
        if (pt.fraction < t->fraction && i < RING && hinv != 0.0f && head_on &&
            shz_vec2_dot(shz_vec2_init(coll_ring[i][0], coll_ring[i][1]), shz_vec2_init(hx, hy)) < SIDE_COS) {
            /* Dreamcast adaptation of OpenCE's sphere/edge-cylinder features (collision_features.c, concave edges
             * dropped): a point on the sphere's flank that catches a shallow rib, bulkhead frame or the far jamb of a side
             * recess would stop the body dead on a head-on face. Retry that point pulled in towards the centre; if it
             * passes, the bump is shallower than the flank margin and the body slides by. Front points and the start-solid
             * test are unchanged, so walls still stop the body at the full radius. */
            float so[3] = { o[0] * SIDE_PULL, o[1] * SIDE_PULL, 0 };
            float sa[3] = { a[0] + so[0], a[1] + so[1], a[2] }, sb[3] = { b[0] + so[0], b[1] + so[1], b[2] };
            point_trace_from(sa, sb, &pt, start);   /* the retry point is inside the same box */
            if (pt.fraction < 1.0f && shz_vec2_dot(shz_vec2_init(pt.normal[0], pt.normal[1]), shz_vec2_init(hx, hy)) < HEAD_ON) {
                /* still caught on a face square to the travel: the flank is in a recess or on a deep frame. The slide
                 * pushes the body out sideways, the way an edge cylinder would deflect OpenCE's sphere. */
                pt.push[0] = -coll_ring[i][0];
                pt.push[1] = -coll_ring[i][1];
            }
        }
        if (pt.fraction < t->fraction)
            *t = pt;
    }
    trace_sheets(a, b, radius, t);
    return t->fraction < 1.0f;
}

static coll_extra_fn extra_fn;
static int extra_depth;

void coll_set_extra(coll_extra_fn fn) { extra_fn = fn; }

/* The level BSP, then the extra hook (placed scenery: objcoll.c), keeping the nearer hit. OpenCE physics/collisions.c
 * collision_test_vector tests the structure BSP, then the objects up to the structure hit, and returns the first hit
 * (bipeds: _collision_test_for_bipeds_living_flags 0x20C3A0 = structure | objects | scenery, vehicles, machines...).
 * The depth counter stops a hook that sweeps through coll_trace from re-entering itself. */
int coll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    COLL_OBS(0, 0);
    int hit = trace_tree(a, b, radius, t);
    COLL_OBS(1, 0);
    COLL_OBS_WON_DECL
    if (extra_fn && !extra_depth) {
        coll_trace_t e;
        e.push[0] = e.push[1] = 0;
        e.material = COLL_MATERIAL_NONE;   /* the hook (placed scenery) carries no material: a footstep on it is silent */
        extra_depth++;
        if (extra_fn(a, b, radius, &e) && e.fraction < t->fraction) {
            *t = e;
            hit = 1;
            COLL_OBS_WON();
        }
        extra_depth--;
    }
    COLL_OBS(2, extra_won);
    return hit;
}

int coll_trace_fast_ai(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    COLL_OBS(0, 0);
    int hit = trace_tree_fast(a, b, radius, t);
    COLL_OBS(1, 0);
    COLL_OBS_WON_DECL
    if (extra_fn && !extra_depth) {
        coll_trace_t e;
        e.push[0] = e.push[1] = 0;
        e.material = COLL_MATERIAL_NONE;
        extra_depth++;
        if (extra_fn(a, b, radius, &e) && e.fraction < t->fraction) {
            *t = e;
            hit = 1;
            COLL_OBS_WON();
        }
        extra_depth--;
    }
    COLL_OBS(2, extra_won);
    return hit;
}

int coll_trace_structure(const float a[3], const float b[3], float radius, coll_trace_t *t) { return trace_tree(a, b, radius, t); }

/* #383: OpenCE ai/path.c:695 path_3d_available, the flying actor's path question: one collision_bsp_test_vector ray from a to b against the level BSP (no objects); the way is
 * open when nothing is hit before b or what is left of the ray past the hit is under sqrt(0.1) wu (magnitude_squared3d(vector) * (1 - t)^2 < 0.1). 1 open, else the hit's t.
 * Its _collision_test_front_facing_surfaces_bit (collision_bsp.c:2222-2250) is what this gives: the hull counts only a solid entered from empty space (an exit out of a
 * solid start is no hit: all_solid), and a two-sided face is hit from both sides because the tags store every one as two surfaces of opposite designators, each
 * referenced from its own front (all ten campaign maps, 9,409 of 9,409 faces: tests/test_flyer_ray.py), which is what the both-face sheet test answers. */
#define PATH_3D_REST_SQR 0.1f
float coll_path_3d(const float a[3], const float b[3]) {
    coll_trace_t t;
    if (!trace_tree(a, b, 0.0f, &t) || t.fraction >= 1.0f) return 1.0f;
    const float rest = 1.0f - t.fraction;
    const float len2 = shz_vec3_magnitude_sqr(shz_vec3_sub(shz_vec3_deref(b), shz_vec3_deref(a)));
    return len2 * rest * rest < PATH_3D_REST_SQR ? 1.0f : t.fraction;
}

int coll_trace_vision(const float a[3], const float b[3], coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->material = COLL_MATERIAL_NONE;
    t->push[0] = t->push[1] = 0;
    if (!nodes) return 0;
    COLL_OBS(0, 0);
    point_trace(a, b, t);
    COLL_OBS(1, 0);
    return t->fraction < 1.0f;
}

/* Sweep against one baked collision model (a machine's coll node) by running the level trace with its tree swapped in. */
int coll_model_trace(const coll_model_t *m, const float a[3], const float b[3], float radius, coll_trace_t *t) {
    node_t *saved_nodes = nodes;
    plane_t *saved_planes = planes;
    const sheet_t *saved_sheets = sheets;
    uint32_t saved_sheet_count = sheet_count;
    const uint8_t *saved_material = plane_material;
    int saved_sheet_material = sheet_material;
    nodes = (node_t *)m->nodes; planes = (plane_t *)m->planes;
    sheets = m->sheets; sheet_count = m->sheet_count;
    plane_material = NULL; sheet_material = 0;   /* a coll model's planes are not the level's: its hits have no material */
    int hit = trace_tree(a, b, radius, t);   /* never the extra hook: the hook itself sweeps models through here */
    nodes = saved_nodes; planes = saved_planes;
    sheets = saved_sheets; sheet_count = saved_sheet_count;
    plane_material = saved_material; sheet_material = saved_sheet_material;
    return hit;
}

float coll_eye_offset(float head) {
    float crouch = shz_clampf((COLL_HEAD - head) * shz_invf(COLL_HEAD - COLL_CROUCH_HEAD), 0.0f, 1.0f);   /* OpenCE biped.crouch */
    return shz_lerpf(COLL_EYE_STAND, COLL_EYE_CROUCH, crouch) - COLL_RADIUS;
}

/* F109: the unit's bounding sphere centre is its bip01 pelvis node (objects.c:3085); OpenCE cyborg eye height 0.62 (bipeds.c:1048), pelvis at rest 0.394 over the floor: standing the eye is
 * 0.62 - 0.394 = 0.226 above the centre. Crouched 0.10 is UNVERIFIED (the pelvis comes from the crouch animation; 0.35 - 0.25 = the pill's half height); blended with the crouch like the eye. */
#define COLL_EYE_OVER_CENTRE_STAND 0.226f
#define COLL_EYE_OVER_CENTRE_CROUCH 0.10f
float coll_eye_over_body_centre(float head) {
    float crouch = shz_clampf((COLL_HEAD - head) * shz_invf(COLL_HEAD - COLL_CROUCH_HEAD), 0.0f, 1.0f);
    return shz_lerpf(COLL_EYE_OVER_CENTRE_STAND, COLL_EYE_OVER_CENTRE_CROUCH, crouch);
}

int coll_trace_body_height(const float a[3], const float b[3], float head, coll_trace_t *t) {
    coll_trace_t lo, hi;
    float ah[3] = { a[0], a[1], a[2] + head }, bh[3] = { b[0], b[1], b[2] + head };
    coll_trace(a, b, COLL_RADIUS, &lo);
    coll_trace(ah, bh, COLL_RADIUS, &hi);
    *t = hi.fraction < lo.fraction ? hi : lo;
    return t->fraction < 1.0f;
}

int coll_trace_body(const float a[3], const float b[3], coll_trace_t *t) {
    return coll_trace_body_height(a, b, COLL_HEAD, t);
}

static void clip_velocity(float v[3], const float n[3]) {
    shz_vec3_t velocity = shz_vec3_init(v[0], v[1], v[2]);
    shz_vec3_t normal = shz_vec3_init(n[0], n[1], n[2]);
    float back = shz_vec3_dot(velocity, normal);
    if (back < 0) {
        velocity = shz_vec3_sub(velocity, shz_vec3_scale(normal, back * 1.001f));
        v[0] = velocity.x; v[1] = velocity.y; v[2] = velocity.z;
    }
}

/* Clip a velocity against every plane touched; if that still pushes into one, slide along the crease of the first two (the sliding rule of slide(), shared with level.c's finished-step clip). */
void coll_clip_to_planes(float vel[3], float pn[][3], int np) {
    int ok = 0;
    for (int i = 0; i < np && !ok; i++) {
        clip_velocity(vel, pn[i]);
        ok = 1;
        for (int j = 0; j < np; j++)
            if (j != i && shz_vec3_dot(shz_vec3_init(vel[0], vel[1], vel[2]),
                                        shz_vec3_init(pn[j][0], pn[j][1], pn[j][2])) < -0.0001f)
                ok = 0;
    }
    if (!ok && np >= 2) {
        const float *p = pn[0], *q = pn[1];
        shz_vec3_t cr = shz_vec3_cross(shz_vec3_init(p[0], p[1], p[2]),
                                       shz_vec3_init(q[0], q[1], q[2]));
        float dot = shz_vec3_dot(cr, shz_vec3_init(vel[0], vel[1], vel[2]));
        cr = shz_vec3_scale(cr, dot);
        vel[0] = cr.x; vel[1] = cr.y; vel[2] = cr.z;
    }
}

/* Slide a move of `delta` from pos against up to four planes; hit_n gets the last plane normal. Returns 1 if blocked. */
static int slide(float pos[3], const float delta[3], float head, float hit_n[3]) {
    float vel[3] = { delta[0], delta[1], delta[2] };
    float pn[4][3];
    int np = 0, blocked = 0, nudged = 0;
    for (int bump = 0; bump < 4; bump++) {
        if (vel[0] == 0 && vel[1] == 0 && vel[2] == 0)
            break;
        shz_vec3_t end_v = shz_vec3_add(shz_vec3_init(pos[0], pos[1], pos[2]), shz_vec3_init(vel[0], vel[1], vel[2]));
        float end[3] = { end_v.x, end_v.y, end_v.z };
        coll_trace_t t;
        if (!coll_trace_body_height(pos, end, head, &t)) {
            dce_memcpy(pos, end, sizeof(end));
            break;
        }
        shz_vec3_t moved = shz_vec3_add(shz_vec3_init(pos[0], pos[1], pos[2]), shz_vec3_scale(shz_vec3_init(vel[0], vel[1], vel[2]), t.fraction));
        pos[0] = moved.x; pos[1] = moved.y; pos[2] = moved.z;
        blocked = 1;
        if (hit_n)
            dce_memcpy(hit_n, t.normal, sizeof(t.normal));
        if (!nudged && (t.push[0] != 0 || t.push[1] != 0)) {
            /* a flank caught head-on on a recess jamb or deep frame: slide the body out sideways by this move's length
             * (once per slide) instead of clipping the move dead against the face. Ends clear after a few frames. */
            nudged = 1;
            float len = shz_vec2_magnitude(shz_vec2_init(vel[0], vel[1])) * (1.0f - t.fraction);
            shz_vec2_t side_xy = shz_vec2_add(shz_vec2_init(pos[0], pos[1]), shz_vec2_scale(shz_vec2_init(t.push[0], t.push[1]), len));
            float side_end[3] = { side_xy.x, side_xy.y, pos[2] };
            coll_trace_t side;
            coll_trace_body_height(pos, side_end, head, &side);
            shz_vec2_t nudge = shz_vec2_add(shz_vec2_init(pos[0], pos[1]), shz_vec2_scale(shz_vec2_scale(shz_vec2_init(t.push[0], t.push[1]), len), side.fraction));
            pos[0] = nudge.x; pos[1] = nudge.y;
            shz_vec3_t damped = shz_vec3_scale(shz_vec3_init(vel[0], vel[1], vel[2]), 1.0f - t.fraction);
            vel[0] = damped.x; vel[1] = damped.y; vel[2] = damped.z;
            continue;
        }
        if (np < 4)
            dce_memcpy(pn[np++], t.normal, sizeof(t.normal));
        shz_vec3_t damped = shz_vec3_scale(shz_vec3_init(vel[0], vel[1], vel[2]), 1.0f - t.fraction);
        vel[0] = damped.x; vel[1] = damped.y; vel[2] = damped.z;
        coll_clip_to_planes(vel, pn, np);
    }
    return blocked;
}

/* Slide the two-sphere body along the level. There is NO step-up here (it used to redo a blocked move COLL_STEP higher and drop back onto whatever was there: an invention,
 * OpenCE has no step code). OpenCE climbs a low lip with the sphere / edge cylinder features of collision_move_pill (physics/collisions.c:1560): src/bipmove.c, which the player
 * and the actors use when the BSP's .dcm loaded. This function is only the FALLBACK mover (no .dcm, a stale one, a short heap) and the clearance traces; a lip is a wall to it.
 * Returns 1 when a wall (a hit whose normal.z is 0.7 or less) stopped it. */
int coll_slide_height(float pos[3], const float delta[3], float head) {
    float n[3] = { 0, 0, 0 };
    int blocked = slide(pos, delta, head, n);
    return blocked && n[2] <= 0.7f;
}

int coll_slide(float pos[3], const float delta[3]) {
    return coll_slide_height(pos, delta, COLL_HEAD);
}

int coll_ground(float pos[3], float max_drop) {
    float end[3] = { pos[0], pos[1], pos[2] - max_drop };
    coll_trace_t t;
    if (!coll_trace(pos, end, COLL_RADIUS, &t))
        return 0;
    if (t.normal[2] < 0.7f)
        return 0;   /* too steep to stand on */
    pos[2] -= max_drop * t.fraction;
    return 1;
}
