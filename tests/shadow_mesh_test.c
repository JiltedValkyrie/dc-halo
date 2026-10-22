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

    if (failures) return 1;
    printf("shadow_mesh_test: ok\n");
    return 0;
}
