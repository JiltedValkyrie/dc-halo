/* src/mp_item_rest.h: the rest pose of a netgame item (OpenCE items.c item_align_to_normal_and_point). The marker comes out ON the contact point, its up axis along the normal,
 * for a flat floor, slopes, a marker pointing straight down, and the real ground point markers of the retail weapons (rifle, pistol, plasma pistol, ball). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_item_rest.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* anim_mat_from (q, t): the matrix of a quaternion as src/anim.c builds it, R_matrix(q) = R_std(conj(q)): columns forward, left, up, then the position. */
static void marker_from(const float q[4], const float t[3], float m[12]) {
    const float len = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);   /* the probe prints 3 decimals; the model data holds unit quaternions */
    const float x = -q[0] / len, y = -q[1] / len, z = -q[2] / len, w = q[3] / len;   /* the conjugate */
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + z * w);     m[2] = 2 * (x * z - y * w);
    m[3] = 2 * (x * y - z * w);     m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z + x * w);
    m[6] = 2 * (x * z + y * w);     m[7] = 2 * (y * z - x * w);     m[8] = 1 - 2 * (x * x + y * y);
    m[9] = t[0]; m[10] = t[1]; m[11] = t[2];
}

static void world_marker(const float r[9], const float pos[3], const float m[12], float axes[9], float at[3]) {   /* the marker in the world: R * marker, origin + R * position */
    for (int c = 0; c < 3; c++)
        for (int k = 0; k < 3; k++) axes[c * 3 + k] = r[k * 3] * m[c * 3] + r[k * 3 + 1] * m[c * 3 + 1] + r[k * 3 + 2] * m[c * 3 + 2];
    for (int k = 0; k < 3; k++) at[k] = pos[k] + r[k * 3] * m[9] + r[k * 3 + 1] * m[10] + r[k * 3 + 2] * m[11];
}

static void check(const char *what, const float m[12], const float contact[3], const float n[3]) {
    float r[9], pos[3], axes[9], at[3];
    mp_item_rest(m, contact, n, r, pos);
    world_marker(r, pos, m, axes, at);
    const float *up = axes + 6, *fwd = axes;
    CHECK(fabsf(at[0] - contact[0]) < 1e-4f && fabsf(at[1] - contact[1]) < 1e-4f && fabsf(at[2] - contact[2]) < 1e-4f, "%s: marker on the contact point (%.5f %.5f %.5f)", what, at[0], at[1], at[2]);
    CHECK(fabsf(up[0] - n[0]) < 1e-4f && fabsf(up[1] - n[1]) < 1e-4f && fabsf(up[2] - n[2]) < 1e-4f, "%s: marker up along the normal (%.5f %.5f %.5f)", what, up[0], up[1], up[2]);
    CHECK(fabsf(fwd[0] * n[0] + fwd[1] * n[1] + fwd[2] * n[2]) < 1e-4f, "%s: marker forward in the surface", what);
    /* the object matrix is a rotation: orthonormal rows, determinant +1 */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            const float d = r[i * 3] * r[j * 3] + r[i * 3 + 1] * r[j * 3 + 1] + r[i * 3 + 2] * r[j * 3 + 2];
            CHECK(fabsf(d - (i == j)) < 1e-4f, "%s: rows %d %d orthonormal (%.5f)", what, i, j, d);
        }
    const float det = r[0] * (r[4] * r[8] - r[5] * r[7]) - r[1] * (r[3] * r[8] - r[5] * r[6]) + r[2] * (r[3] * r[7] - r[4] * r[6]);
    CHECK(fabsf(det - 1.0f) < 1e-4f, "%s: a rotation, not a mirror (det %.5f)", what, det);
}

int main(void) {
    static const float up[3] = { 0, 0, 1 };
    const float slope20[3] = { 0.342020f, 0.0f, 0.939693f }, slope45[3] = { 0.0f, -0.707107f, 0.707107f }, contact[3] = { 12.5f, -40.0f, 3.25f };
    /* the retail ground point markers (bloodgulch models, halotags probe 2026-11-04): rotation quaternion (x y z w), translation */
    static const struct { const char *name; float q[4], t[3]; } gp[] = {
        { "assault rifle", { -0.504f, -0.5f, -0.5f, -0.495f }, { 0, 0, 0 } },
        { "pistol", { 0.704f, -0.009f, 0.009f, 0.71f }, { 0, 0, 0 } },
        { "shotgun", { -0.636f, 0, 0, 0.772f }, { 0, 0, 0 } },
        { "plasma rifle", { 0.707f, 0, 0, 0.707f }, { 0, 0, 0 } },
        { "rocket launcher", { -0.623f, 0, 0, 0.783f }, { 0, 0, 0 } },
        { "sniper rifle", { -0.695f, 0, 0, 0.719f }, { 0, 0, 0 } },
        { "ball", { 0, -0.035f, 0, 0.999f }, { -0.004f, 0, -0.03f } },
    };
    for (unsigned i = 0; i < sizeof(gp) / sizeof(gp[0]); i++) {
        float m[12];
        marker_from(gp[i].q, gp[i].t, m);
        check(gp[i].name, m, contact, up);
        check(gp[i].name, m, contact, slope20);
        check(gp[i].name, m, contact, slope45);
    }
    /* identity marker on a flat floor: the item keeps its rotation (the origin on the contact point) */
    {
        const float id[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
        float r[9], pos[3];
        mp_item_rest(id, contact, up, r, pos);
        CHECK(fabsf(r[0] - 1) < 1e-5f && fabsf(r[4] - 1) < 1e-5f && fabsf(r[8] - 1) < 1e-5f && fabsf(r[1]) < 1e-5f && fabsf(r[3]) < 1e-5f, "identity marker, flat floor: identity rotation");
        CHECK(fabsf(pos[0] - contact[0]) < 1e-5f && fabsf(pos[2] - contact[2]) < 1e-5f, "identity marker: origin on the contact");
    }
    /* a marker lying along +x (its up is the model's +x): on a flat floor the model's +x axis points up */
    {
        float m[12] = { 0, 0, -1, 0, 1, 0, 1, 0, 0, 0, 0, 0 };   /* forward -z, left y, up +x */
        float r[9], pos[3];
        mp_item_rest(m, contact, up, r, pos);
        CHECK(fabsf(r[6] - 1) < 1e-4f, "the model's +x axis stands up (r[6] %.4f)", r[6]);
        check("lying marker", m, contact, up);
    }
    /* a marker pointing straight down (up = model -z): the fallback branch, no NaN, still on the contact */
    {
        float m[12] = { 1, 0, 0, 0, -1, 0, 0, 0, -1, 0.02f, 0.01f, 0.05f };
        check("straight down", m, contact, up);
        float r[9], pos[3];
        mp_item_rest(m, contact, up, r, pos);
        CHECK(isfinite(r[0]) && isfinite(pos[2]), "finite");
    }
    /* a marker offset: the origin is above the floor by the rotated offset, and the marker is 0 wu from the plane (no 0.05 lift) */
    {
        float m[12];
        marker_from(gp[0].q, gp[0].t, m);
        m[9] = 0.0f; m[10] = 0.0f; m[11] = -0.06f;
        float r[9], pos[3], axes[9], at[3];
        mp_item_rest(m, contact, up, r, pos);
        world_marker(r, pos, m, axes, at);
        CHECK(fabsf(at[2] - contact[2]) < 1e-5f, "marker exactly on the floor plane (%.6f)", at[2] - contact[2]);
    }
    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("mp item rest ok\n");
    return 0;
}
