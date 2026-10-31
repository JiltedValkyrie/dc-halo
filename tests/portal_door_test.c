/* Host test for src/portal_door.h: the closed-door portal gate's decision logic (docs/archive/graphics/CULLING.md "Closed doors").
 * Builds small DCMD model blobs (tools/assets/convert_models.py layout) and checks which ones count as covering a portal.
 * With -DPORTAL_DOOR_LIB the file is a shared library for tests/test_portal_door.py instead (the real a10 doors through ctypes). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portal_door.h"

#ifdef PORTAL_DOOR_LIB
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
/* One portal against one placed model blob; returns portal_door_pick's answer for a single candidate with id 7 (7 covered, -1 not). */
EXPORT int pd_covers(const float *pv, unsigned n, const float centroid[3], const uint8_t *model, const float pos[3], const float r[9], float scale, int glass_ok) {
    portal_door_cand_t c;
    memset(&c, 0, sizeof(c));
    c.model = model;
    c.glass_ok = (uint8_t)glass_ok;   /* level.c portal_doors_build: a blast door (model_t.blast_gate) */
    memcpy(c.pos, pos, sizeof(c.pos));
    memcpy(c.r, r, sizeof(c.r));
    c.scale = scale;
    c.id = 7;
    return (int)portal_door_pick(pv, n, centroid, &c, 1);
}
/* The leak rule: a portal's plane (12 floats: n, o, grown box lo, hi), the side of an eye, and a chunk's leak bits (bit 0 camera in front, bit 1 behind). */
EXPORT int pd_plane(const float *pv, unsigned n, float *out) {
    portal_door_plane_t p;
    if (!portal_door_plane_init(&p, pv, n)) return 0;
    memcpy(out, &p, sizeof(p));
    return 1;
}
EXPORT int pd_side(const float *plane, const float eye[3]) { return portal_door_side((const portal_door_plane_t *)plane, eye); }
EXPORT unsigned pd_leak_chunk(const float *plane, const float lo[3], const float hi[3], const float *vertices, unsigned stride, unsigned vcount, const uint16_t *idx,
                              unsigned icount, int strips, int culled) {
    return portal_door_leak_chunk((const portal_door_plane_t *)plane, lo, hi, vertices, stride, vcount, idx, icount, strips, culled);
}
/* The object cluster reach test of level.c (portal_sphere_meets): 1 when the sphere meets the portal polygon. */
EXPORT int pd_meets(const float *pv, unsigned n, const float pos[3], float rad) { return portal_sphere_meets(pv, n, pos, rad); }
#else

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

/* ---- a tiny DCMD builder: one shader per kind given, geometries made of parts of quads ---- */
#define MAX_V 64
#define MAX_I 256
typedef struct {
    uint16_t version;
    int shader_count;
    uint16_t kind[4];
    uint32_t sflags[4];
    int geom_count;
    int geom_first[4], geom_parts[4];
    int part_count;
    struct { int16_t shader; uint16_t flags; uint32_t fv, vc, fi, ic; } part[8];
    float vert[MAX_V][3];
    int vcount;
    uint16_t idx[MAX_I];
    int icount;
} spec_t;

static uint8_t *build(const spec_t *s) {
    size_t shaders = 96, geoms = shaders + 16 * 4, parts = geoms + 8 * 4, verts = parts + 40 * 8, idx = verts + 24 * MAX_V, total = idx + 2 * MAX_I + 16;
    uint8_t *d = calloc(1, total);
    memcpy(d, "DCMD", 4);
    uint16_t h[8] = { 0, 0, 0, 0, (uint16_t)s->shader_count, (uint16_t)s->geom_count, (uint16_t)s->part_count, s->version };
    memcpy(d + 4, h, sizeof(h));
    uint32_t vc = (uint32_t)s->vcount, ic = (uint32_t)s->icount;
    memcpy(d + 20, &vc, 4);
    memcpy(d + 24, &ic, 4);
    uint32_t off[9] = { 0, 0, 0, 0, (uint32_t)shaders, (uint32_t)geoms, (uint32_t)parts, (uint32_t)verts, (uint32_t)idx };
    memcpy(d + 36, off, sizeof(off));
    for (int i = 0; i < s->shader_count; i++) {
        memcpy(d + shaders + 16 * i + 6, &s->kind[i], 2);
        memcpy(d + shaders + 16 * i + 12, &s->sflags[i], 4);
    }
    for (int i = 0; i < s->geom_count; i++) {
        uint16_t f = (uint16_t)s->geom_first[i], c = (uint16_t)s->geom_parts[i];
        memcpy(d + geoms + 8 * i, &f, 2);
        memcpy(d + geoms + 8 * i + 2, &c, 2);
    }
    for (int i = 0; i < s->part_count; i++) {
        uint8_t *p = d + parts + 40 * i;
        memcpy(p, &s->part[i].shader, 2);
        memcpy(p + 2, &s->part[i].flags, 2);
        memcpy(p + 4, &s->part[i].fv, 4);
        memcpy(p + 8, &s->part[i].vc, 4);
        memcpy(p + 12, &s->part[i].fi, 4);
        memcpy(p + 16, &s->part[i].ic, 4);
    }
    for (int i = 0; i < s->vcount; i++) memcpy(d + verts + 24 * i, s->vert[i], 12);
    memcpy(d + idx, s->idx, 2 * (size_t)s->icount);
    return d;
}

/* The portal: x = 0 plane, y in [-1, 1], z in [-1, 1] (a doorway), listed so the first three corners are collinear on purpose. */
static const float PORTAL[] = { 0, -1, -1, 0, 0, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1 };
static const float CENTRE[3] = { 0, 0, 0 };
static const float IDENT[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
static const float ORIGIN[3] = { 0, 0, 0 };

/* Appends a quad (4 vertices, 2 triangles) at x = `x`, spanning y0..y1, z0..z1; `flip` reverses its winding (normal toward -x). */
static void quad(spec_t *s, float x, float y0, float y1, float z0, float z1, int flip) {
    int v = s->vcount;
    float c[4][3] = { { x, y0, z0 }, { x, y1, z0 }, { x, y1, z1 }, { x, y0, z1 } };
    memcpy(s->vert[s->vcount], c, sizeof(c));
    s->vcount += 4;
    static const uint16_t fwd[6] = { 0, 1, 2, 0, 2, 3 }, rev[6] = { 0, 2, 1, 0, 3, 2 };
    for (int i = 0; i < 6; i++) s->idx[s->icount++] = (uint16_t)(v + (flip ? rev[i] : fwd[i]));
}

/* A one geometry, one part, one shader model from the quads appended since `v0`. */
static void single_part(spec_t *s, uint32_t first_vertex, uint32_t vc, uint32_t first_index, uint32_t ic) {
    s->shader_count = s->shader_count ? s->shader_count : 1;
    s->geom_first[s->geom_count] = s->part_count;
    s->geom_parts[s->geom_count++] = 1;
    s->part[s->part_count].shader = 0;
    s->part[s->part_count].fv = first_vertex; s->part[s->part_count].vc = vc;
    s->part[s->part_count].fi = first_index; s->part[s->part_count].ic = ic;
    s->part_count++;
}

/* A closed slab: a front quad facing +x and a back quad facing -x, 0.1 apart, covering the whole doorway and a frame margin. */
static void slab(spec_t *s, float y0, float y1) {
    s->version = 1;
    s->shader_count = 1;
    quad(s, -0.05f, y0, y1, -1.1f, 1.1f, 0);
    quad(s, 0.05f, y0, y1, -1.1f, 1.1f, 1);
    single_part(s, 0, (uint32_t)s->vcount, 0, (uint32_t)s->icount);
}

/* A triangle in the plane x = `x`, y in [y0, y0 + 0.5], z in [0, 0.5], wound so its normal ((b - a) x (c - a)) points toward +x (plus) or -x. */
static uint32_t tri_x(const portal_door_plane_t *p, float x, float y0, int plus, int culled) {
    const float a[3] = { x, y0, 0 }, b[3] = { x, y0 + 0.5f, 0 }, c[3] = { x, y0, 0.5f };
    shz_vec3_t cr = shz_vec3_cross(shz_vec3_sub(portal_door_v3(b), portal_door_v3(a)), shz_vec3_sub(portal_door_v3(c), portal_door_v3(a)));
    return (cr.x > 0.0f) == (plus != 0) ? portal_door_leak_tri(p, a, b, c, culled) : portal_door_leak_tri(p, a, c, b, culled);
}

static int pick(const spec_t *s, const float pos[3], const float r[9], float scale) {
    uint8_t *blob = build(s);
    portal_door_cand_t c;
    memset(&c, 0, sizeof(c));
    c.model = blob; memcpy(c.pos, pos, 12); memcpy(c.r, r, 36); c.scale = scale; c.id = 5;
    int got = (int)portal_door_pick(PORTAL, 5, CENTRE, &c, 1);
    free(blob);
    return got;
}

int main(void) {
    /* the grid */
    portal_door_grid_t g;
    CHECK(portal_door_grid_init(&g, PORTAL, 5));
    CHECK(g.points > 900 && g.points <= PORTAL_DOOR_POINTS);
    CHECK(fabsf(fabsf(g.n[0]) - 1.0f) < 1e-4f);
    const float concave[] = { 0, 0, 0, 0, 2, 0, 0, 2, 2, 0, 1, 1, 0, 0, 2 };
    CHECK(!portal_door_grid_init(&g, concave, 5));
    const float sliver[] = { 0, 0, 0, 0, 5, 0, 0, 5, 0.01f, 0, 0, 0.01f };
    CHECK(!portal_door_grid_init(&g, sliver, 4));
    const float line[] = { 0, 0, 0, 0, 1, 0, 0, 2, 0 };
    CHECK(!portal_door_grid_init(&g, line, 3));
    CHECK(!portal_door_grid_init(&g, PORTAL, 2));
    float lo[3], hi[3];
    portal_door_bounds(PORTAL, 5, lo, hi);
    CHECK(lo[1] == -1 && hi[1] == 1 && lo[2] == -1 && hi[2] == 1);

    /* a closed slab covers; the same slab one quad (front faces only) does not, unless the shader is two sided */
    spec_t s;
    memset(&s, 0, sizeof(s));
    slab(&s, -1.1f, 1.1f);
    CHECK(pick(&s, ORIGIN, IDENT, 1.0f) == 5);
    spec_t one;
    memset(&one, 0, sizeof(one));
    one.version = 1; one.shader_count = 1;
    quad(&one, 0.0f, -1.1f, 1.1f, -1.1f, 1.1f, 0);
    single_part(&one, 0, 4, 0, 6);
    CHECK(pick(&one, ORIGIN, IDENT, 1.0f) == -1);   /* seen from -x it is culled: the room shows */
    one.sflags[0] = 1;
    CHECK(pick(&one, ORIGIN, IDENT, 1.0f) == 5);    /* two sided */
    one.sflags[0] = 0; one.version = 0;
    CHECK(pick(&one, ORIGIN, IDENT, 1.0f) == 5);    /* version 0 is not culled */

    /* holes and gaps */
    spec_t gap;
    memset(&gap, 0, sizeof(gap));
    gap.version = 1; gap.shader_count = 1;
    quad(&gap, -0.05f, -1.1f, -0.05f, -1.1f, 1.1f, 0); quad(&gap, -0.05f, 0.05f, 1.1f, -1.1f, 1.1f, 0);   /* 0.1 wu slit up the middle */
    quad(&gap, 0.05f, -1.1f, -0.05f, -1.1f, 1.1f, 1); quad(&gap, 0.05f, 0.05f, 1.1f, -1.1f, 1.1f, 1);
    single_part(&gap, 0, (uint32_t)gap.vcount, 0, (uint32_t)gap.icount);
    CHECK(pick(&gap, ORIGIN, IDENT, 1.0f) == -1);
    spec_t narrow;
    memset(&narrow, 0, sizeof(narrow));
    slab(&narrow, -0.6f, 0.6f);   /* a door narrower than the doorway */
    CHECK(pick(&narrow, ORIGIN, IDENT, 1.0f) == -1);
    spec_t low;
    memset(&low, 0, sizeof(low));
    low.version = 1; low.shader_count = 1;
    quad(&low, -0.05f, -1.1f, 1.1f, -0.4f, 1.1f, 0); quad(&low, 0.05f, -1.1f, 1.1f, -0.4f, 1.1f, 1);   /* a gap under the gate (door blast half) */
    single_part(&low, 0, (uint32_t)low.vcount, 0, (uint32_t)low.icount);
    CHECK(pick(&low, ORIGIN, IDENT, 1.0f) == -1);

    /* shader kinds: glass, alpha, additive, multiply never gate; an opaque one beside them neither */
    for (uint16_t kind = 1; kind <= 5; kind++) {
        spec_t k = s;
        k.kind[0] = kind;
        CHECK(pick(&k, ORIGIN, IDENT, 1.0f) == -1);
    }
    spec_t two = s;
    two.shader_count = 2; two.kind[1] = 4;   /* a glass shader no part uses still keeps the door out (the model's has_translucent) */
    CHECK(pick(&two, ORIGIN, IDENT, 1.0f) == -1);

    /* the model is far from the portal plane: not the door */
    spec_t far_plane = s;
    for (int i = 0; i < far_plane.vcount; i++) far_plane.vert[i][0] += 2.0f;
    CHECK(pick(&far_plane, ORIGIN, IDENT, 1.0f) == -1);
    spec_t near_off = s;   /* faces 0.07 and 0.17 off the plane: still the door (a10 doors sit 0.05 to 0.15 off it); 0.22 and 0.32: no longer */
    for (int i = 0; i < near_off.vcount; i++) near_off.vert[i][0] += 0.12f;
    CHECK(pick(&near_off, ORIGIN, IDENT, 1.0f) == 5);
    for (int i = 0; i < near_off.vcount; i++) near_off.vert[i][0] += 0.15f;
    CHECK(pick(&near_off, ORIGIN, IDENT, 1.0f) == -1);
    /* a cutscene only part does not count */
    spec_t cinema = s;
    cinema.part[0].flags = PORTAL_DOOR_PART_CINEMA_ONLY;
    CHECK(pick(&cinema, ORIGIN, IDENT, 1.0f) == -1);
    /* a bad index or a part outside the blob's counts */
    spec_t bad = s;
    bad.idx[2] = 99;
    CHECK(pick(&bad, ORIGIN, IDENT, 1.0f) == -1);
    spec_t range = s;
    range.part[0].ic = 600;
    CHECK(pick(&range, ORIGIN, IDENT, 1.0f) == -1);

    /* every geometry must cover: a second (low) geometry with a hole rejects the door */
    spec_t lod = s;
    int base_v = lod.vcount, base_i = lod.icount;
    quad(&lod, -0.05f, -1.1f, -0.05f, -1.1f, 1.1f, 0);
    quad(&lod, 0.05f, -1.1f, -0.05f, -1.1f, 1.1f, 1);
    lod.geom_first[1] = 1; lod.geom_parts[1] = 1; lod.geom_count = 2;
    lod.part[1].shader = 0; lod.part[1].fv = (uint32_t)base_v; lod.part[1].vc = (uint32_t)(lod.vcount - base_v);
    lod.part[1].fi = (uint32_t)base_i; lod.part[1].ic = (uint32_t)(lod.icount - base_i);
    lod.part_count = 2;
    CHECK(pick(&lod, ORIGIN, IDENT, 1.0f) == -1);

    /* placements: moved, rotated (yaw 90 degrees turns a slab in the y-z plane to the x-z plane), scaled */
    float pos[3] = { 10, 20, 5 };
    float portal_moved[15];
    for (int i = 0; i < 5; i++) { portal_moved[3 * i] = PORTAL[3 * i] + pos[0]; portal_moved[3 * i + 1] = PORTAL[3 * i + 1] + pos[1]; portal_moved[3 * i + 2] = PORTAL[3 * i + 2] + pos[2]; }
    float centre_moved[3] = { CENTRE[0] + pos[0], CENTRE[1] + pos[1], CENTRE[2] + pos[2] };
    {
        uint8_t *blob = build(&s);
        portal_door_cand_t c[2];
        memset(c, 0, sizeof(c));
        c[0].model = blob; memcpy(c[0].pos, pos, 12); memcpy(c[0].r, IDENT, 36); c[0].scale = 1; c[0].id = 11;
        CHECK(portal_door_pick(portal_moved, 5, centre_moved, c, 1) == 11);
        CHECK(portal_door_pick(PORTAL, 5, CENTRE, c, 1) == -1);   /* far away */
        c[1] = c[0]; c[1].id = 12; c[1].pos[0] += 0.3f;           /* second covering candidate, 0.3 wu further: the nearer one wins */
        CHECK(portal_door_pick(portal_moved, 5, centre_moved, c, 2) == 11);
        c[1].pos[0] = pos[0] + 0.05f; c[0].pos[0] = pos[0] + 0.2f; c[0].model = NULL;   /* a candidate without a model is skipped */
        CHECK(portal_door_pick(portal_moved, 5, centre_moved, c, 2) == 12);
        c[0].model = blob; c[0].pos[0] = pos[0];
        c[0].pos[2] = pos[2] + 0.9f;   /* origin within 0.8 of the centroid fails once it is 0.9 higher: nothing near */
        c[1].pos[0] += 5;
        CHECK(portal_door_pick(portal_moved, 5, centre_moved, c, 2) == -1);
        free(blob);
    }
    {   /* the slab built in the y-z plane (x = const) rotated by 90 degrees about z lies in the x-z plane: a portal there */
        const float rz[9] = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };   /* world = Rz(90) * model: model +x -> world +y */
        float turned[15];
        for (int i = 0; i < 5; i++) { turned[3 * i] = -PORTAL[3 * i + 1]; turned[3 * i + 1] = PORTAL[3 * i]; turned[3 * i + 2] = PORTAL[3 * i + 2]; }
        /* rz maps model (x, y, z) to (-y, x, z): the portal's points land at (-y, 0, z) */
        uint8_t *blob = build(&s);
        portal_door_cand_t c;
        memset(&c, 0, sizeof(c));
        c.model = blob; memcpy(c.pos, ORIGIN, 12); memcpy(c.r, rz, 36); c.scale = 1; c.id = 3;
        CHECK(portal_door_pick(turned, 5, CENTRE, &c, 1) == 3);
        c.scale = 0.5f;   /* a half size door no longer fills it */
        CHECK(portal_door_pick(turned, 5, CENTRE, &c, 1) == -1);
        free(blob);
    }

    /* the leak rule: the portal is the x = 0 doorway above, its plane's normal is +-x and the grown box PORTAL_DOOR_LEAK_NEAR around it */
    {
        portal_door_plane_t plane;
        CHECK(!portal_door_plane_init(&plane, PORTAL, 2));
        CHECK(portal_door_plane_init(&plane, PORTAL, 5));
        CHECK(fabsf(fabsf(plane.n[0]) - 1.0f) < 1e-5f && fabsf(plane.n[1]) < 1e-5f);
        const float plus[3] = { 5, 0, 0 }, minus[3] = { -5, 0, 0 };
        const int dp = portal_door_side(&plane, plus), dm = portal_door_side(&plane, minus);
        CHECK(dp != dm);
        const uint32_t bp = 1u << dp, bm = 1u << dm;   /* the leak bit of a camera on the +x side, and on the -x side */
        /* in front of the plane (x = +0.3): only the camera on that side can see it, whichever way it faces (the camera may stand between) */
        CHECK(tri_x(&plane, 0.3f, 0.0f, 1, 1) == bp);
        CHECK(tri_x(&plane, 0.3f, 0.0f, 0, 1) == bp);
        CHECK(tri_x(&plane, -0.3f, 0.0f, 1, 1) == bm);
        /* the wall the doorway is cut in (x = 0.01, in the plane's band): a culled face counts for the side it looks at, a two sided one for both */
        CHECK(tri_x(&plane, 0.01f, 0.0f, 1, 1) == bp);
        CHECK(tri_x(&plane, 0.01f, 0.0f, 0, 1) == bm);
        CHECK(tri_x(&plane, 0.01f, 0.0f, 0, 0) == (bp | bm));
        CHECK(tri_x(&plane, 0.0f, 0.0f, 0, 1) == bm);
        CHECK(tri_x(&plane, -0.05f, 0.0f, 1, 1) == (bp | bm));   /* a hair behind it: faces +x, so the front camera sees it, and the rear one has it in front of it */
        /* the room behind: touches the plane at the doorway and runs away from it, so only a camera behind could see it */
        {
            const float a[3] = { -0.01f, 0, 0 }, b[3] = { -3, 0.5f, 0 }, c[3] = { -3, 0, 0.5f };
            CHECK(portal_door_leak_tri(&plane, a, b, c, 1) == bm);
            CHECK(portal_door_leak_tri(&plane, a, c, b, 0) == bm);
            const float d[3] = { -0.5f, 0, 0 }, e[3] = { 0.5f, 0.5f, 0 }, f[3] = { 0, 0, 0.5f };   /* crosses the plane: both sides */
            CHECK(portal_door_leak_tri(&plane, d, e, f, 1) == (bp | bm));
            const float g[3] = { 0.3f, 6, 0 }, h[3] = { 0.3f, 6.5f, 0 }, i[3] = { 0.3f, 6, 0.5f };   /* far from the doorway: outside the grown box */
            CHECK(portal_door_leak_tri(&plane, g, h, i, 1) == 0);
            const float j[3] = { 0.3f, 0, 0 };   /* no area: never rasterised */
            CHECK(portal_door_leak_tri(&plane, j, j, j, 1) == 0);
        }
        /* a chunk: the OR of its triangles, the list and the strip form agree, a bad index is skipped, a far or wholly behind box is no candidate */
        {
            const float v[] = { 0.3f, 0, 0,   0.3f, 0.5f, 0,   0.3f, 0, 0.5f,   0.3f, 0.5f, 0.5f,   -0.8f, 0, 0,   -0.8f, 0.5f, 0,   -0.8f, 0, 0.5f };
            const uint16_t list[] = { 0, 1, 2, 1, 3, 2, 4, 5, 6 };
            const uint16_t strip[] = { 4, 0, 1, 2, 3, 3, 4, 5, 6 };
            const float lo[3] = { -0.8f, 0, 0 }, hi[3] = { 0.3f, 0.5f, 0.5f };
            CHECK(portal_door_leak_chunk(&plane, lo, hi, v, 3, 7, list, 9, 0, 0) == (bp | bm));   /* two sided: the quad is seen from +x, the triangle at -0.8 from -x */
            CHECK(portal_door_leak_chunk(&plane, lo, hi, v, 3, 7, strip, 9, 1, 0) == (bp | bm));
            const uint16_t bad[] = { 0, 1, 99 };
            CHECK(portal_door_leak_chunk(&plane, lo, hi, v, 3, 7, bad, 3, 0, 1) == 0);
            const float flo[3] = { 20, 20, 20 }, fhi[3] = { 21, 21, 21 };
            CHECK(portal_door_leak_chunk(&plane, flo, fhi, v, 3, 7, list, 9, 0, 1) == 0);
            const float blo[3] = { -0.9f, 0, 0 }, bhi[3] = { -0.8f, 0.5f, 0.5f };   /* a box behind the plane by more than the band: only the far camera can qualify */
            CHECK((portal_door_leak_chunk(&plane, blo, bhi, v, 3, 7, list, 9, 0, 0) & bp) == 0);
        }
        /* an object's bounding sphere */
        {
            const float at_door[3] = { 0.5f, 0, 0 }, behind[3] = { -3, 0, 0 }, far[3] = { 0, 30, 0 }, just_behind[3] = { -0.5f, 0, 0 };
            CHECK(portal_door_leak_sphere(&plane, at_door, 0.4f) == bp);                 /* in front of the plane, near */
            CHECK(portal_door_leak_sphere(&plane, at_door, 0.8f) == (bp | bm));          /* reaches behind it too */
            CHECK(portal_door_leak_sphere(&plane, behind, 0.5f) == 0);                   /* outside the grown box */
            CHECK(portal_door_leak_sphere(&plane, far, 2.0f) == 0);
            CHECK(portal_door_leak_sphere(&plane, just_behind, 0.3f) == bm);
        }
    }

    /* the object cluster reach test (level.c sphere_meets_portal): OpenCE sphere_intersects_cluster_portal on the exported corners. The plane is Newell's, not the
     * first three corners': a10a portals 17 and 18 start with three corners on one line (cross product zero), and the old test said "degenerate" for them. */
    {
        const float lined[15] = { 0, 0, 0,   0, 1, 0,   0, 2, 0,   0, 2, 2,   0, 0, 2 };   /* the x = 0 square (0..2 in y and z), first three corners collinear */
        const float turned[15] = { 0, 0, 2,   0, 2, 2,   0, 2, 0,   0, 1, 0,   0, 0, 0 };  /* the same square the other way round */
        const float square[12] = { 0, 0, 0,   0, 2, 0,   0, 2, 2,   0, 0, 2 };            /* and with ordinary leading corners */
        const float inside[3] = { 0.3f, 1, 1 }, wide[3] = { 0.6f, 1, 1 }, edge_near[3] = { 0.1f, 2.3f, 1 }, edge_far[3] = { 0.1f, 2.6f, 1 }, away[3] = { 0.1f, 5, 1 };
        const float *shapes[3] = { lined, turned, square };
        const unsigned counts[3] = { 5, 5, 4 };
        for (int k = 0; k < 3; k++) {
            CHECK(portal_sphere_meets(shapes[k], counts[k], inside, 0.5f));
            CHECK(!portal_sphere_meets(shapes[k], counts[k], wide, 0.5f));       /* the sphere does not reach the plane */
            CHECK(portal_sphere_meets(shapes[k], counts[k], edge_near, 0.5f));   /* 0.3 beyond one edge: the circle (radius 0.49) still touches the polygon */
            CHECK(!portal_sphere_meets(shapes[k], counts[k], edge_far, 0.5f));   /* 0.6 beyond it: wholly outside that edge */
            CHECK(!portal_sphere_meets(shapes[k], counts[k], away, 0.5f));
        }
        const float line[9] = { 0, 0, 0,   0, 1, 0,   0, 2, 0 };   /* no area: no plane */
        CHECK(!portal_sphere_meets(line, 3, inside, 0.5f));
        CHECK(!portal_sphere_meets(lined, 2, inside, 0.5f));
        float nrm[3], cen[3];
        CHECK(portal_door_newell(lined, 5, nrm, cen) && fabsf(fabsf(nrm[0]) - 1.0f) < 1e-5f && fabsf(cen[1] - 1.0f) < 0.5f);
        CHECK(!portal_door_newell(line, 3, nrm, cen));
        CHECK(!portal_door_newell(lined, 2, nrm, cen));
    }

    /* run time state */
    portal_door_state_t st = { .placed = 1, .device_ok = 1, .power_overlay = 1, .position = 0, .velocity = 0, .power = 1 };
    CHECK(portal_door_closed(&st));
    portal_door_state_t t = st; t.position = 0.001f;   CHECK(!portal_door_closed(&t));   /* opening */
    t = st; t.velocity = -0.01f;                       CHECK(!portal_door_closed(&t));   /* closing but not yet at rest */
    t = st; t.power = 0.5f;                            CHECK(!portal_door_closed(&t));   /* powered down with a power overlay: off its bind pose */
    t.power_overlay = 0;                               CHECK(portal_door_closed(&t));    /* no overlay: power does not pose it (device_posed) */
    t = st; t.placed = 0;                              CHECK(!portal_door_closed(&t));   /* hidden or absent */
    t = st; t.device_ok = 0;                           CHECK(!portal_door_closed(&t));   /* invalid, absent, unposable or reversed device */
    float plo[3] = { -0.1f, -1, 0 }, phi[3] = { 0.1f, 1, 2 }, eye[3] = { 5, 0, 1 };
    CHECK(!portal_door_eye_at(eye, plo, phi));
    eye[0] = 0.5f;  CHECK(portal_door_eye_at(eye, plo, phi));    /* inside the grown box */
    eye[0] = 0.7f;  CHECK(!portal_door_eye_at(eye, plo, phi));
    eye[0] = 0; eye[2] = 2.4f; CHECK(portal_door_eye_at(eye, plo, phi));
    eye[2] = 2.7f; CHECK(!portal_door_eye_at(eye, plo, phi));
    CHECK(portal_door_in_reach(100.0f, 15.0f));     /* 10 wu of 15 */
    CHECK(!portal_door_in_reach(14.0f * 14.0f, 15.0f));
    CHECK(!portal_door_in_reach(1.0f, 0.0f));

    printf(failures ? "FAILED\n" : "portal_door_test: ok\n");
    return failures != 0;
}
#endif
