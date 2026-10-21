/* Host test of src/shadow_volume.c (closed prisms for the PVR cheap-shadow modifier list, near-plane clip with cover polygons). Built by
 * tests/test_shadow_volume.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "shadow_volume.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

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

static int mesh_tris(const sv_mesh_t *m, float out[SV_CLIP_MAX_TRIS][3][3]) {
    for (unsigned t = 0; t < m->nt; t++)
        for (int k = 0; k < 3; k++) memcpy(out[t][k], m->v[m->tri[t][k]], 12);
    return m->nt;
}

static float soup_volume(float (*t)[3][3], int n) {
    float v = 0.0f;
    for (int i = 0; i < n; i++) v += tri_volume(t[i]);
    return v;
}

/* world -> a camera at the origin looking along +y, z up: x right, y up (world z), z depth (world y): a mirror, as level.c to_camera */
static void to_cam(sv_mesh_t *m, float cy) {
    for (unsigned i = 0; i < m->nv; i++) {
        float x = m->v[i][0], y = m->v[i][1] - cy, z = m->v[i][2];
        m->v[i][0] = x; m->v[i][1] = z; m->v[i][2] = y;
    }
}

int main(void) {
    static float tris[SV_CLIP_MAX_TRIS][3][3];
    sv_mesh_t m;

    /* the 12 triangle box: closed, outward, volume = footprint x length */
    const float top[3] = { 1.0f, 2.0f, 0.5f }, down[3] = { 0.0f, 0.0f, -1.0f }, ax[3] = { 0.3f, 0.0f, 0.0f }, ay[3] = { 0.0f, 0.2f, 0.0f };
    CHECK(sv_prism(&m, top, down, 2.0f, ax, ay, 4) == 12 && m.nv == 8, "box: 12 triangles, 8 corners (%d)", m.nt);
    int n = mesh_tris(&m, tris);
    CHECK(closed(tris, n), "box closed");
    CHECK(NEAR(soup_volume(tris, n), 0.6f * 0.4f * 2.0f, 1e-5f), "box volume %g", soup_volume(tris, n));
    CHECK(NEAR(m.v[0][0], 1.3f, 1e-6f) && NEAR(m.v[0][1], 2.2f, 1e-6f) && NEAR(m.v[4][2], -1.5f, 1e-6f), "box corners exact");
    /* the same box with the sweep reversed (axes flipped handedness): still outward */
    const float up[3] = { 0.0f, 0.0f, 1.0f };
    n = (sv_prism(&m, top, up, 2.0f, ax, ay, 4), mesh_tris(&m, tris));
    CHECK(closed(tris, n) && soup_volume(tris, n) > 0.0f, "box swept up: outward");

    /* the limb prism: 20 triangles, closed; an oblique sweep too */
    const float lean[3] = { 0.6f, 0.0f, -0.8f };
    CHECK(sv_prism(&m, top, lean, 1.0f, ax, ay, 6) == 20, "hexagon: 20 triangles");
    n = mesh_tris(&m, tris);
    CHECK(closed(tris, n) && soup_volume(tris, n) > 0.0f, "oblique hexagon closed, outward (%g)", soup_volume(tris, n));
    /* flat: the sweep inside the axes' plane, or no length */
    const float flat[3] = { 1.0f, 0.0f, 0.0f };
    CHECK(sv_prism(&m, top, flat, 1.0f, ax, ay, 4) == 0, "flat prism refused");
    CHECK(sv_prism(&m, top, down, 0.0f, ax, ay, 4) == 0, "zero length refused");
    CHECK(sv_prism(&m, top, down, 1.0f, ax, ay, 9) == 0 && sv_prism(&m, top, down, 1.0f, ax, ay, 2) == 0, "sides out of range");

    /* near clip: a box 1 wu ahead of the camera stays whole; one behind it is gone */
    const float ahead[3] = { 0.0f, 3.0f, 0.5f };
    sv_prism(&m, ahead, down, 1.0f, ax, ay, 4);
    to_cam(&m, 0.0f);
    CHECK(sv_clip_near(&m, 0.1f, tris) == 12, "in front: untouched");
    const float behind[3] = { 0.0f, -3.0f, 0.5f };
    sv_prism(&m, behind, down, 1.0f, ax, ay, 4);
    to_cam(&m, 0.0f);
    CHECK(sv_clip_near(&m, 0.1f, tris) == 0, "behind: nothing");

    /* a box across the near plane (depth 0.5 .. 1.5 wu, cut at 1.0): closed again by the cover, volume of the kept half, nothing in front of near */
    const float across[3] = { 0.0f, 1.0f, 0.5f }, along_y[3] = { 0.0f, 1.0f, 0.0f }, bx[3] = { 0.3f, 0.0f, 0.0f }, bz[3] = { 0.0f, 0.0f, 0.2f };
    sv_prism(&m, across, along_y, 1.0f, bx, bz, 4);   /* depth 1 .. 2 in camera space after to_cam(0.5) below: 0.5 .. 1.5 */
    to_cam(&m, 0.5f);
    float full = 0.0f;
    { static float whole[SV_CLIP_MAX_TRIS][3][3]; int w = mesh_tris(&m, whole); full = soup_volume(whole, w); }
    n = sv_clip_near(&m, 1.0f, tris);
    int cover = 0, behind_near = 0;
    for (int i = 0; i < n; i++) {
        cover += tris[i][0][2] == 1.0f && tris[i][1][2] == 1.0f && tris[i][2][2] == 1.0f;
        for (int k = 0; k < 3; k++) behind_near += tris[i][k][2] < 1.0f;
    }
    CHECK(n > 12 && cover >= 2 && !behind_near, "clipped box: %d triangles, %d cover, %d behind", n, cover, behind_near);
    CHECK(closed(tris, n), "clipped box closed");
    CHECK(NEAR(soup_volume(tris, n), 0.5f * full, 1e-5f), "kept half: %g of %g", soup_volume(tris, n), full);

    /* the camera inside a limb prism: the cover spans the volume's cut, the result is closed */
    const float around[3] = { 0.0f, 0.0f, 1.0f };
    sv_prism(&m, around, down, 2.0f, ax, ay, 6);
    to_cam(&m, 0.0f);
    n = sv_clip_near(&m, 0.05f, tris);
    cover = 0;
    for (int i = 0; i < n; i++) cover += tris[i][0][2] == 0.05f && tris[i][1][2] == 0.05f && tris[i][2][2] == 0.05f;
    CHECK(n > 0 && cover >= 2 && closed(tris, n), "camera inside: %d triangles, %d cover", n, cover);

    /* item 6: a biped 0.9 wu above the floor, straight down, radius 0.5: the box reaches past the floor by SV_MARGIN */
    shadow_caster_t c = { { 1.0f, 2.0f, 0.9f }, 0.5f, { 0.3f, 0.0f, 0.0f }, { 0.0f, 0.3f, 0.0f }, { 0.0f, 0.0f, -1.0f } };
    const float hit[3] = { 1.0f, 2.0f, 0.0f }, floor_n[3] = { 0.0f, 0.0f, 1.0f };
    float fade = sv_caster(&m, &c, hit, floor_n, 0.9f / 2.0f);
    float zmin = 1e9f, zmax = -1e9f;
    for (unsigned i = 0; i < m.nv; i++) { if (m.v[i][2] < zmin) zmin = m.v[i][2]; if (m.v[i][2] > zmax) zmax = m.v[i][2]; }
    CHECK(NEAR(fade, (2.0f - 0.9f) / 1.25f, 1e-5f) && m.nt == 4 * SV_CASTER_SIDES - 4, "caster octagon (fade %g, %d)", fade, m.nt);   /* round since 2026-10-21 */
    CHECK(NEAR(zmin, -SV_MARGIN, 1e-5f) && NEAR(zmax, 0.9f, 1e-5f), "from the centre to past the floor: %g .. %g", zmin, zmax);
    const float wall_n[3] = { 1.0f, 0.0f, 0.0f };
    CHECK(sv_caster(&m, &c, hit, wall_n, 0.45f) == 0.0f && m.nt == 0, "grazed surface: none");
    CHECK(sv_caster(&m, &c, hit, floor_n, 0.9f) == 0.0f, "fade under one half: none");
    /* a tilted floor (30 degrees) pads the bottom by the footprint x tan */
    const float tilt_n[3] = { 0.5f, 0.0f, 0.8660254f };
    sv_caster(&m, &c, hit, tilt_n, 0.45f);
    zmin = 1e9f;
    for (unsigned i = 0; i < m.nv; i++) if (m.v[i][2] < zmin) zmin = m.v[i][2];
    CHECK(zmin < -SV_MARGIN - 0.3f, "tilted floor pad (%g)", zmin);

    /* item 7a: a limb sphere 1 wu above the floor: from under the sphere to past the floor */
    const float knee[3] = { 0.0f, 0.0f, 1.0f };
    CHECK(sv_limb(&m, knee, 0.2f, down, hit, floor_n, 4.0f) == 20, "limb prism");
    zmin = 1e9f; zmax = -1e9f;
    float wide = 0.0f;
    for (unsigned i = 0; i < m.nv; i++) {
        if (m.v[i][2] < zmin) zmin = m.v[i][2];
        if (m.v[i][2] > zmax) zmax = m.v[i][2];
        float r = sqrtf(m.v[i][0] * m.v[i][0] + m.v[i][1] * m.v[i][1]);
        if (r > wide) wide = r;
    }
    CHECK(NEAR(zmax, 0.8f, 1e-5f) && NEAR(zmin, -SV_MARGIN, 1e-5f), "limb span %g .. %g", zmin, zmax);
    CHECK(NEAR(wide, 0.2f * SV_LIMB_WIDTH, 1e-3f), "limb width %g", wide);
    n = mesh_tris(&m, tris);
    CHECK(closed(tris, n) && soup_volume(tris, n) > 0.0f, "limb closed");
    /* a foot sphere through the floor: the prism still straddles the floor */
    const float foot[3] = { 0.0f, 0.0f, 0.05f };
    CHECK(sv_limb(&m, foot, 0.1f, down, hit, floor_n, 4.0f) == 20, "foot prism");
    zmin = 1e9f; zmax = -1e9f;
    for (unsigned i = 0; i < m.nv; i++) { if (m.v[i][2] < zmin) zmin = m.v[i][2]; if (m.v[i][2] > zmax) zmax = m.v[i][2]; }
    CHECK(zmax > 0.0f && zmin < 0.0f, "foot straddles %g .. %g", zmin, zmax);
    const float high[3] = { 0.0f, 0.0f, 5.0f };
    CHECK(sv_limb(&m, high, 0.2f, down, hit, floor_n, 4.0f) == 0, "out of reach: none");
    CHECK(sv_limb(&m, knee, 0.01f, down, hit, floor_n, 4.0f) == 0, "a finger joint: none");
    CHECK(sv_limb(&m, knee, 0.2f, down, hit, wall_n, 4.0f) == 0, "a wall: none");

    /* the 14 largest of 34 nodes, in node order; tiny and unused (-1) nodes never */
    float radius[34];
    for (int i = 0; i < 34; i++) radius[i] = (i % 3 == 0) ? -1.0f : 0.01f * (float)(i + 1);
    radius[5] = 0.015f;
    uint8_t pick[SV_HERO_NODES];
    unsigned picked = sv_pick_nodes(radius, 34, SV_HERO_NODES, pick);
    int ordered = 1, largest = 1;
    for (unsigned i = 0; i < picked; i++) {
        if (i && pick[i] <= pick[i - 1]) ordered = 0;
        if (radius[pick[i]] < 0.01f * 13.0f) largest = 0;
    }
    CHECK(picked == SV_HERO_NODES && ordered && largest, "pick %u, ordered %d, largest %d", picked, ordered, largest);
    const float few[3] = { 0.1f, -1.0f, 0.001f };
    CHECK(sv_pick_nodes(few, 3, SV_HERO_NODES, pick) == 1 && pick[0] == 0, "only usable nodes");

    /* the global factor: OpenCE's lerp in luminance, floored */
    const float black[3] = { 0.0f, 0.0f, 0.0f }, grey[3] = { 0.5f, 0.5f, 0.5f };
    CHECK(sv_shadow_scale(black, 1.0f) == SV_SCALE_MIN && sv_shadow_scale(black, 0.0f) == 1.0f, "floor and none");
    CHECK(NEAR(sv_shadow_scale(grey, 1.0f), 0.5f, 1e-5f), "grey shadow halves (%g)", sv_shadow_scale(grey, 1.0f));
    CHECK(NEAR(sv_scale_step(1.0f, 0.5f), 1.0f - 0.5f * SV_SCALE_RATE, 1e-6f), "step");
    CHECK(sv_vertex_units(280, 14) == 588, "vertex units");

    if (failures) { printf("shadow_volume_test: %d failures\n", failures); return 1; }
    printf("shadow_volume_test: ok\n");
    return 0;
}
