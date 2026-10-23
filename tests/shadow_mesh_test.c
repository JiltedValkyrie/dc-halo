/* Host test of src/shadow_mesh.c (the Brooks mesh shadow volumes of OBJECT SHADOWS WORLD SERIES). Built by tests/test_shadow_mesh.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "shadow_mesh.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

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
    static float scr[SM_MAX_VERTS][3];
    const unsigned one[6] = { 1, 1, 1, 1, 1, 1 };

    /* every triangle casts (no facing test, Brooks' KMY_CULLING_NONE); the seams (a copy of each corner per face) are welded, so a node that is a closed
     * solid has no boundary: its inner sides cancel and none is sent */
    cube(&s, one);
    CHECK(s.nv == 8 && s.nt == 12, "cube %d vertices %d triangles", s.nv, s.nt);
    CHECK(sm_volumes(&s) == 1 && s.ne == 0 && sm_volume_tris(&s, 0) == 12, "closed node: %u edges, %u tris", s.ne, sm_volume_tris(&s, 0));

    /* one volume per node: the +y face in node 3, the rest node 1; each gets a side per edge of the seam between them (4 each) */
    const unsigned split[6] = { 1, 1, 1, 1, 3, 1 };
    cube(&s, split);
    CHECK(sm_volumes(&s) == 2 && s.vol[0].group == 1 && s.vol[1].group == 3, "two volumes %u", s.nvol);
    CHECK(s.vol[0].tri_n == 10 && s.vol[0].edge_n == 4 && s.vol[1].tri_n == 2 && s.vol[1].edge_n == 4, "seam edges %u %u", s.vol[0].edge_n, s.vol[1].edge_n);
    CHECK(sm_volume_tris(&s, 0) == 14 && sm_volume_tris(&s, 1) == 6, "volume tris");

    /* a lone triangle: itself and three sides to the apex (Ren_ShadowStrips' first triangle of a strip) */
    sm_begin(&s);
    {
        const float pa[3] = { -1, -1, 5 }, pb[3] = { 1, -1, 5 }, pc[3] = { 0, 1, 5 };
        const int a = sm_vertex(&s, pa, pa), b = sm_vertex(&s, pb, pb), c = sm_vertex(&s, pc, pc);
        sm_triangle(&s, (unsigned)a, (unsigned)b, (unsigned)c, 2);
        for (int k = 0; k < 3; k++) { scr[k][0] = 300.0f + 10.0f * k; scr[k][1] = 200.0f + 5.0f * k; scr[k][2] = 0.2f * SM_PUSH; }
    }
    CHECK(sm_volumes(&s) == 1 && s.ne == 3, "lone triangle: 3 edges");
    float apex[3];
    sm_apex(scr[0], 0.0f, 3.0f, 0.18f * SM_PUSH, apex);
    CHECK(apex[0] == scr[0][0] && apex[1] == scr[0][1] + SM_APEX_REACH && apex[2] == 0.18f * SM_PUSH, "apex straight down the screen, at the reference depth");
    unsigned n = sm_screen_volume(&s, 0, (const float (*)[3])scr, apex, out);
    CHECK(n == 4 && n == sm_volume_tris(&s, 0), "4 triangles (%u)", n);
    for (unsigned t = 1; t < n; t++)
        CHECK(memcmp(out[t][2], apex, 12) == 0 && out[t][0][2] == 0.2f * SM_PUSH, "side %u to the apex", t);
    CHECK(memcmp(out[0][0], scr[0], 12) == 0 && memcmp(out[0][1], scr[1], 12) == 0 && memcmp(out[0][2], scr[2], 12) == 0, "the triangle itself");

    /* the column follows the light's screen direction (normalised); degenerate: straight down */
    sm_apex(scr[0], 3.0f, 4.0f, 0.1f, apex);
    CHECK(fabsf(apex[0] - (scr[0][0] + 0.6f * SM_APEX_REACH)) < 1.0f * 100 && fabsf(apex[1] - (scr[0][1] + 0.8f * SM_APEX_REACH)) < 100.0f, "leaning column");
    sm_apex(scr[0], 0.0f, 0.0f, 0.1f, apex);
    CHECK(apex[0] == scr[0][0] && apex[1] > SM_APEX_REACH * 0.5f, "no screen direction: down");
    CHECK(SM_PUSH == 499.0f / 500.0f, "Brooks' depth push");

    /* limits: too many triangles, too many vertices: the hero keeps its limb prisms */
    sm_begin(&s);
    for (int i = 0; i < SM_MAX_TRIS + 1; i++) sm_triangle(&s, 0, 1, 2, 1);
    CHECK(s.full && sm_volumes(&s) == 0, "triangle limit");
    sm_begin(&s);
    for (int i = 0; i < SM_MAX_VERTS + 1; i++) {
        const float k[3] = { (float)i, 0, 0 };
        sm_vertex(&s, k, k);
    }
    CHECK(s.full, "vertex limit");
    sm_begin(&s);
    CHECK(sm_volumes(&s) == 0, "nothing");

    if (failures) return 1;
    printf("shadow_mesh_test: ok\n");
    return 0;
}
