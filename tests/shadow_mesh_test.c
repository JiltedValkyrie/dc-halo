/* Host test of src/shadow_mesh.c (the mesh shadow volumes of OBJECT SHADOWS WORLD SERIES). Built by tests/test_shadow_mesh.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "shadow_mesh.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static float tri_volume(const float t[3][3]) {
    const float *a = t[0], *b = t[1], *c = t[2];
    return (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6.0f;
}
static int same(const float *a, const float *b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }
/* Closed and consistently wound: every directed edge a->b has exactly as many b->a (exact bits). */
static int closed(float (*t)[3][3], int n) {
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) {
            const float *a = t[i][k], *b = t[i][(k + 1) % 3];
            int fwd = 0, back = 0;
            for (int j = 0; j < n; j++)
                for (int m = 0; m < 3; m++) {
                    const float *c = t[j][m], *d = t[j][(m + 1) % 3];
                    fwd += same(a, c) && same(b, d);
                    back += same(a, d) && same(b, c);
                }
            if (fwd != back) return 0;
        }
    return 1;
}

/* A cube centred (0, 0, 10) in view space (x right, y up, z depth), side 2. Each face: two triangles wound as a model is (the normal (b - a) x (c - a)
 * points INTO the solid, away from a viewer the face is turned to). Every face asks for its own copies of the corners (a texture seam): the weld must
 * hand back 8 vertices. group[face]. */
static const float corner[8][3] = { { -1, -1, 9 }, { 1, -1, 9 }, { 1, 1, 9 }, { -1, 1, 9 }, { -1, -1, 11 }, { 1, -1, 11 }, { 1, 1, 11 }, { -1, 1, 11 } };
static const int face[6][4] = { { 0, 1, 2, 3 }, { 4, 5, 6, 7 }, { 0, 4, 7, 3 }, { 1, 5, 6, 2 }, { 3, 2, 6, 7 }, { 0, 1, 5, 4 } };   /* -z +z -x +x +y -y */
static const float outward[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };

static void cube(sm_t *s, const unsigned group[6]) {
    sm_begin(s);
    for (int f = 0; f < 6; f++) {
        int id[4];
        for (int k = 0; k < 4; k++) {
            id[k] = sm_vertex(s, corner[face[f][k]], corner[face[f][k]]);   /* the source position is the weld key */
        }
        for (int h = 0; h < 2; h++) {
            const int a = id[0], b = id[h ? 2 : 1], c = id[h ? 3 : 2];
            const float *pa = s->v[a], *pb = s->v[b], *pc = s->v[c];
            const float e1[3] = { pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2] }, e2[3] = { pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2] };
            const float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
            const float o = n[0] * outward[f][0] + n[1] * outward[f][1] + n[2] * outward[f][2];
            if (o <= 0) sm_triangle(s, a, b, c, group[f]);
            else sm_triangle(s, a, c, b, group[f]);
        }
    }
}

/* The cube again, clustered: every face asks for its own corners, each a little off the nominal one (a far mesh whose vertices of one limb lie within a cell of each
 * other), the key is sm_cell_key's. The winding comes from the nominal corners, so it is the model's whatever the jitter. */
static void cube_clustered(sm_t *s, float cell, unsigned node, float jitter) {
    sm_begin_cell(s, cell);
    for (int f = 0; f < 6; f++) {
        int id[4];
        for (int k = 0; k < 4; k++) {
            const float *c = corner[face[f][k]];
            const float sgn = (f + k) & 1 ? 1.0f : -1.0f;
            const float p[3] = { c[0] + sgn * jitter, c[1] - sgn * jitter, c[2] + sgn * jitter * 0.5f };
            float key[3];
            sm_cell_key(cell, node, p, key);
            id[k] = sm_vertex(s, key, p);
        }
        for (int h = 0; h < 2; h++) {
            const int a = h ? 0 : 0, b = h ? 2 : 1, c3 = h ? 3 : 2;
            const float *pa = corner[face[f][a]], *pb = corner[face[f][b]], *pc = corner[face[f][c3]];
            const float e1[3] = { pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2] }, e2[3] = { pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2] };
            const float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
            const float o = n[0] * outward[f][0] + n[1] * outward[f][1] + n[2] * outward[f][2];
            if (o <= 0) sm_triangle(s, (unsigned)id[a], (unsigned)id[b], (unsigned)id[c3], node);
            else sm_triangle(s, (unsigned)id[a], (unsigned)id[c3], (unsigned)id[b], node);
        }
    }
}

int main(void) {
    static sm_t s;
    static float out[SM_VOL_TRIS_MAX][3][3];
    const unsigned one[6] = { 1, 1, 1, 1, 1, 1 };
    const float down[3] = { 0, -1, 0 }, floor_pt[3] = { 0, -5, 10 }, up[3] = { 0, 1, 0 };

    /* straight down: only the top face is lit, four wall edges, a closed volume of the right size */
    cube(&s, one);
    CHECK(s.nv == 8 && s.nt == 12, "cube %d vertices %d triangles", s.nv, s.nt);
    CHECK(sm_light(&s, down) == 1 && s.nlit == 2 && s.ne == 4, "down: %d lit %d edges", s.nlit, s.ne);
    CHECK(sm_volume_tris(&s, 0) == 12, "volume tris %u", sm_volume_tris(&s, 0));
    unsigned n = sm_extrude(&s, 0, down, floor_pt, up, out);
    CHECK(n == 12 && closed(out, (int)n), "closed %u", n);
    float vol = 0;
    for (unsigned i = 0; i < n; i++) vol += tri_volume(out[i]);
    CHECK(fabsf(fabsf(vol) - 4.0f * ((1.0f - SM_BIAS) - (-5.0f - SM_MARGIN))) < 0.01f, "volume %f", vol);

    /* the seams (a copy of each corner per face) are welded: 8 vertices, no wall across a face edge shared by two lit triangles */
    cube(&s, one);
    CHECK(s.nv == 8 && sm_light(&s, down) == 1 && s.ne == 4, "welded: %d vertices %d edges", s.nv, s.ne);

    /* a leaning light: two faces lit, six wall edges (the cube edges around the L), closed */
    const float lean[3] = { 0.70710678f, -0.70710678f, 0.0f };
    cube(&s, one);
    CHECK(sm_light(&s, lean) == 1 && s.nlit == 4 && s.ne == 6, "lean: %d lit %d edges", s.nlit, s.ne);
    n = sm_extrude(&s, 0, lean, floor_pt, up, out);
    CHECK(n == 20 && closed(out, (int)n), "lean closed %u", n);

    /* one volume per node: the top face split over two groups, each its own closed volume (an arm over a chest must not cancel) */
    const unsigned halves[6] = { 1, 1, 1, 1, 3, 1 };
    cube(&s, halves);
    s.group[8] = 7;   /* the two triangles of the +y face are triangles 8 and 9 */
    CHECK(sm_light(&s, down) == 2 && s.vol[0].group == 3 && s.vol[1].group == 7, "two volumes %u", s.nvol);
    for (unsigned v = 0; v < 2; v++) {
        n = sm_extrude(&s, v, down, floor_pt, up, out);
        CHECK(n == 8 && n == sm_volume_tris(&s, v) && closed(out, (int)n), "group volume %u: %u triangles", v, n);
    }

    /* a plane the light grazes gives nothing; no lit triangle gives no volume */
    const float graze[3] = { 0.99503719f, -0.09950372f, 0.0f };
    cube(&s, one);
    sm_light(&s, graze);
    CHECK(sm_extrude(&s, 0, graze, floor_pt, up, out) == 0, "grazing plane");

    /* the winding is the engine's: a triangle level.c back_facing keeps (a . (b x c) > 0 from the eye) is lit by a light running away from the eye */
    const float away[3] = { 0, 0, 1 };
    sm_begin(&s);
    {
        const float pa[3] = { -1, -1, 5 }, pb[3] = { 1, -1, 5 }, pc[3] = { 0, 1, 5 };
        const int a = sm_vertex(&s, pa, pa), b = sm_vertex(&s, pb, pb), c = sm_vertex(&s, pc, pc);
        sm_triangle(&s, (unsigned)a, (unsigned)b, (unsigned)c, 1);
    }
    CHECK(sm_light(&s, away) == 1 && s.nlit == 1 && s.ne == 3, "front-facing triangle lit by a light away from the eye");
    sm_begin(&s);
    {
        const float pa[3] = { -1, -1, 5 }, pb[3] = { 1, -1, 5 }, pc[3] = { 0, 1, 5 };
        const int a = sm_vertex(&s, pa, pa), b = sm_vertex(&s, pb, pb), c = sm_vertex(&s, pc, pc);
        sm_triangle(&s, (unsigned)a, (unsigned)c, (unsigned)b, 1);
    }
    CHECK(sm_light(&s, away) == 0, "back-facing triangle not lit");

    /* limits: too many triangles, too many vertices, too many lit: the hero keeps its limb prisms */
    sm_begin(&s);
    for (int i = 0; i < SM_MAX_TRIS + 1; i++) sm_triangle(&s, 0, 1, 2, 1);
    CHECK(s.full && sm_light(&s, down) == 0, "triangle limit");
    sm_begin(&s);
    for (int i = 0; i < SM_MAX_VERTS + 1; i++) {
        const float k[3] = { (float)i, 0, 0 };
        sm_vertex(&s, k, k);
    }
    CHECK(s.full, "vertex limit");

    /* CALIBUR's layer (her ask 2026-11-03: as SoulCalibur, 1ST_READ.BIN 0x8c03ebd6 / 0x8c03cd18): one triangle per lit triangle, flat on the plane plus SM_LAYER_LIFT */
    {
        static sm_lit_t L;
        cube(&s, one);
        CHECK(sm_light(&s, down) == 1, "layer: the top face lit");
        sm_lit_copy(&L, &s);
        CHECK(L.nv == s.nv && L.nlit == s.nlit && L.nvol == 1 && L.vol[0].lit_n == s.vol[0].lit_n, "lit copy: %d v %d lit", L.nv, L.nlit);
        n = sm_layer(&L, 0, down, floor_pt, up, out);
        CHECK(n == 2 && n == L.nlit, "layer: one triangle per lit triangle (%u)", n);
        float area = 0, lo = 1e9f, hi = -1e9f;
        for (unsigned i = 0; i < n; i++) {
            const float *A = out[i][0], *B = out[i][1], *C = out[i][2];
            area += fabsf((B[0] - A[0]) * (C[2] - A[2]) - (C[0] - A[0]) * (B[2] - A[2])) * 0.5f;
            for (int k = 0; k < 3; k++) { if (out[i][k][1] < lo) lo = out[i][k][1]; if (out[i][k][1] > hi) hi = out[i][k][1]; }
        }
        CHECK(fabsf(area - 4.0f) < 1e-3f, "layer: the 2 x 2 footprint (%f)", area);
        CHECK(fabsf(hi - (-5.0f + SM_LAYER_LIFT)) < 1e-4f && fabsf(lo - (-5.0f + SM_LAYER_LIFT)) < 1e-4f, "layer: every corner at the lift: %f .. %f", lo, hi);
        /* the light leaning 45 degrees: the footprint slides along it (facing 0.71, over the cap: SoulCalibur's m is |L.y| itself) */
        cube(&s, one);
        CHECK(sm_light(&s, lean) == 1, "layer lean");
        sm_lit_copy(&L, &s);
        n = sm_layer(&L, 0, lean, floor_pt, up, out);
        float xlo = 1e9f, xhi = -1e9f;
        lo = 1e9f; hi = -1e9f;
        for (unsigned i = 0; i < n; i++)
            for (int k = 0; k < 3; k++) {
                if (out[i][k][0] < xlo) xlo = out[i][k][0];
                if (out[i][k][0] > xhi) xhi = out[i][k][0];
                if (out[i][k][1] < lo) lo = out[i][k][1];
                if (out[i][k][1] > hi) hi = out[i][k][1];
            }
        CHECK(n == 4 && n == L.nlit, "layer lean: the top and the lit side, %u", n);
        CHECK(fabsf(xlo - 3.0f) < 1e-3f && fabsf(xhi - 7.0f) < 1e-3f, "layer lean: slid along the light (x %f .. %f)", xlo, xhi);
        CHECK(fabsf(hi - lo) < 1e-4f && fabsf(lo - (-5.0f + SM_LAYER_LIFT)) < 1e-4f, "layer lean: flat at the lift");
        /* a low light (20 degrees over the floor, facing 0.34): the slide is capped at height / SM_LAYER_STRETCH (SoulCalibur's max(|L.y|, 0.5)), not height / 0.34 */
        const float low[3] = { 0.93969262f, -0.34202014f, 0.0f };
        cube(&s, one);
        CHECK(sm_light(&s, low) == 1, "layer low light");
        sm_lit_copy(&L, &s);
        n = sm_layer(&L, 0, low, floor_pt, up, out);
        xhi = -1e9f;
        for (unsigned i = 0; i < n; i++)
            for (int k = 0; k < 3; k++) if (out[i][k][0] > xhi) xhi = out[i][k][0];
        CHECK(fabsf(xhi - (1.0f + 6.0f * 0.93969262f / SM_LAYER_STRETCH)) < 1e-3f, "layer: the cap holds the slide to 2 x the height (x %f)", xhi);   /* the top corner x 1, 6 over the floor */
        /* two nodes: a layer each */
        cube(&s, halves);
        s.group[8] = 7;
        CHECK(sm_light(&s, down) == 2, "layer: two volumes");
        sm_lit_copy(&L, &s);
        for (unsigned v = 0; v < 2; v++) CHECK(sm_layer(&L, v, down, floor_pt, up, out) == 1, "layer group %u", v);
        /* a plane the light grazes gives nothing */
        cube(&s, one);
        sm_light(&s, graze);
        sm_lit_copy(&L, &s);
        CHECK(sm_layer(&L, 0, graze, floor_pt, up, out) == 0, "layer: grazing plane");
        /* a triangle UNDER the plane (a sole through the floor) lands on it at the lift */
        sm_begin(&s);
        {
            const float pa[3] = { -1, -5.2f, 9 }, pb[3] = { 1, -5.2f, 9 }, pc[3] = { 0, -5.1f, 11 };
            const int a = sm_vertex(&s, pa, pa), b = sm_vertex(&s, pb, pb), c = sm_vertex(&s, pc, pc);
            sm_triangle(&s, (unsigned)a, (unsigned)b, (unsigned)c, 1);   /* its top faces up: lit by a light going down */
        }
        if (sm_light(&s, down) == 1) {
            sm_lit_copy(&L, &s);
            n = sm_layer(&L, 0, down, floor_pt, up, out);
            CHECK(n == 1 && fabsf(out[0][0][1] - (-5.0f + SM_LAYER_LIFT)) < 1e-4f && fabsf(out[0][2][1] - (-5.0f + SM_LAYER_LIFT)) < 1e-4f, "layer: under the plane, lifted onto it");
        } else CHECK(0, "layer: the sole triangle is lit");
        /* Keyes' proxy: 78 lit triangles -> 78 modifier triangles (the prisms sent 624): a strip of 39 quads facing up */
        sm_begin(&s);
        for (int q = 0; q < 39; q++) {
            const float x0 = (float)q * 0.1f, x1 = x0 + 0.1f;
            const float p0[3] = { x0, 0, 9 }, p1[3] = { x1, 0, 9 }, p2[3] = { x1, 0, 10 }, p3[3] = { x0, 0, 10 };
            const int a = sm_vertex(&s, p0, p0), b = sm_vertex(&s, p1, p1), c = sm_vertex(&s, p2, p2), d = sm_vertex(&s, p3, p3);
            sm_triangle(&s, (unsigned)a, (unsigned)b, (unsigned)c, 1);
            sm_triangle(&s, (unsigned)a, (unsigned)c, (unsigned)d, 1);
        }
        CHECK(sm_light(&s, down) == 1 && s.nlit == 78, "strip: %d lit", s.nlit);
        sm_lit_copy(&L, &s);
        CHECK(sm_layer(&L, 0, down, floor_pt, up, out) == 78 && sm_prisms(&L, 0, down, floor_pt, up, out) == 78 * SM_PRISM_TRIS, "78 lit: the layer 78, the prisms 624");
    }

    /* WORLD SERIES clustering (a character whose far mesh is over the caps: Keyes' 208 lit triangles, the Halo 2 Chief's 4253 vertices): the cell ladder, the key, the mean,
     * the dropped repeats, a closed volume from a jittered mesh, the caps still binding */
    CHECK(sm_cell_size(0, 0.09f) == 0.0f && sm_cell_size(1, 0.0f) == 0.0f && sm_cell_size(SM_CELL_LEVELS, 0.09f) == 0.0f, "level 0, no unit and a level past the ladder: no clustering");
    for (unsigned l = 2; l < SM_CELL_LEVELS; l++) CHECK(sm_cell_size(l, 0.09f) > sm_cell_size(l - 1, 0.09f) && sm_cell_size(1, 0.09f) > 0.0f, "cell ladder grows at level %u", l);
    CHECK(fabsf(sm_cell_size(3, 0.1f) - 0.035f) < 1e-6f, "level 3 is 0.35 x the unit");
    {
        const float p[3] = { 0.31f, -0.52f, 1.07f };
        float k0[3], k1[3], k2[3], k3[3], k4[3];
        sm_cell_key(0.0f, 5, p, k0);
        CHECK(same(k0, p), "cell 0: the position itself is the key");
        sm_cell_key(0.1f, 5, p, k1);
        const float q[3] = { 0.349f, -0.51f, 1.01f }, r[3] = { 0.41f, -0.52f, 1.07f };
        sm_cell_key(0.1f, 5, q, k2);
        sm_cell_key(0.1f, 6, p, k3);
        sm_cell_key(0.1f, 5, r, k4);
        CHECK(same(k1, k2), "two positions of one cell and node share a key");
        CHECK(!same(k1, k3), "another node is another key");
        CHECK(!same(k1, k4), "the next cell is another key");
        const float far_p[3] = { 1e9f, -1e9f, 1e9f };
        float kf[3];
        sm_cell_key(0.01f, 63, far_p, kf);
        CHECK(kf[0] == 4000.0f && kf[1] == -4000.0f, "a position far outside is clamped, not wrapped");
    }
    {
        static sm_t c;
        cube_clustered(&c, 0.7f, 3, 0.03f);   /* corners within 0.06 of each other, a cell of 0.7 (the corners lie inside cells, not on their edges) */
        CHECK(c.nv == 8 && c.nt == 12, "jittered cube clusters to 8 vertices, 12 triangles: %d / %d", c.nv, c.nt);
        for (int v = 0; v < c.nv; v++) CHECK(c.cnt[v] == 3, "vertex %d has %d members", v, c.cnt[v]);
        float worst = 0.0f;   /* the mean of its members, not the first one's position */
        for (int v = 0; v < c.nv; v++)
            for (int a = 0; a < 3; a++) {
                float best = 1e9f;
                for (int k = 0; k < 8; k++) best = fminf(best, fabsf(c.v[v][a] - corner[k][a]));
                worst = fmaxf(worst, best);
            }
        CHECK(worst < 0.03f, "cluster mean stays near the corner: %f", worst);
        cube_clustered(&c, 0.7f, 3, 0.0f);   /* the lit test on the exact cube: a jittered corner tilts the side faces by a hair, which a light along them would count */
        CHECK(sm_light(&c, down) == 1 && c.ne == 4 && c.nlit == 2, "clustered cube lit from above: %d lit %d edges", c.nlit, c.ne);
        n = sm_extrude(&c, 0, down, floor_pt, up, out);
        CHECK(n == 12 && closed(out, (int)n), "clustered volume closed %u", n);
        /* repeats and flat triangles */
        const unsigned before = c.nt;
        CHECK(sm_triangle(&c, c.tri[0][0], c.tri[0][1], c.tri[0][2], 3) == 1 && c.nt == before, "the same triangle again is dropped");
        CHECK(sm_triangle(&c, c.tri[0][1], c.tri[0][2], c.tri[0][0], 3) == 1 && c.nt == before, "its rotation is the same triangle");
        CHECK(sm_triangle(&c, c.tri[0][0], c.tri[0][0], c.tri[0][2], 3) == 1 && c.nt == before, "a flat triangle is dropped");
        CHECK(sm_triangle(&c, c.tri[0][0], c.tri[0][2], c.tri[0][1], 3) == 1 && c.nt == before + 1, "the opposite winding is kept: a thin sheet has both faces");
        /* level 0 (sm_begin) is untouched: repeats stay, the weld is exact */
        sm_begin(&c);
        for (int i = 0; i < 3; i++) sm_triangle(&c, 0, 1, 2, 1);
        CHECK(c.nt == 3 && c.cell == 0.0f, "without a cell nothing is dropped");
        /* a node's cells are its own: the same cube in two nodes is two sets of vertices */
        cube_clustered(&c, 0.7f, 3, 0.0f);
        const float p0[3] = { -1, -1, 9 };
        float key[3];
        sm_cell_key(0.7f, 4, p0, key);
        const int other = sm_vertex(&c, key, p0);
        CHECK(other == 8 && c.nv == 9, "another node's vertex at a used corner is a new vertex: %d", other);
        /* the caps still bind: more cells than vertices */
        sm_begin_cell(&c, 0.01f);
        for (int i = 0; i < SM_MAX_VERTS + 1; i++) {
            const float k[3] = { (float)i, 0, 0 };
            sm_vertex(&c, k, k);
        }
        CHECK(c.full, "vertex limit in a clustered walk");
    }

    /* sm_prisms (2026-10-23, Brooks' Ren_ShadowStrips: one closed volume per lit triangle, so overlapping layers never cancel): 8 triangles per lit
     * triangle, each group closed on its own; extruded from the body to the floor, or laid flat as a slab on it */
    {
        static sm_lit_t L;
        cube(&s, one);
        CHECK(sm_light(&s, down) == 1 && s.nlit == 2, "prisms: down lit %d", s.nlit);
        sm_lit_copy(&L, &s);
        n = sm_prisms(&L, 0, down, floor_pt, up, out);
        CHECK(n == SM_PRISM_TRIS * s.nlit, "prisms: %u triangles", n);
        for (unsigned g = 0; g < n; g += SM_PRISM_TRIS)
            CHECK(closed(out + g, (int)SM_PRISM_TRIS), "prism %u closed", g / SM_PRISM_TRIS);
        float pv = 0;
        for (unsigned k = 0; k < n; k++) pv += tri_volume(out[k]);
        const float h = (1.0f - SM_BIAS) - (-5.0f - SM_MARGIN);
        CHECK(fabsf(fabsf(pv) - 4.0f * h) < 0.02f, "prisms volume %f want %f", pv, 4.0f * h);
        CHECK(sm_prisms(&L, 0, (const float[3]){ 1, 0, 0 }, floor_pt, up, out) == 0, "prisms: grazing plane");
    }
    if (failures) return 1;
    printf("shadow_mesh_test: ok\n");
    return 0;
}
