/* INDEPENDENT ORACLE for tests/bipmove_test.c: a line by line port of OpenCE's collision query and mover that reads the RAW sbsp collision
 * tables (a dump of leaves, bsp2d references and nodes, surfaces, edges, vertices: tools in tests/test_bipmove.py write the "OCEB" file), i.e.
 * OpenCE's own data structures and its bsp2d walk, not the .dcm. It was written for the stage 0-3 analysis (scratchpad oce.c) and shares no code
 * with src/bipmove.c. It is a hand port, NOT OpenCE's compiled code: tests/oracle/README.md describes the golden generator that builds OpenCE's
 * own sources. Port of:
 *   physics/collision_bsp.c   bsp3d_test_sphere_recursive, bsp2d_test_sphere_recursive, collision_surface_test_sphere, add_feature
 *   physics/collision_features.c   collision_features_from_{point,line,polygon,vertex,edge,surface}, *_test_vector, *_test_point
 *   physics/collisions.c   collision_get_features_in_sphere (structure part only), collision_move_point, collision_move_pill
 * Deliberately scalar C (no SH4ZAM) so the x87 style expressions stay as OpenCE writes them.
 * Differences from the scratchpad version: normalize leaves a vector alone below _real_epsilon like real_math.h:1325 (the scratchpad zeroed it);
 * the baked / AABB variants are gone; counters kept. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bipmove_oracle.h"

#define LONG_MIN_U 0x80000000u
#define REAL_EPS 0.0001f

typedef struct { uint32_t plane, child[2]; } n3_t;
typedef struct { float n[4]; } p3_t;           /* a b c d: n.p - d */
typedef struct { uint16_t flags; int16_t count; uint32_t first; } leaf_t;
typedef struct { uint32_t plane, root; } b2ref_t;
typedef struct { float n0, n1, d; uint32_t child[2]; } n2_t;
typedef struct { uint32_t plane, first_edge; uint8_t flags, breakable; int16_t material; } surf_t;
typedef struct { uint32_t v[2], e[2], s[2]; } edge_t;
typedef struct { float p[3]; uint32_t first_edge; } vert_t;

static struct { n3_t *n3; p3_t *pl; leaf_t *leaf; b2ref_t *b2r; n2_t *n2; surf_t *surf; edge_t *edge; vert_t *vert;
                uint32_t cn3, cpl, cleaf, cb2r, cn2, csurf, cedge, cvert; } B;

ora_stats_t ora_stats;

int ora_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char magic[4]; uint32_t c[8];
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "OCEB", 4) || fread(c, 4, 8, f) != 8) return -1;
    B.cn3 = c[0]; B.cpl = c[1]; B.cleaf = c[2]; B.cb2r = c[3]; B.cn2 = c[4]; B.csurf = c[5]; B.cedge = c[6]; B.cvert = c[7];
    B.n3 = malloc(c[0] * 12); B.pl = malloc(c[1] * 16); B.leaf = malloc(c[2] * 8); B.b2r = malloc(c[3] * 8); B.n2 = malloc(c[4] * 20);
    B.surf = malloc(c[5] * 12); B.edge = malloc(c[6] * 24); B.vert = malloc(c[7] * 16);
    int ok = fread(B.n3, 12, c[0], f) == c[0] && fread(B.pl, 16, c[1], f) == c[1] && fread(B.leaf, 8, c[2], f) == c[2] &&
             fread(B.b2r, 8, c[3], f) == c[3] && fread(B.n2, 20, c[4], f) == c[4] && fread(B.surf, 12, c[5], f) == c[5] &&
             fread(B.edge, 24, c[6], f) == c[6] && fread(B.vert, 16, c[7], f) == c[7];
    fclose(f);
    return ok ? 0 : -1;
}

/* ---- tiny math (OpenCE real_math conventions) ---- */
static inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline float mag2(const float *a) { return dot3(a, a); }
static inline void cross3(const float *a, const float *b, float *r) { float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; r[0] = x; r[1] = y; r[2] = z; }
static inline float normalize3(float *a) { float m = sqrtf(mag2(a)); if (!(REAL_EPS > fabsf(m))) { float k = 1.f / m; a[0] *= k; a[1] *= k; a[2] *= k; return m; } return 0; }
static inline float pdist(const p3_t *p, const float *pt) { return p->n[0] * pt[0] + p->n[1] * pt[1] + p->n[2] * pt[2] - p->n[3]; }
static void plane_of(uint32_t designator, p3_t *out) {
    const p3_t *p = &B.pl[designator & 0x7fffffffu];
    if (designator & LONG_MIN_U) { for (int i = 0; i < 4; i++) out->n[i] = -p->n[i]; } else *out = *p;
}
/* global_projection3d_mappings[axis][sign] */
static const int PM[3][2][2] = { { { 2, 1 }, { 1, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 } } };
static int proj_axis(const float *n) { float i = fabsf(n[0]), j = fabsf(n[1]), k = fabsf(n[2]); return (k >= j && k >= i) ? 2 : (j >= i ? 1 : 0); }
static void project(const float *p3, int axis, int sign, float *p2) { p2[0] = p3[PM[axis][sign][0]]; p2[1] = p3[PM[axis][sign][1]]; }

/* ---- collision_bsp_test_sphere ---- */
typedef struct { long surface_count; long surface[256]; long edge_count; long edge[256]; long vertex_count; long vertex[256]; long leaf_count; long leaf[256]; } sres_t;
typedef struct { const float *center; float radius; sres_t *r; int depth; uint32_t stack[128]; int axis, sign; float c2[2]; } sdata_t;

static void add_feature(long *count, long *idx, long v) {
    for (long i = 0; i < *count; i++) if (idx[i] == v) return;
    if (*count < 256) idx[(*count)++] = v;
}
static int fvis(const float *p0, const float *vec, const float *c, float r) {   /* fast_vector_intersects_sphere */
    float p[3] = { p0[0] - c[0], p0[1] - c[1], p0[2] - c[2] };
    float cc = dot3(p, p) - r * r;
    if (cc < 0) return 1;
    float b = dot3(vec, p);
    if (b >= 0) return 0;
    float a = dot3(vec, vec), disc = b * b - a * cc;
    if (disc <= 0) return 0;
    float nab = -a - b;
    if (nab < 0) return 1;
    return nab * nab < disc;
}
static void surface_test_sphere(sdata_t *d, uint32_t si) {
    ora_stats.surf_tests++;
    const surf_t *s = &B.surf[si];
    int hit = 0;
    float r2 = d->radius * d->radius;
    uint32_t e = s->first_edge; int guard = 0;
    do {
        const edge_t *ed = &B.edge[e];
        int rev = ed->s[1] == si;
        uint32_t vi = ed->v[rev];
        const float *v = B.vert[vi].p;
        float dx = v[0] - d->center[0], dy = v[1] - d->center[1], dz = v[2] - d->center[2];
        ora_stats.surf_edges++;
        if (dx * dx + dy * dy + dz * dz <= r2) { add_feature(&d->r->vertex_count, d->r->vertex, vi); hit = 1; }
        e = ed->e[rev];
    } while (e != s->first_edge && ++guard < 8);
    e = s->first_edge; guard = 0;
    do {
        const edge_t *ed = &B.edge[e];
        int rev = ed->s[1] == si;
        const float *v0 = B.vert[ed->v[rev]].p, *v1 = B.vert[ed->v[!rev]].p;
        float ev[3] = { v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2] };
        if (fvis(v0, ev, d->center, d->radius)) { add_feature(&d->r->edge_count, d->r->edge, e); hit = 1; }
        e = ed->e[rev];
    } while (e != s->first_edge && ++guard < 8);
    if (!hit) {
        e = s->first_edge; guard = 0;
        do {
            const edge_t *ed = &B.edge[e];
            int rev = ed->s[1] == si;
            const float *v0 = B.vert[ed->v[rev]].p, *v1 = B.vert[ed->v[!rev]].p;
            float p0[2], p1[2];
            project(v0, d->axis, d->sign, p0); project(v1, d->axis, d->sign, p1);
            float a[2] = { p0[0] - d->c2[0], p0[1] - d->c2[1] }, b[2] = { p1[0] - d->c2[0], p1[1] - d->c2[1] };
            if (a[0] * b[1] - a[1] * b[0] < 0) return;
            e = ed->e[rev];
        } while (e != s->first_edge && ++guard < 8);
    }
    add_feature(&d->r->surface_count, d->r->surface, si);
}
static void b2_sphere(sdata_t *d, uint32_t child) {
    while (!(child & LONG_MIN_U)) {
        ora_stats.b2_visits++;
        const n2_t *n = &B.n2[child];
        float dist = n->n0 * d->c2[0] + n->n1 * d->c2[1] - n->d;
        if (dist <= d->radius) b2_sphere(d, n->child[0]);
        if (!(dist >= -d->radius)) return;
        child = n->child[1];
    }
    if (child != 0xFFFFFFFFu) surface_test_sphere(d, child & 0x7fffffffu);
}
static void b3_sphere(sdata_t *d, uint32_t ni) {
    while (!(ni & LONG_MIN_U)) {
        ora_stats.b3_visits++;
        const n3_t *n = &B.n3[ni];
        float dist = pdist(&B.pl[n->plane], d->center);
        int reaches_second = dist < d->radius, child = dist > -d->radius;
        if (child && reaches_second) {
            d->stack[d->depth++] = n->plane | LONG_MIN_U;
            b3_sphere(d, n->child[0]);
            d->depth--;
            d->stack[d->depth++] = n->plane & 0x7fffffffu;
            b3_sphere(d, n->child[1]);
            d->depth--;
            return;
        }
        ni = n->child[child];
    }
    if (ni != 0xFFFFFFFFu) {
        uint32_t li = ni & 0x7fffffffu;
        const leaf_t *leaf = &B.leaf[li];
        ora_stats.leaves++;
        if (d->r->leaf_count < 256) d->r->leaf[d->r->leaf_count++] = li;
        for (uint32_t ri = leaf->first; ri < leaf->first + (uint32_t)leaf->count; ri++) {
            const b2ref_t *ref = &B.b2r[ri];
            ora_stats.b2refs++;
            for (int si = 0; si < d->depth; si++) {
                if (d->stack[si] == ref->plane) {
                    const p3_t *pl = &B.pl[ref->plane & 0x7fffffffu];
                    float pd = -pdist(pl, d->center);
                    float cp[3] = { pl->n[0] * pd + d->center[0], pl->n[1] * pd + d->center[1], pl->n[2] * pd + d->center[2] };
                    d->axis = proj_axis(pl->n);
                    d->sign = (pl->n[d->axis] > 0.f) != ((ref->plane & LONG_MIN_U) ? 1 : 0);
                    project(cp, d->axis, d->sign, d->c2);
                    b2_sphere(d, ref->root);
                    break;
                }
            }
        }
    }
}
static int bsp_test_sphere(const float *center, float radius, sres_t *r) {
    sdata_t d; memset(&d, 0, sizeof d);
    d.center = center; d.radius = radius; d.r = r;
    r->surface_count = r->edge_count = r->vertex_count = r->leaf_count = 0;
    b3_sphere(&d, 0);
    return r->surface_count > 0 || r->edge_count > 0;
}

/* ---- features ---- */
typedef struct { int32_t surface; uint8_t flags; float c[3], r; } sphere_t;
typedef struct { int32_t surface; uint8_t flags; float base[3], h[3], w; } cyl_t;
typedef struct { int32_t surface; uint8_t flags; float n[3], d, h; int axis, sign, count; float pt[8][2]; } prism_t;
enum { MAXF = 256 };
typedef struct { int cs, cc, cp; sphere_t s[MAXF]; cyl_t c[MAXF]; prism_t p[MAXF]; } flist_t;

static void f_point(const float *pt, float height, float width, int32_t surf, uint8_t flags, flist_t *f) {
    if (f->cs < MAXF) { sphere_t *s = &f->s[f->cs++]; s->surface = surf; s->flags = flags; memcpy(s->c, pt, 12); s->r = width; }
    if (height > 0) {
        float nh = pt[2] - height;
        if (f->cs < MAXF) { sphere_t *s = &f->s[f->cs++]; s->surface = surf; s->flags = flags; s->c[0] = pt[0]; s->c[1] = pt[1]; s->c[2] = nh; s->r = width; }
        if (f->cc < MAXF) { cyl_t *c = &f->c[f->cc++]; c->surface = surf; c->flags = flags; c->base[0] = pt[0]; c->base[1] = pt[1]; c->base[2] = nh; c->h[0] = c->h[1] = 0; c->h[2] = height; c->w = width; }
    }
}
static void f_line(const float *pt, const float *vec, float height, float width, int32_t surf, uint8_t flags, flist_t *f) {
    if (f->cc < MAXF) { cyl_t *c = &f->c[f->cc++]; c->surface = surf; c->flags = flags; memcpy(c->base, pt, 12); memcpy(c->h, vec, 12); c->w = width; }
    if (height > 0) {
        if (f->cc < MAXF) { cyl_t *c = &f->c[f->cc++]; c->surface = surf; c->flags = flags; c->base[0] = pt[0]; c->base[1] = pt[1]; c->base[2] = pt[2] - height; memcpy(c->h, vec, 12); c->w = width; }
        float n[2] = { -vec[1], vec[0] };
        float m = sqrtf(n[0] * n[0] + n[1] * n[1]);
        if (m > REAL_EPS) {
            n[0] /= m; n[1] /= m;
            float pdist2 = pt[0] * n[0] + pt[1] * n[1];
            float pts[4][3];
            memcpy(pts[0], pt, 12);
            pts[1][0] = pt[0] + vec[0]; pts[1][1] = pt[1] + vec[1]; pts[1][2] = pt[2] + vec[2];
            memcpy(pts[2], pts[1], 12); pts[2][2] -= height;
            memcpy(pts[3], pt, 12); pts[3][2] -= height;
            for (int side = 0; side < 2; side++) {
                if (f->cp < MAXF) {
                    prism_t *p = &f->p[f->cp++];
                    p->surface = surf; p->flags = flags;
                    float s = side ? -1.f : 1.f;
                    p->n[0] = s * n[0]; p->n[1] = s * n[1]; p->n[2] = 0; p->d = s * pdist2; p->h = width;
                    p->axis = proj_axis(p->n); p->sign = p->n[p->axis] > 0.f; p->count = 4;
                    for (int i = 0; i < 4; i++) project(pts[i], p->axis, p->sign, p->pt[i]);
                }
                float tmp[3]; memcpy(tmp, pts[1], 12); memcpy(pts[1], pts[3], 12); memcpy(pts[3], tmp, 12);
            }
        }
    }
}
static void f_polygon(int count, const float pts[][3], const p3_t *plane, float height, float width, int32_t surf, uint8_t flags, flist_t *f) {
    if (count > 8) count = 8;
    if (count < 3) return;
    if (f->cp >= MAXF) return;
    prism_t *p = &f->p[f->cp++];
    p->surface = surf; p->flags = flags;
    memcpy(p->n, plane->n, 12); p->d = plane->n[3]; p->h = width;
    p->axis = proj_axis(p->n); p->sign = p->n[p->axis] > 0.f; p->count = count;
    for (int i = 0; i < count; i++) project(pts[i], p->axis, p->sign, p->pt[i]);
    if (height > 0 && plane->n[2] < 0.f) {
        p->d -= height * p->n[2];
        if (p->axis != 2) {
            int comp = PM[p->axis][p->sign][1] == 2;
            for (int i = 0; i < count; i++) p->pt[i][comp] -= height;
        }
    }
}
static void feat_vertex(uint32_t vi, float height, float width, flist_t *f) {
    const vert_t *v = &B.vert[vi];
    const edge_t *e = &B.edge[v->first_edge];
    const surf_t *s = &B.surf[e->s[0]];
    f_point(v->p, height, width, (int32_t)e->s[0], s->flags, f);
}
static void feat_edge(uint32_t ei, float height, float width, flist_t *f) {
    const edge_t *e = &B.edge[ei];
    const surf_t *s0 = &B.surf[e->s[0]], *s1 = &B.surf[e->s[1]];
    if (s0->plane == s1->plane) return;
    const vert_t *v0 = &B.vert[e->v[0]], *v1 = &B.vert[e->v[1]];
    uint32_t i0 = s0->plane & 0x7fffffffu, i1 = s1->plane & 0x7fffffffu;
    int neg0 = (s0->plane & LONG_MIN_U) != 0, neg1 = (s1->plane & LONG_MIN_U) != 0;
    float vec[3] = { v1->p[0] - v0->p[0], v1->p[1] - v0->p[1], v1->p[2] - v0->p[2] }, tmp[3];
    int valid;
    cross3(B.pl[i0].n, B.pl[i1].n, tmp);
    float triple = dot3(tmp, vec);
    if (i0 == i1) valid = 1;
    else if (neg0 == neg1) valid = triple > -REAL_EPS;
    else valid = triple < REAL_EPS;
    if (valid) f_line(v0->p, vec, height, width, (int32_t)e->s[0], s0->flags, f);
}
static void feat_surface(uint32_t si, float height, float width, flist_t *f) {
    const surf_t *s = &B.surf[si];
    float pts[8][3]; int n = 0;
    uint32_t e = s->first_edge;
    do {
        const edge_t *ed = &B.edge[e];
        int rev = ed->s[1] == si;
        memcpy(pts[n++], B.vert[ed->v[rev]].p, 12);
        e = ed->e[rev];
    } while (e != s->first_edge && n < 8);
    p3_t pl; plane_of(s->plane, &pl);
    f_polygon(n, (const float (*)[3])pts, &pl, height, width, (int32_t)si, s->flags, f);
}

/* ---- feature tests (collision_features.c) ---- */
typedef struct { float t; float point[3]; p3_t plane; int32_t surface; uint8_t flags; } cplane_t;

static int sphere_tv(const sphere_t *s, const float *pt, const float *vec, float *t, p3_t *pl) {
    float w[3] = { s->c[0] - pt[0], s->c[1] - pt[1], s->c[2] - pt[2] };
    float dist = mag2(w) - s->r * s->r;
    int res = 0;
    if (dist <= 0) { *t = 0; res = 1; }
    else {
        float proj = dot3(w, vec);
        if (proj > 0) {
            float vs = mag2(vec), disc = proj * proj - vs * dist;
            if (disc >= 0) { proj -= sqrtf(disc); if (proj <= vs) { *t = proj / vs; res = 1; } }
        }
    }
    if (res) {
        float on[3] = { vec[0] * *t - w[0], vec[1] * *t - w[1], vec[2] * *t - w[2] };
        if (normalize3(on) == 0) { on[0] = on[1] = 0; on[2] = 1; }
        memcpy(pl->n, on, 12); pl->n[3] = dot3(s->c, on) + s->r;
    }
    return res;
}
static int cyl_tv(const cyl_t *c, const float *pt, const float *vec, float *t, p3_t *pl) {
    float hs = mag2(c->h), hv = dot3(c->h, vec), vs = mag2(vec);
    float qa = hs * vs - hv * hv;
    if (qa == 0) return 0;
    float w[3] = { pt[0] - c->base[0], pt[1] - c->base[1], pt[2] - c->base[2] };
    float vw = dot3(vec, w), hw = dot3(c->h, w), ws = mag2(w), wsq = c->w * c->w;
    float qb = hw * hv - hs * vw, qc = (ws - wsq) * hs - hw * hw;
    float disc = qb * qb - qa * qc;
    if (disc < 0) return 0;
    disc = sqrtf(disc);
    float inv = 1.f / qa, mn = (qb - disc) * inv, mx = (qb + disc) * inv;
    if (mn > 1.f || mx < 0.f) return 0;
    if (mn < 0) mn = 0;
    if (mx > 1) mx = 1;
    if (hv != 0.f) {
        float bt = -hw / hv, tt = (hs - hw) / hv;
        if (hv > 0) { if (mn < bt) mn = bt; mx = fminf(mx, tt); }
        else { if (mn < tt) mn = tt; mx = fminf(mx, bt); }
        if (mn > mx) return 0;
    } else if (hw < 0.f || hw > hs) return 0;
    *t = mn;
    float pov[3] = { w[0] + vec[0] * mn, w[1] + vec[1] * mn, w[2] + vec[2] * mn };
    float ht = -(dot3(pov, c->h) / hs);
    float n[3] = { pov[0] + c->h[0] * ht, pov[1] + c->h[1] * ht, pov[2] + c->h[2] * ht };
    if (normalize3(n) == 0) { n[0] = 1; n[1] = n[2] = 0; }
    memcpy(pl->n, n, 12); pl->n[3] = dot3(c->base, n) + c->w;
    return 1;
}
static int prism_tv(const prism_t *p, const float *pt, const float *vec, float *t, p3_t *pl) {
    float t_out = 0, t_in = 1;
    float d = p->n[0] * pt[0] + p->n[1] * pt[1] + p->n[2] * pt[2] - p->d;
    float vn = p->n[2] * vec[2]; vn += p->n[1] * vec[1]; vn += p->n[0] * vec[0];
    if (vn != 0.f) {
        float oovn = 1.f / vn, t0 = -oovn * d, t1 = -oovn * (d - p->h);
        if (vn > 0) { if (t_out < t0) t_out = t0; t_in = fminf(t_in, t1); }
        else { if (t_out < t1) t_out = t1; t_in = fminf(t_in, t0); }
        if (t_out > t_in) return 0;
    } else if (d < 0 || d >= p->h) return 0;
    float p3[3] = { pt[0] - p->n[0] * d, pt[1] - p->n[1] * d, pt[2] - p->n[2] * d };
    float v3[3] = { vec[0] - p->n[0] * vn, vec[1] - p->n[1] * vn, vec[2] - p->n[2] * vn };
    float p2[2], v2[2];
    project(p3, p->axis, p->sign, p2); project(v3, p->axis, p->sign, v2);
    for (int i = 0; i < p->count; i++) {
        int ni = i + 1 >= p->count ? 0 : i + 1;
        const float *a = p->pt[i], *b = p->pt[ni];
        float w[2] = { b[0] - a[0], b[1] - a[1] }, x[2] = { p2[0] - a[0], p2[1] - a[1] };
        float vw = v2[0] * w[1] - v2[1] * w[0], wx = w[0] * x[1] - w[1] * x[0];
        if (vw != 0.f) {
            float te = wx / vw;
            if (vw < 0) { if (t_out < te) t_out = te; } else { if (t_in > te) t_in = te; }
            if (t_out > t_in) return 0;
        } else if (wx < 0.f) return 0;
    }
    *t = t_out;
    memcpy(pl->n, p->n, 12); pl->n[3] = p->d + p->h;
    return 1;
}
static int features_test_vector(const flist_t *f, const float *pt, const float *vec, cplane_t *c) {
    float best = 3.4e38f, t; p3_t pl, bp; int bt = -1, bi = -1;
    for (int ty = 0; ty < 3; ty++) {
        int n = ty == 0 ? f->cs : ty == 1 ? f->cc : f->cp;
        for (int i = 0; i < n; i++) {
            ora_stats.feature_tests++;
            int hit = ty == 0 ? sphere_tv(&f->s[i], pt, vec, &t, &pl) : ty == 1 ? cyl_tv(&f->c[i], pt, vec, &t, &pl) : prism_tv(&f->p[i], pt, vec, &t, &pl);
            if (hit && best > t && dot3(vec, pl.n) < -REAL_EPS) { best = t; bt = ty; bi = i; bp = pl; }
        }
    }
    if (bt >= 0) {
        c->t = best;
        for (int k = 0; k < 3; k++) c->point[k] = pt[k] + vec[k] * best;
        c->plane = bp;
        c->surface = bt == 0 ? f->s[bi].surface : bt == 1 ? f->c[bi].surface : f->p[bi].surface;
        c->flags = bt == 0 ? f->s[bi].flags : bt == 1 ? f->c[bi].flags : f->p[bi].flags;
        return 1;
    }
    c->t = 1.f;
    for (int k = 0; k < 3; k++) c->point[k] = pt[k] + vec[k];
    return 0;
}

/* ---- collision_move_point / collision_move_pill ---- */
static void clip_vel_plane(const float *v, const p3_t *pl, float *out) { float d = -dot3(v, pl->n); for (int k = 0; k < 3; k++) out[k] = pl->n[k] * d + v[k]; }
static void clip_pos_plane(const float *p, const p3_t *pl, float *out) { float d = -pdist(pl, p); for (int k = 0; k < 3; k++) out[k] = pl->n[k] * d + p[k]; }
static void clip_pos_line(const float *pos, const float *pt, const float *vec, float *out) {
    float off[3] = { pos[0] - pt[0], pos[1] - pt[1], pos[2] - pt[2] };
    float t = dot3(off, vec) / mag2(vec);
    for (int k = 0; k < 3; k++) out[k] = pt[k] + vec[k] * t;
}
static void clip_vel_line(const float *v, const float *vec, float *out) { float s = dot3(v, vec) / mag2(vec); for (int k = 0; k < 3; k++) out[k] = vec[k] * s; }
static int line_from_planes(const p3_t *a, const p3_t *b, float *point, float *dir) {
    float ld[3];
    cross3(a->n, b->n, dir);
    float det = mag2(dir);
    if (fabsf(det) < REAL_EPS) return 0;
    cross3(b->n, dir, ld);
    float dist = a->n[3];
    for (int k = 0; k < 3; k++) point[k] = ld[k] * dist;
    cross3(dir, a->n, ld);
    dist = b->n[3];
    float inv = 1.f / det;
    for (int k = 0; k < 3; k++) point[k] = (ld[k] * dist + point[k]) * inv;
    return 1;
}
static int point_from_planes(const p3_t *a, const p3_t *b, const p3_t *c, float *point) {
    float cr[3];
    cross3(a->n, b->n, cr);
    float det = dot3(cr, c->n);
    if (fabsf(det) < REAL_EPS) return 0;
    cross3(b->n, c->n, cr);
    float dist = a->n[3];
    for (int k = 0; k < 3; k++) point[k] = cr[k] * dist;
    cross3(c->n, a->n, cr);
    dist = b->n[3];
    for (int k = 0; k < 3; k++) point[k] = cr[k] * dist + point[k];
    cross3(a->n, b->n, cr);
    dist = c->n[3];
    det = 1.f / det;
    for (int k = 0; k < 3; k++) point[k] = (cr[k] * dist + point[k]) * det;
    return 1;
}

static int move_point(const float *old_pos, const float *old_vel, const flist_t *f, float *new_pos, float *new_vel, int max_c, cplane_t *col) {
    int count = 0, clip_count = 0, clip_idx[3] = { 0 };
    float pos[3], vel[3] = { old_vel[0], old_vel[1], old_vel[2] };
    float cpos[3] = { old_pos[0], old_pos[1], old_pos[2] }, cvel[3] = { old_vel[0], old_vel[1], old_vel[2] };
    p3_t clip_plane; float line_pt[3] = { 0 }, line_vec[3] = { 0 }, clip_point[3] = { 0 };
    memset(&clip_plane, 0, sizeof clip_plane);
    while (!(fabsf(cvel[0]) < REAL_EPS && fabsf(cvel[1]) < REAL_EPS && fabsf(cvel[2]) < REAL_EPS)) {
        cplane_t *c = &col[count];
        ora_stats.mp_iter++;
        if (features_test_vector(f, cpos, cvel, c)) {
            int nci[3], ncc;
            count++;
            memcpy(pos, c->point, 12);
            for (int k = 0; k < 3; k++) vel[k] *= 1.f - c->t;
            ncc = 1; nci[0] = count - 1;
            clip_plane = col[nci[0]].plane;
            clip_vel_plane(vel, &clip_plane, cvel);
            clip_pos_plane(pos, &clip_plane, cpos);
            if (clip_count > 0) {
                if (dot3(cvel, col[clip_idx[0]].plane.n) < -REAL_EPS && line_from_planes(&col[nci[0]].plane, &col[clip_idx[0]].plane, line_pt, line_vec)) {
                    ncc = 2; nci[1] = clip_idx[0];
                    clip_vel_line(vel, line_vec, cvel);
                    clip_pos_line(pos, line_pt, line_vec, cpos);
                    if (clip_count > 1) {
                        if (dot3(cvel, col[clip_idx[1]].plane.n) < -REAL_EPS && point_from_planes(&col[nci[0]].plane, &col[nci[1]].plane, &col[clip_idx[1]].plane, clip_point)) {
                            ncc = 3; nci[2] = clip_idx[1];
                            cvel[0] = cvel[1] = cvel[2] = 0;
                            memcpy(cpos, clip_point, 12);
                        }
                    }
                } else if (clip_count > 1 && dot3(cvel, col[clip_idx[1]].plane.n) < -REAL_EPS && line_from_planes(&col[nci[0]].plane, &col[clip_idx[1]].plane, line_pt, line_vec)) {
                    ncc = 2; nci[1] = clip_idx[1];
                    clip_vel_line(vel, line_vec, cvel);
                    clip_pos_line(pos, line_pt, line_vec, cpos);
                }
            }
            clip_count = ncc;
            memcpy(clip_idx, nci, ncc * sizeof(int));
        } else { memcpy(cpos, c->point, 12); break; }
        if (count >= max_c) break;
    }
    memcpy(new_pos, cpos, 12);
    switch (clip_count) {
    case 0: memcpy(new_vel, old_vel, 12); break;
    case 1: clip_vel_plane(old_vel, &clip_plane, new_vel); break;
    case 2: clip_vel_line(old_vel, line_vec, new_vel); break;
    default: new_vel[0] = new_vel[1] = new_vel[2] = 0; break;
    }
    if (clip_count > 1 && count < max_c) {
        cplane_t *c = &col[count++];
        float min_k = 0; int steep = -1;
        c->t = col[clip_idx[clip_count - 1]].t;
        memcpy(c->point, col[clip_idx[clip_count - 1]].point, 12);
        c->surface = -1; c->flags = 0;
        for (int i = 0; i < clip_count; i++) { const cplane_t *cc = &col[clip_idx[i]]; if (cc->plane.n[2] < min_k) { min_k = cc->plane.n[2]; steep = i; } }
        if (clip_count == 2) {
            if (steep >= 0) { const cplane_t *st = &col[clip_idx[steep]]; if (steep == 0) cross3(line_vec, st->plane.n, c->plane.n); else cross3(st->plane.n, line_vec, c->plane.n); }
            else { float s = -(line_vec[2] / mag2(line_vec)); for (int k = 0; k < 3; k++) c->plane.n[k] = (k == 2 ? 1.f : 0.f) + line_vec[k] * s; }
            if (normalize3(c->plane.n) != 0.f) c->plane.n[3] = dot3(line_pt, c->plane.n); else count--;
        } else {
            if (steep >= 0) {
                const cplane_t *st = &col[clip_idx[steep]];
                float s = -st->plane.n[2];
                for (int k = 0; k < 3; k++) c->plane.n[k] = (k == 2 ? 1.f : 0.f) + st->plane.n[k] * s;
                if (normalize3(c->plane.n) != 0.f) c->plane.n[3] = dot3(clip_point, c->plane.n); else count--;
            } else { c->plane.n[0] = c->plane.n[1] = 0; c->plane.n[2] = 1; c->plane.n[3] = dot3(clip_point, c->plane.n); }
        }
    }
    return count;
}


int ora_move_pill(const float *position, const float *velocity, float height, float radius, float *clipped_position, float *clipped_velocity, int max_c, ora_hit_t *hits) {
    static flist_t f; static cplane_t col[16];
    float center[3] = { position[0] + velocity[0] * 0.5f, position[1] + velocity[1] * 0.5f, height * 0.5f + (position[2] + velocity[2] * 0.5f) };
    float sr = sqrtf(mag2(velocity)) * 0.5f + height * 0.5f + radius + 0.0625f;
    sres_t r;
    f.cs = f.cc = f.cp = 0;
    int result = 0;
    ora_stats.calls++;
    int got = bsp_test_sphere(center, sr, &r);
    if (got) {
        for (long i = 0; i < r.vertex_count; i++) feat_vertex((uint32_t)r.vertex[i], height, radius, &f);
        for (long i = 0; i < r.edge_count; i++) feat_edge((uint32_t)r.edge[i], height, radius, &f);
        for (long i = 0; i < r.surface_count; i++) feat_surface((uint32_t)r.surface[i], height, radius, &f);
    }
    ora_stats.f_sphere += f.cs; ora_stats.f_cyl += f.cc; ora_stats.f_prism += f.cp;
    ora_stats.q_vertex += r.vertex_count; ora_stats.q_edge += r.edge_count; ora_stats.q_surface += r.surface_count;
    if (f.cs || f.cc || f.cp) {
        result = move_point(position, velocity, &f, clipped_position, clipped_velocity, max_c, col);
        for (int i = 0; i < result && i < max_c; i++) { memcpy(hits[i].normal, col[i].plane.n, 12); hits[i].d = col[i].plane.n[3]; hits[i].t = col[i].t; hits[i].surface = col[i].surface; hits[i].flags = col[i].flags; memcpy(hits[i].point, col[i].point, 12); }
    } else {
        for (int k = 0; k < 3; k++) clipped_position[k] = position[k] + velocity[k];
        memcpy(clipped_velocity, velocity, 12);
    }
    return result;
}


/* collision_features_test_point depth (collision_features.c:513-594, *_test_point 702-821): the deepest feature the point is inside */
static int sphere_tp(const sphere_t *s, const float *p, float *depth) {
    float w[3] = { p[0] - s->c[0], p[1] - s->c[1], p[2] - s->c[2] };
    float d2 = mag2(w);
    if (d2 < s->r * s->r) { *depth = s->r - sqrtf(d2); return 1; }
    return 0;
}
static int cyl_tp(const cyl_t *c, const float *p, float *depth) {
    float w[3] = { p[0] - c->base[0], p[1] - c->base[1], p[2] - c->base[2] };
    float hd = dot3(w, c->h);
    if (hd >= 0) {
        float hs = mag2(c->h);
        if (hd <= hs && mag2(w) * hs - hd * hd < c->w * c->w * hs) {
            float n[3];
            if (hs > 0) { float k = hd / hs; for (int i = 0; i < 3; i++) n[i] = w[i] - c->h[i] * k; } else memcpy(n, w, 12);
            float rd = normalize3(n);
            *depth = c->w - rd; return 1;
        }
    }
    return 0;
}
static int prism_tp(const prism_t *p, const float *pt, float *depth) {
    float d = p->n[0] * pt[0] + p->n[1] * pt[1] + p->n[2] * pt[2] - p->d;
    if (d >= 0 && d < p->h) {
        float on[3] = { pt[0] - p->n[0] * d, pt[1] - p->n[1] * d, pt[2] - p->n[2] * d }, p2[2];
        project(on, p->axis, p->sign, p2);
        for (int i = 0; i < p->count; i++) {
            int ni = i + 1 < p->count ? i + 1 : 0;
            float a[2] = { p->pt[i][0] - p2[0], p->pt[i][1] - p2[1] }, b[2] = { p->pt[ni][0] - p2[0], p->pt[ni][1] - p2[1] };
            if (a[0] * b[1] - a[1] * b[0] < 0) return 0;
        }
        *depth = p->h - d; return 1;
    }
    return 0;
}
float ora_depth(const float *base, float height, float radius, float *normal_out) {
    (void)normal_out;
    static flist_t f; sres_t r;
    f.cs = f.cc = f.cp = 0;
    if (bsp_test_sphere(base, radius + 0.0625f + height * 0.5f, &r)) {
        for (long i = 0; i < r.vertex_count; i++) feat_vertex((uint32_t)r.vertex[i], height, radius, &f);
        for (long i = 0; i < r.edge_count; i++) feat_edge((uint32_t)r.edge[i], height, radius, &f);
        for (long i = 0; i < r.surface_count; i++) feat_surface((uint32_t)r.surface[i], height, radius, &f);
    }
    float best = 0, dep;
    for (int i = 0; i < f.cs; i++) if (sphere_tp(&f.s[i], base, &dep) && dep > best) best = dep;
    for (int i = 0; i < f.cc; i++) if (cyl_tp(&f.c[i], base, &dep) && dep > best) best = dep;
    for (int i = 0; i < f.cp; i++) if (prism_tp(&f.p[i], base, &dep) && dep > best) best = dep;
    return best;
}


/* independent check: exact distance from p to the union of surface polygons (fan triangles), only counting surfaces p is in front of */
static float pt_tri_dist2(const float *p, const float *a, const float *b, const float *c) {
    float ab[3] = { b[0]-a[0], b[1]-a[1], b[2]-a[2] }, ac[3] = { c[0]-a[0], c[1]-a[1], c[2]-a[2] }, ap[3] = { p[0]-a[0], p[1]-a[1], p[2]-a[2] };
    float d1 = dot3(ab, ap), d2 = dot3(ac, ap);
    float q[3];
    if (d1 <= 0 && d2 <= 0) { memcpy(q, a, 12); goto done; }
    float bp[3] = { p[0]-b[0], p[1]-b[1], p[2]-b[2] };
    float d3 = dot3(ab, bp), d4 = dot3(ac, bp);
    if (d3 >= 0 && d4 <= d3) { memcpy(q, b, 12); goto done; }
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { float v = d1 / (d1 - d3); for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v; goto done; }
    float cp[3] = { p[0]-c[0], p[1]-c[1], p[2]-c[2] };
    float d5 = dot3(ab, cp), d6 = dot3(ac, cp);
    if (d6 >= 0 && d5 <= d6) { memcpy(q, c, 12); goto done; }
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { float w = d2 / (d2 - d6); for (int k = 0; k < 3; k++) q[k] = a[k] + ac[k] * w; goto done; }
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { float w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int k = 0; k < 3; k++) q[k] = b[k] + (c[k] - b[k]) * w; goto done; }
    { float denom = 1.f / (va + vb + vc), v = vb * denom, w = vc * denom; for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w; }
done:
    return (p[0]-q[0])*(p[0]-q[0]) + (p[1]-q[1])*(p[1]-q[1]) + (p[2]-q[2])*(p[2]-q[2]);
}
float ora_bruteforce_depth(const float *p, float radius) {
    float best2 = radius * radius;
    for (uint32_t si = 0; si < B.csurf; si++) {
        const surf_t *s = &B.surf[si];
        float pts[8][3]; int n = 0;
        uint32_t e = s->first_edge;
        do { const edge_t *ed = &B.edge[e]; int rev = ed->s[1] == si; memcpy(pts[n++], B.vert[ed->v[rev]].p, 12); e = ed->e[rev]; } while (e != s->first_edge && n < 8);
        p3_t pl; plane_of(s->plane, &pl);
        if (pdist(&pl, p) < 0) continue;
        for (int i = 1; i + 1 < n; i++) { float d2 = pt_tri_dist2(p, pts[0], pts[i], pts[i + 1]); if (d2 < best2) best2 = d2; }
    }
    return radius - sqrtf(best2);
}

/* point-in-solid with the same (non-surface) hull: leaf descent through bsp3d; NONE child = solid */
int ora_point_solid(const float *p) {
    uint32_t ni = 0;
    while (!(ni & LONG_MIN_U)) { const n3_t *n = &B.n3[ni]; ni = n->child[pdist(&B.pl[n->plane], p) >= 0]; }
    return ni == 0xFFFFFFFFu;
}
