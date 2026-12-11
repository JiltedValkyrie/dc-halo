/* Closed-door portal gate (docs/archive/graphics/CULLING.md "Closed doors"): the pure decision logic, portable (host tested by tests/portal_door_test.c,
 * tests/test_portal_door.py). No KOS, PVR or level.c state in here.
 *
 * Dreamcast DEPARTURE from OpenCE. structure_visibility_traverse_cluster (structure_visibility.c:1747-1822) floods through every
 * camera facing portal whose neighbour is in the PVS and takes no door input: a closed door is only an opaque object that the depth buffer
 * resolves. The SH4 transforms every vertex (no vertex shader), and the cryo bay start spends about half its BSP vertices on rooms behind
 * four closed doors. So level.c portal_walk does not flood a portal while a closed machine covers it.
 * Smallest adaptation: a portal is skipped only when (1) at BSP load a door machine placement was found whose drawn geometry covers the
 * portal polygon seen from both sides (portal_door_pick: every shader opaque, every geometry, culled faces respected), and (2) at run time that
 * machine exists, is at its bind pose (position 0, velocity 0, full power: exactly the "not device_posed" test of level.c), is within its draw
 * reach, was drawn whole by the last opaque pass (every part textured, list room), and the eye is not at the portal. Any doubt floods as OpenCE does.
 * What the camera sees directly next to a gated door (frame, sill, the wall around the doorway: owned by the rooms behind it) is kept by the leak rule below.
 * Remaining difference: the 0.02 wu next to the door's edge and 0.5% of the doorway are not required to be covered, views the leak radius does not reach,
 * and a door the object budget drops or that lacks a texture shows the sky colour in its opening for the frame it happens in (docs/archive/graphics/CULLING.md). */
#ifndef PORTAL_DOOR_H
#define PORTAL_DOOR_H
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define PORTAL_DOOR_GRID 32                                         /* sample points per axis over the portal's bounding rectangle */
#define PORTAL_DOOR_POINTS (PORTAL_DOOR_GRID * PORTAL_DOOR_GRID)
#define PORTAL_DOOR_VERTS 32                                        /* most portal vertices a gate is built for (level.c walks 16) */
#define PORTAL_DOOR_MIN_POINTS 24                                   /* fewer interior samples: the portal is a sliver, not gated */
#define PORTAL_DOOR_MARGIN 0.02f                                    /* wu: samples closer than this to a portal edge are not counted (the door meets the frame there) */
#define PORTAL_DOOR_PLANE 0.2f                                      /* wu: only triangles within this of the portal plane count as the door (a10 doors sit 0.05 to 0.15 off it) */
#define PORTAL_DOOR_PLANE_BLAST 0.35f                               /* wu: the same for a glass_ok door: the a10 blast doors sit 0.10 to 0.29 behind their portal (recessed in the frame) */
#define PORTAL_DOOR_COVER 0.995f                                    /* share of samples every geometry must cover, from each side */
#define PORTAL_DOOR_NEAR 0.8f                                       /* wu: the machine origin to the portal centroid */
#define PORTAL_DOOR_EYE 0.5f                                        /* wu: the eye this close to the portal's box: always flood */
#define PORTAL_DOOR_REACH 0.9f                                      /* share of the draw reach inside which the door is surely drawn */
#define PORTAL_DOOR_SHADER_STRIDE 16                                /* DCMD records (tools/assets/convert_models.py) */
#define PORTAL_DOOR_GEOM_STRIDE 8
#define PORTAL_DOOR_PART_STRIDE 40
#define PORTAL_DOOR_VERTEX_STRIDE 24
#define PORTAL_DOOR_PART_CINEMA_ONLY 0x8000u                        /* part flag: drawn in cutscenes only */

/* The portal polygon as a grid of sample points in its own plane: origin o, in-plane axes u and v, normal n (u x v = n). */
typedef struct {
    float o[3], u[3], v[3], n[3];
    float lo[2], step[2];
    uint16_t points;                              /* valid samples */
    uint8_t valid[PORTAL_DOOR_POINTS];            /* inside the polygon by PORTAL_DOOR_MARGIN */
    uint8_t hit[2][PORTAL_DOOR_POINTS];           /* covered by a door triangle that blocks the view from the +n side [0] / the -n side [1] */
} portal_door_grid_t;

static inline shz_vec3_t portal_door_v3(const float *p) { return shz_vec3_init(p[0], p[1], p[2]); }

/* Builds the sample grid of a convex portal polygon (pv: x y z per vertex). 0 when it is not usable (degenerate, concave, too small). */
static inline int portal_door_grid_init(portal_door_grid_t *g, const float *pv, uint32_t n) {
    if (n < 3 || n > PORTAL_DOOR_VERTS) return 0;
    dce_memset(g, 0, sizeof(*g));
    shz_vec3_t c = shz_vec3_init(0.0f, 0.0f, 0.0f);
    float nx = 0.0f, ny = 0.0f, nz = 0.0f, best_len2 = 0.0f;
    shz_vec3_t axis = shz_vec3_init(0.0f, 0.0f, 0.0f);
    for (uint32_t i = 0; i < n; i++) {
        const float *a = pv + 3 * i, *b = pv + 3 * ((i + 1) % n);
        c = shz_vec3_add(c, portal_door_v3(a));
        nx += (a[1] - b[1]) * (a[2] + b[2]);   /* Newell: the first three corners may be collinear */
        ny += (a[2] - b[2]) * (a[0] + b[0]);
        nz += (a[0] - b[0]) * (a[1] + b[1]);
        shz_vec3_t e = shz_vec3_sub(portal_door_v3(b), portal_door_v3(a));
        float l2 = shz_vec3_magnitude_sqr(e);
        if (l2 > best_len2) { best_len2 = l2; axis = e; }
    }
    c = shz_vec3_scale(c, 1.0f / (float)n);
    shz_vec3_t nv = shz_vec3_init(nx, ny, nz);
    if (shz_vec3_magnitude_sqr(nv) < 1e-6f || best_len2 < 1e-6f) return 0;
    nv = shz_vec3_normalize_safe(nv);
    shz_vec3_t uv = shz_vec3_sub(axis, shz_vec3_scale(nv, shz_vec3_dot(axis, nv)));
    if (shz_vec3_magnitude_sqr(uv) < 1e-8f) return 0;
    uv = shz_vec3_normalize_safe(uv);
    shz_vec3_t vv = shz_vec3_cross(nv, uv);
    g->o[0] = c.x; g->o[1] = c.y; g->o[2] = c.z;
    g->n[0] = nv.x; g->n[1] = nv.y; g->n[2] = nv.z;
    g->u[0] = uv.x; g->u[1] = uv.y; g->u[2] = uv.z;
    g->v[0] = vv.x; g->v[1] = vv.y; g->v[2] = vv.z;
    float p[PORTAL_DOOR_VERTS][2], lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, area2 = 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        shz_vec3_t d = shz_vec3_sub(portal_door_v3(pv + 3 * i), c);
        p[i][0] = shz_vec3_dot(d, uv);
        p[i][1] = shz_vec3_dot(d, vv);
        for (int k = 0; k < 2; k++) {
            if (p[i][k] < lo[k]) lo[k] = p[i][k];
            if (p[i][k] > hi[k]) hi[k] = p[i][k];
        }
    }
    for (uint32_t i = 0; i < n; i++) {
        const float *a = p[i], *b = p[(i + 1) % n];
        area2 += shz_vec2_cross(shz_vec2_init(a[0], a[1]), shz_vec2_init(b[0], b[1]));
    }
    if (shz_fabsf(area2) < 1e-4f) return 0;
    float sign = area2 > 0.0f ? 1.0f : -1.0f;
    for (uint32_t i = 0; i < n; i++) {   /* convex: every turn the same way (the margin test below is a half-plane test per edge) */
        const float *a = p[i], *b = p[(i + 1) % n], *d = p[(i + 2) % n];
        if (sign * shz_vec2_cross(shz_vec2_init(b[0] - a[0], b[1] - a[1]), shz_vec2_init(d[0] - b[0], d[1] - b[1])) < -1e-6f) return 0;
    }
    for (int k = 0; k < 2; k++) {
        g->lo[k] = lo[k];
        g->step[k] = (hi[k] - lo[k]) / (float)PORTAL_DOOR_GRID;
        if (g->step[k] < 1e-4f) return 0;
    }
    for (int j = 0; j < PORTAL_DOOR_GRID; j++)
        for (int i = 0; i < PORTAL_DOOR_GRID; i++) {
            float x = lo[0] + ((float)i + 0.5f) * g->step[0], y = lo[1] + ((float)j + 0.5f) * g->step[1];
            int inside = 1;
            for (uint32_t e = 0; e < n && inside; e++) {
                const float *a = p[e], *b = p[(e + 1) % n];
                float ex = b[0] - a[0], ey = b[1] - a[1], len = shz_vec2_magnitude(shz_vec2_init(ex, ey));
                if (len < 1e-6f) continue;
                inside = sign * shz_vec2_cross(shz_vec2_init(ex, ey), shz_vec2_init(x - a[0], y - a[1])) >= PORTAL_DOOR_MARGIN * len;
            }
            g->valid[j * PORTAL_DOOR_GRID + i] = (uint8_t)inside;
            g->points = (uint16_t)(g->points + inside);
        }
    return g->points >= PORTAL_DOOR_MIN_POINTS;
}

/* Box of the portal's vertices. */
static inline void portal_door_bounds(const float *pv, uint32_t n, float lo[3], float hi[3]) {
    for (int k = 0; k < 3; k++) { lo[k] = 1e30f; hi[k] = -1e30f; }
    for (uint32_t i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) {
            if (pv[3 * i + k] < lo[k]) lo[k] = pv[3 * i + k];
            if (pv[3 * i + k] > hi[k]) hi[k] = pv[3 * i + k];
        }
}

/* Marks the grid samples a placed triangle list covers. vertices: 24 byte DCMD records (x y z first), idx: u16 triangle list relative to
 * the part (vcount vertices). world = pos + scale * r (row major) * model point. culled: back faces are not drawn (DCMD version >= 1 and the
 * shader not two sided), so a triangle blocks the view from the side it faces only; otherwise from both. Only triangles within
 * PORTAL_DOOR_PLANE of the portal plane count (a door is a slab in the portal). Cost: the cells under each triangle's box. */
static inline void portal_door_grid_cover(portal_door_grid_t *g, const float pos[3], const float r[9], float scale, const uint8_t *vertices,
                                          uint32_t vcount, const uint8_t *idx, uint32_t icount, int culled, float plane) {
    shz_vec3_t o = portal_door_v3(g->o), u = portal_door_v3(g->u), v = portal_door_v3(g->v), nrm = portal_door_v3(g->n);
    shz_vec3_t row0 = portal_door_v3(r), row1 = portal_door_v3(r + 3), row2 = portal_door_v3(r + 6), at = portal_door_v3(pos);
    for (uint32_t t = 0; t + 3 <= icount; t += 3) {
        float c[3][2];
        int near_plane = 1, ok = 1;
        for (int k = 0; k < 3 && ok; k++) {
            uint16_t index;
            dce_memcpy(&index, idx + 2 * (t + (uint32_t)k), 2);
            if (index >= vcount) { ok = 0; break; }
            float x[3];
            dce_memcpy(x, vertices + (size_t)index * PORTAL_DOOR_VERTEX_STRIDE, sizeof(x));
            shz_vec3_t m = shz_vec3_init(x[0], x[1], x[2]);
            shz_vec3_t w = shz_vec3_add(at, shz_vec3_scale(shz_vec3_init(shz_vec3_dot(row0, m), shz_vec3_dot(row1, m), shz_vec3_dot(row2, m)), scale));
            shz_vec3_t d = shz_vec3_sub(w, o);
            c[k][0] = shz_vec3_dot(d, u);
            c[k][1] = shz_vec3_dot(d, v);
            near_plane &= shz_fabsf(shz_vec3_dot(d, nrm)) <= plane;
        }
        if (!ok || !near_plane) continue;
        float area2 = shz_vec2_cross(shz_vec2_init(c[1][0] - c[0][0], c[1][1] - c[0][1]), shz_vec2_init(c[2][0] - c[0][0], c[2][1] - c[0][1]));
        if (shz_fabsf(area2) < 1e-9f) continue;
        int side = area2 > 0.0f ? 0 : 1;   /* its normal along +n blocks a view from the +n side */
        float minx = shz_fminf(c[0][0], shz_fminf(c[1][0], c[2][0])), maxx = shz_fmaxf(c[0][0], shz_fmaxf(c[1][0], c[2][0]));
        float miny = shz_fminf(c[0][1], shz_fminf(c[1][1], c[2][1])), maxy = shz_fmaxf(c[0][1], shz_fmaxf(c[1][1], c[2][1]));
        int i0 = (int)shz_ceilf((minx - g->lo[0]) / g->step[0] - 0.5f), i1 = (int)shz_floorf((maxx - g->lo[0]) / g->step[0] - 0.5f);
        int j0 = (int)shz_ceilf((miny - g->lo[1]) / g->step[1] - 0.5f), j1 = (int)shz_floorf((maxy - g->lo[1]) / g->step[1] - 0.5f);
        if (i0 < 0) i0 = 0;
        if (j0 < 0) j0 = 0;
        if (i1 > PORTAL_DOOR_GRID - 1) i1 = PORTAL_DOOR_GRID - 1;
        if (j1 > PORTAL_DOOR_GRID - 1) j1 = PORTAL_DOOR_GRID - 1;
        float eps = 1e-4f * shz_fabsf(area2), sg = area2 > 0.0f ? 1.0f : -1.0f;
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                int cell = j * PORTAL_DOOR_GRID + i;
                if (!g->valid[cell]) continue;
                float px = g->lo[0] + ((float)i + 0.5f) * g->step[0], py = g->lo[1] + ((float)j + 0.5f) * g->step[1];
                float w0 = shz_vec2_cross(shz_vec2_init(c[1][0] - px, c[1][1] - py), shz_vec2_init(c[2][0] - px, c[2][1] - py));
                float w1 = shz_vec2_cross(shz_vec2_init(c[2][0] - px, c[2][1] - py), shz_vec2_init(c[0][0] - px, c[0][1] - py));
                float w2 = shz_vec2_cross(shz_vec2_init(c[0][0] - px, c[0][1] - py), shz_vec2_init(c[1][0] - px, c[1][1] - py));
                if (sg * w0 < -eps || sg * w1 < -eps || sg * w2 < -eps) continue;
                g->hit[side][cell] = 1;
                if (!culled) g->hit[1 - side][cell] = 1;
            }
    }
}

static inline uint32_t portal_door_grid_covered(const portal_door_grid_t *g, int side) {
    uint32_t n = 0;
    for (int i = 0; i < PORTAL_DOOR_POINTS; i++) n += g->valid[i] & g->hit[side][i];
    return n;
}

/* ---- the door model: the DCMD blob level.c keeps in model_t.data (header fields as load_model reads them) ---- */
typedef struct { const uint8_t *d; uint32_t vc, ic, off[9]; uint16_t shaders, geoms, parts, version; } portal_door_mesh_t;

static inline int portal_door_mesh_init(portal_door_mesh_t *m, const uint8_t *d) {
    if (!d || memcmp(d, "DCMD", 4)) return 0;
    uint16_t h[8];
    dce_memcpy(h, d + 4, sizeof(h));
    dce_memcpy(&m->vc, d + 20, 4);
    dce_memcpy(&m->ic, d + 24, 4);
    dce_memcpy(m->off, d + 36, sizeof(m->off));
    m->d = d;
    m->shaders = h[4]; m->geoms = h[5]; m->parts = h[6]; m->version = h[7];
    return m->shaders > 0 && m->geoms > 0 && m->parts > 0;
}

/* Every shader kind 0 (opaque): nothing glass, alpha, additive or multiply (convert_models.py shader kinds). */
static inline int portal_door_mesh_opaque(const portal_door_mesh_t *m) {
    for (uint32_t i = 0; i < m->shaders; i++) {
        uint16_t kind;
        dce_memcpy(&kind, m->d + m->off[4] + (size_t)i * PORTAL_DOOR_SHADER_STRIDE + 6, 2);
        if (kind != 0) return 0;
    }
    return 1;
}

/* 1 when the placed model stops every view through the portal, from either side, whichever of its geometries (LODs) is drawn. */
static inline int portal_door_mesh_covers(const portal_door_mesh_t *m, portal_door_grid_t *g, const float pos[3], const float r[9], float scale, int glass_ok) {
    if (!glass_ok && !portal_door_mesh_opaque(m)) return 0;
    uint32_t need = (uint32_t)shz_ceilf((float)g->points * PORTAL_DOOR_COVER);
    for (uint32_t gi = 0; gi < m->geoms; gi++) {
        uint16_t first, count;
        dce_memcpy(&first, m->d + m->off[5] + (size_t)gi * PORTAL_DOOR_GEOM_STRIDE, 2);
        dce_memcpy(&count, m->d + m->off[5] + (size_t)gi * PORTAL_DOOR_GEOM_STRIDE + 2, 2);
        if (!count || (uint32_t)first + count > m->parts) return 0;   /* an empty geometry draws nothing: not a door we can reason about */
        dce_memset(g->hit, 0, sizeof(g->hit));
        uint32_t tris = 0;
        for (uint32_t p = first; p < (uint32_t)first + count; p++) {
            const uint8_t *part = m->d + m->off[6] + (size_t)p * PORTAL_DOOR_PART_STRIDE;
            int16_t shader;
            uint16_t flags;
            uint32_t first_vertex, vertex_count, first_index, index_count;
            dce_memcpy(&shader, part, 2);
            dce_memcpy(&flags, part + 2, 2);
            dce_memcpy(&first_vertex, part + 4, 4);
            dce_memcpy(&vertex_count, part + 8, 4);
            dce_memcpy(&first_index, part + 12, 4);
            dce_memcpy(&index_count, part + 16, 4);
            if (flags & PORTAL_DOOR_PART_CINEMA_ONLY) continue;
            if (shader < 0 || shader >= m->shaders || (uint64_t)first_vertex + vertex_count > m->vc || (uint64_t)first_index + index_count > m->ic) return 0;
            uint32_t shader_flags;
            dce_memcpy(&shader_flags, m->d + m->off[4] + (size_t)shader * PORTAL_DOOR_SHADER_STRIDE + 12, 4);
            int culled = m->version >= 1 && !(shader_flags & 1u);
            portal_door_grid_cover(g, pos, r, scale, m->d + m->off[7] + (size_t)first_vertex * PORTAL_DOOR_VERTEX_STRIDE, vertex_count,
                                   m->d + m->off[8] + (size_t)first_index * 2, index_count, culled, glass_ok ? PORTAL_DOOR_PLANE_BLAST : PORTAL_DOOR_PLANE);
            tris += index_count / 3;
        }
        if (!tris || portal_door_grid_covered(g, 0) < need || portal_door_grid_covered(g, 1) < need) return 0;
    }
    return 1;
}

/* A door machine placement the BSP load found (level.c portal_doors_build): its model blob and placement. */
/* glass_ok (2026-10-28, the a10 blast doors): the door gates although a shader is not opaque (its window); its glass triangles cover like the rest. 0: every shader must be opaque. */
typedef struct { const uint8_t *model; float pos[3], r[9], scale; int32_t id; uint8_t glass_ok; } portal_door_cand_t;

/* The covering door of one portal: of the candidates whose origin lies within PORTAL_DOOR_NEAR of the portal centroid the nearest whose model
 * covers the polygon (portal_door_mesh_covers); its id, or -1. The caller still decides at run time whether that door is shut. */
static inline int32_t portal_door_pick(const float *pv, uint32_t n, const float centroid[3], const portal_door_cand_t *cand, uint32_t count) {
    portal_door_grid_t grid;
    int ready = 0;
    int32_t best = -1;
    float best_d2 = 1e30f;
    for (uint32_t i = 0; i < count; i++) {
        shz_vec3_t d = shz_vec3_sub(portal_door_v3(cand[i].pos), portal_door_v3(centroid));
        float d2 = shz_vec3_magnitude_sqr(d);
        if (d2 > PORTAL_DOOR_NEAR * PORTAL_DOOR_NEAR || d2 >= best_d2) continue;
        portal_door_mesh_t mesh;
        if (!portal_door_mesh_init(&mesh, cand[i].model)) continue;
        if (!ready) {
            if (!portal_door_grid_init(&grid, pv, n)) return -1;
            ready = 1;
        }
        if (!portal_door_mesh_covers(&mesh, &grid, cand[i].pos, cand[i].r, cand[i].scale, cand[i].glass_ok)) continue;
        best = cand[i].id;
        best_d2 = d2;
    }
    return best;
}

/* ---- the leak rule: what the camera sees of the clusters behind a gated portal without looking through it ----
 * A chunk is listed by the clusters that own its surfaces, and a wall face that borders a door is often owned only by the rooms behind that door
 * (the cryo bay end wall: owners 7, 8 and 24). Skipping the portal drops those clusters, so the chunk would go with them although the camera sees it
 * directly, from its own side of the portal's plane. So, per gateable portal P and per side the camera can be on, the BSP load marks every chunk that
 * has a triangle on that side of P's plane: partly in front of it (more than PORTAL_DOOR_LEAK_FRONT), or lying in a band around it and facing that
 * side (the wall the doorway is cut into). Only triangles inside the portal box grown by PORTAL_DOOR_LEAK_NEAR count, so far geometry that
 * happens to lie on the same side does not. At run time a gate that skips P remembers (P, side); build_chunk_order keeps the marked chunks the flood
 * dropped, on the plain frustum test (their portal rectangle does not apply: the camera does not see them through P). Pure and host tested. */
#ifndef PORTAL_DOOR_LEAK_NEAR
#define PORTAL_DOOR_LEAK_NEAR 1.0f                                  /* wu: the portal's box grown by this: where a triangle can qualify (the doorway's frame and the wall around it) */
#endif
#ifndef PORTAL_DOOR_LEAK_FRONT
#define PORTAL_DOOR_LEAK_FRONT 0.02f                                /* wu: a triangle reaching this far in front of the plane qualifies */
#endif
#ifndef PORTAL_DOOR_LEAK_BAND
#define PORTAL_DOOR_LEAK_BAND 0.2f                                  /* wu: a triangle wholly in front of -this (the wall the doorway is cut in) qualifies when it faces the camera's side */
#endif
#define PORTAL_DOOR_LEAK_FACE (-0.5f)                               /* a culled triangle whose unit normal dotted with the camera's side is below this faces away from it */

typedef struct { float n[3], o[3], lo[3], hi[3]; } portal_door_plane_t;   /* unit normal and a point of the portal's plane (n from Newell's sum of the vertices), and the grown box */

/* Newell's polygon normal (unit) and the mean of the corners of a portal. 0 when the polygon has no area (every corner on one line). The
 * first three corners are no basis for the plane: a10a portals 17 and 18 start with three collinear ones (cross product zero). */
static inline int portal_door_newell(const float *pv, uint32_t n, float nrm[3], float cen[3]) {
    if (n < 3) return 0;
    shz_vec3_t c = shz_vec3_init(0.0f, 0.0f, 0.0f);
    float nx = 0.0f, ny = 0.0f, nz = 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        const float *a = pv + 3 * i, *b = pv + 3 * ((i + 1) % n);
        c = shz_vec3_add(c, portal_door_v3(a));
        nx += (a[1] - b[1]) * (a[2] + b[2]);
        ny += (a[2] - b[2]) * (a[0] + b[0]);
        nz += (a[0] - b[0]) * (a[1] + b[1]);
    }
    shz_vec3_t nv = shz_vec3_init(nx, ny, nz);
    if (shz_vec3_magnitude_sqr(nv) < 1e-6f) return 0;
    nv = shz_vec3_normalize_safe(nv);
    c = shz_vec3_scale(c, 1.0f / (float)n);
    nrm[0] = nv.x; nrm[1] = nv.y; nrm[2] = nv.z;
    cen[0] = c.x; cen[1] = c.y; cen[2] = c.z;
    return 1;
}

/* OpenCE structures.c sphere_intersects_cluster_portal on the disc's portal polygon (pv: n corners x y z): the sphere cuts the
 * portal's plane, and the circle it leaves on that plane is not wholly outside any edge of the polygon (geometry.c convex_hull2d_test_circle: a circle
 * centre farther than the radius beyond one edge line fails). OpenCE reads the plane from the collision bsp (the portal's plane index); the disc has
 * no plane index, so it is Newell's normal through the corners' mean (same plane for a planar portal). The polygon test is done in 3D with that
 * normal instead of a dropped-axis projection: same half-spaces. This is the object cluster reach (level.c clusters_in_sphere) and the door reach guard. */
static inline int portal_sphere_meets(const float *pv, uint32_t n, const float pos[3], float rad) {
    float nrm_a[3], mean[3];
    if (!portal_door_newell(pv, n, nrm_a, mean)) return 0;   /* degenerate portal */
    shz_vec3_t nrm = portal_door_v3(nrm_a);
    shz_vec3_t p0 = portal_door_v3(mean);   /* the corners' mean: on the plane of a planar portal (every exported portal is planar to 0.05 wu; b30a 148 is planar, only its stored centroid is 0.5 wu off) */
    shz_vec3_t c = portal_door_v3(pos);
    float dist = shz_vec3_dot(nrm, shz_vec3_sub(c, p0));
    if (!(shz_fabsf(dist) < rad)) return 0;
    float r2 = rad * rad - dist * dist;   /* the circle on the plane */
    shz_vec3_t q = shz_vec3_sub(c, shz_vec3_scale(nrm, dist));
    for (uint32_t k = 0; k < n; k++) {
        const float *a = pv + 3 * k, *b = pv + 3 * ((k + 1) % n);
        shz_vec3_t va = portal_door_v3(a);
        shz_vec3_t edge = shz_vec3_sub(portal_door_v3(b), va);
        float len2 = shz_vec3_magnitude_sqr(edge);
        if (len2 == 0.0f) continue;
        /* signed distance of q from the edge line (times the edge length), in the plane; negative = outside this edge. Newell's normal follows the
         * corner order, so the inside of every edge is on its left: no stored centroid is needed to fix the winding (b30a 148's centroid is 0.5 wu off). */
        float cross = shz_vec3_dot(shz_vec3_cross(edge, shz_vec3_sub(q, va)), nrm);
        if (cross < 0.0f && cross * cross > len2 * r2) return 0;
    }
    return 1;
}

static inline int portal_door_plane_init(portal_door_plane_t *p, const float *pv, uint32_t n) {
    if (n < 3 || n > PORTAL_DOOR_VERTS) return 0;
    float nrm[3], cen[3];
    if (!portal_door_newell(pv, n, nrm, cen)) return 0;
    dce_memcpy(p->n, nrm, sizeof(p->n));
    dce_memcpy(p->o, cen, sizeof(p->o));
    float lo[3], hi[3];
    portal_door_bounds(pv, n, lo, hi);
    for (int k = 0; k < 3; k++) { p->lo[k] = lo[k] - PORTAL_DOOR_LEAK_NEAR; p->hi[k] = hi[k] + PORTAL_DOOR_LEAK_NEAR; }
    return 1;
}

/* Signed distance of a point from the portal's plane along n, and the side the camera is on: 0 in front (+n), 1 behind. */
static inline float portal_door_plane_dist(const portal_door_plane_t *p, const float x[3]) {
    return shz_vec3_dot(shz_vec3_sub(portal_door_v3(x), portal_door_v3(p->o)), portal_door_v3(p->n));
}
static inline int portal_door_side(const portal_door_plane_t *p, const float eye[3]) { return portal_door_plane_dist(p, eye) >= 0.0f ? 0 : 1; }

/* Bit 0: the triangle qualifies for a camera in front of the plane (+n), bit 1 behind it. culled: the triangle is drawn one sided (wound front =
 * (b-a) x (c-a) along its normal), so one that faces away from the camera's side is not counted in the band. */
static inline uint32_t portal_door_leak_tri(const portal_door_plane_t *p, const float a[3], const float b[3], const float c[3], int culled) {
    for (int k = 0; k < 3; k++) {
        float lo = shz_fminf(a[k], shz_fminf(b[k], c[k])), hi = shz_fmaxf(a[k], shz_fmaxf(b[k], c[k]));
        if (hi < p->lo[k] || lo > p->hi[k]) return 0;
    }
    shz_vec3_t va = portal_door_v3(a);
    shz_vec3_t cr = shz_vec3_cross(shz_vec3_sub(portal_door_v3(b), va), shz_vec3_sub(portal_door_v3(c), va));
    if (shz_vec3_magnitude_sqr(cr) < 1e-12f) return 0;   /* no area: never rasterised */
    float facing = shz_vec3_dot(shz_vec3_normalize_safe(cr), portal_door_v3(p->n));
    float da = portal_door_plane_dist(p, a), db = portal_door_plane_dist(p, b), dc = portal_door_plane_dist(p, c);
    float hi = shz_fmaxf(da, shz_fmaxf(db, dc)), lo = shz_fminf(da, shz_fminf(db, dc));
    uint32_t out = 0;
    if (hi > PORTAL_DOOR_LEAK_FRONT || (lo >= -PORTAL_DOOR_LEAK_BAND && (!culled || facing > PORTAL_DOOR_LEAK_FACE))) out |= 1u;
    if (-lo > PORTAL_DOOR_LEAK_FRONT || (hi <= PORTAL_DOOR_LEAK_BAND && (!culled || -facing > PORTAL_DOOR_LEAK_FACE))) out |= 2u;
    return out;
}

/* A chunk's leak bits for one portal: the OR over its triangles. box lo/hi: the chunk's bounds; vertices: float rows of `stride` floats (x y z first)
 * starting at the chunk's first vertex, vcount of them; idx: its index_count u16 indices relative to that row; strips: DCBS v4 and later (each strip
 * is a length then that many indices, triangle k is (s[k], s[k+1], s[k+2]) with the odd ones turned round, as draw_chunk walks them), else a list. */
static inline uint32_t portal_door_leak_chunk(const portal_door_plane_t *p, const float lo[3], const float hi[3], const float *vertices, uint32_t stride,
                                              uint32_t vcount, const uint16_t *idx, uint32_t icount, int strips, int culled) {
    float centre[3], ext = 0.0f;
    for (int k = 0; k < 3; k++) {
        if (hi[k] < p->lo[k] || lo[k] > p->hi[k]) return 0;
        centre[k] = 0.5f * (lo[k] + hi[k]);
        ext += shz_fabsf(p->n[k]) * 0.5f * (hi[k] - lo[k]);
    }
    float dc = portal_door_plane_dist(p, centre);
    uint32_t possible = (dc + ext >= -PORTAL_DOOR_LEAK_BAND ? 1u : 0u) | (-dc + ext >= -PORTAL_DOOR_LEAK_BAND ? 2u : 0u);
    uint32_t out = 0;
    if (!possible) return 0;
    if (!strips) {
        for (uint32_t i = 0; i + 2 < icount && out != possible; i += 3) {
            if (idx[i] >= vcount || idx[i + 1] >= vcount || idx[i + 2] >= vcount) continue;
            out |= portal_door_leak_tri(p, vertices + (size_t)idx[i] * stride, vertices + (size_t)idx[i + 1] * stride, vertices + (size_t)idx[i + 2] * stride, culled);
        }
        return out & possible;
    }
    for (uint32_t i = 0; i < icount && out != possible;) {
        uint32_t n = idx[i++];
        const uint16_t *st = idx + i;
        i += n;
        if (i > icount) break;
        for (uint32_t k = 0; k + 2 < n && out != possible; k++) {
            if (st[k] >= vcount || st[k + 1] >= vcount || st[k + 2] >= vcount) continue;
            const float *s0 = vertices + (size_t)st[k] * stride, *s1 = vertices + (size_t)st[k + 1] * stride, *s2 = vertices + (size_t)st[k + 2] * stride;
            out |= (k & 1) ? portal_door_leak_tri(p, s1, s0, s2, culled) : portal_door_leak_tri(p, s0, s1, s2, culled);
        }
    }
    return out & possible;
}

/* The same rule for an object's bounding sphere (level.c keeps one mask per static placement, like a chunk): bit 0 / 1 when the sphere reaches more than
 * PORTAL_DOOR_LEAK_FRONT in front of the plane on the camera's +n / -n side, and lies within the grown box. */
static inline uint32_t portal_door_leak_sphere(const portal_door_plane_t *p, const float centre[3], float radius) {
    for (int k = 0; k < 3; k++)
        if (centre[k] + radius < p->lo[k] || centre[k] - radius > p->hi[k]) return 0;
    float d = portal_door_plane_dist(p, centre);
    return (d + radius > PORTAL_DOOR_LEAK_FRONT ? 1u : 0u) | (-d + radius > PORTAL_DOOR_LEAK_FRONT ? 2u : 0u);
}

/* ---- run time ---- */
typedef struct {
    uint8_t placed;         /* the placement exists: not hidden, not absent */
    uint8_t device_ok;      /* its device is valid, present, bound to a posable model and not reversed (a reversed machine's bind pose is not its closed pose) */
    uint8_t power_overlay;  /* the model has a power overlay animation */
    float position, velocity, power;
} portal_door_state_t;

/* The machine is at its bind pose, level.c device_posed false: position 0, velocity 0 and (with a power overlay) full power. */
static inline int portal_door_closed(const portal_door_state_t *s) {
    return s->placed && s->device_ok && s->position == 0.0f && s->velocity == 0.0f && !(s->power_overlay && s->power != 1.0f);
}

/* The eye inside the portal's box grown by PORTAL_DOOR_EYE: never gated (a camera in a doorway, a scripted camera). */
static inline int portal_door_eye_at(const float eye[3], const float lo[3], const float hi[3]) {
    for (int k = 0; k < 3; k++)
        if (eye[k] < lo[k] - PORTAL_DOOR_EYE || eye[k] > hi[k] + PORTAL_DOOR_EYE) return 0;
    return 1;
}

/* The door is surely drawn: its origin is inside PORTAL_DOOR_REACH of the draw reach level.c draw_models gives it. */
static inline int portal_door_in_reach(float dist2, float reach) {
    float r = reach * PORTAL_DOOR_REACH;
    return reach > 0.0f && dist2 <= r * r;
}
#endif
