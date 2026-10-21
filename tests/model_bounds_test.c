/* Host test for src/model_bounds.h, the posed node-sphere cull (docs/PERF_NOTES.md "Posed node-sphere cull").
 *
 * The property: a part, or a placement, that the sphere test calls beyond a frustum plane has every one of its vertices beyond that plane in the real per vertex
 * outcode (level.c outcode_k, copied by tests/test_model_bounds.py into level_outcode.h with the OUT_* defines), so draw_part's triangle loop would have rejected
 * every triangle: no false culls, and a spheres-contain-vertices check on the load time build. The vertex transform repeats part_vertices' skinned path (node 0
 * image, the weighted blend with node 1's image for w < 0.999, node indices clamped, keep_mask for distant models and shooters).
 * Pose modes (see POSE_MODES): rigid rotations at placement scales 0.4..2.5, negative scales (a mirrored model), contractions (each matrix row scaled 0.7..1.0, what
 * anim_mat_from gives from a quaternion shorter than unit), huge and tiny scales, the cinematic far plane of 8192 with positions out to 6000 wu, and a view matrix
 * made slightly non orthonormal (camera shake). Also: mb_set_out against a plain loop over the set bits (the de Bruijn bit index).
 * Usage: model_bounds_test [shrink]  shrink scales every sphere radius (a mutation: below 1 the test must find false culls, and it exits 0 only if it does). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level_outcode.h"
#include "model_bounds.h"

static uint32_t rng_state = 12345u;
static float frand(void) {   /* [0, 1) */
    rng_state = rng_state * 1664525u + 1013904223u;
    return (float)(rng_state >> 8) * (1.0f / 16777216.0f);
}
static float frange(float lo, float hi) { return lo + (hi - lo) * frand(); }
static unsigned urand(unsigned n) { return (unsigned)(frand() * (float)n) % n; }

static void random_rotation(float r[9]) {
    float q[4], n2 = 0;
    do { n2 = 0; for (int k = 0; k < 4; k++) { q[k] = frange(-1, 1); n2 += q[k] * q[k]; } } while (n2 < 0.1f || n2 > 1.0f);
    const float s = 1.0f / sqrtf(n2), x = q[0] * s, y = q[1] * s, z = q[2] * s, w = q[3] * s;
    r[0] = 1 - 2 * (y * y + z * z); r[1] = 2 * (x * y - w * z);     r[2] = 2 * (x * z + w * y);
    r[3] = 2 * (x * y + w * z);     r[4] = 1 - 2 * (x * x + z * z); r[5] = 2 * (y * z - w * x);
    r[6] = 2 * (x * z - w * y);     r[7] = 2 * (y * z + w * x);     r[8] = 1 - 2 * (x * x + y * y);
}

static void make_pose_rows(int mode, float scale, unsigned nodes, const float origin[3], float spread, shz_vec4_t (*rows)[3]) {
    for (unsigned n = 0; n < nodes; n++) {
        float rot[9], trans[3];
        random_rotation(rot);
        for (int k = 0; k < 3; k++) trans[k] = origin[k] + frange(-spread, spread);
        for (int a = 0; a < 3; a++) {
            float row_scale = 1.0f;
            if (mode == 2) row_scale = frange(0.7f, 1.0f);   /* contraction: each row shorter, singular values stay <= 1 */
            if (mode == 4) row_scale = frange(1.0f, 1.0008f);   /* and a stretch: the worst singular value a shaken view matrix reaches (under MODEL_BOUNDS_REL) */
            float m[3] = { rot[a * 3], rot[a * 3 + 1], rot[a * 3 + 2] };
            if (mode == 4)   /* camera shake: the rows off orthonormal by up to 5e-4 per entry (camera shake of fractions of a degree, singular values off by under 1e-3) */
                for (int k = 0; k < 3; k++) m[k] += frange(-5e-4f, 5e-4f);
            rows[n][a] = shz_vec4_init(scale * row_scale * m[0], scale * row_scale * m[1], scale * row_scale * m[2], trans[a]);
        }
    }
}

#define POSE_MODES 6   /* 0 rigid, 1 negative scale, 2 contraction, 3 huge scale or far, 4 shake, 5 tiny scale */

static int check_set_out(void) {   /* mb_set_out against the plain loop over the set bits, with bit positions across both 32 bit words */
    int bad = 0;
    uint8_t out[64];
    for (int t = 0; t < 4000; t++) {
        for (int n = 0; n < 64; n++) out[n] = (uint8_t)(urand(4) ? 0x3F ^ (1u << urand(6)) : urand(64));
        uint64_t set = 0;
        const int bitsn = urand(5);
        for (int k = 0; k < bitsn; k++) set |= 1ull << urand(64);
        if (t % 7 == 0) set = (uint64_t)urand(65536) << (urand(4) * 16);
        unsigned want = set ? MB_PLANES : 0;
        for (int n = 0; n < 64; n++) if ((set >> n) & 1) want &= out[n];
        if (mb_set_out(out, set) != want) bad++;
    }
    for (int n = 0; n < 32; n++) if (mb_ctz32(1u << n) != (unsigned)n || mb_ctz32((1u << n) | 0x80000000u) != (unsigned)n) bad++;
    return bad;
}

#define MAXN 24
#define MAXV 600
#define MAXP 12

int main(int argc, char **argv) {
    const float shrink = argc > 1 ? (float)atof(argv[1]) : 1.0f;
    const int mutate = shrink < 1.0f;
    long models = 0, tested_parts = 0, culled_parts = 0, kept_parts = 0, culled_placements = 0, inside_placements = 0, violations = 0, contain_fail = 0;
    long blended_total = 0, vertices_checked = 0, inside_fail = 0, culled_by_plane[6] = { 0 }, set_out_fail = check_set_out();
    long mode_viol[POSE_MODES] = { 0 }, mode_culled[POSE_MODES] = { 0 };
    for (int model = 0; model < 400; model++) {
        const unsigned nodes = 1 + urand(MAXN);
        const unsigned nparts = 1 + urand(MAXP);
        static uint8_t verts[MAXV * 24];
        static uint8_t parts[MAXP * 40];
        uint32_t vcount = 0;
        memset(parts, 0, sizeof(parts));
        for (unsigned p = 0; p < nparts; p++) {
            uint32_t count = urand(10) == 0 ? 0 : 1 + urand(MAXV / MAXP - 1);   /* some empty parts */
            memcpy(parts + p * 40 + 4, &vcount, 4);
            memcpy(parts + p * 40 + 8, &count, 4);
            const unsigned home = urand(nodes);   /* a part mostly lives on a few nodes, as a body part does */
            for (uint32_t i = 0; i < count; i++, vcount++) {
                uint8_t *vb = verts + vcount * 24;
                memset(vb, 0, 24);
                float v[3] = { frange(-1.2f, 1.2f), frange(-1.2f, 1.2f), frange(-1.2f, 1.2f) };
                if (urand(8) == 0) { v[0] *= 4; v[1] *= 0.2f; }   /* a long thin limb, a far vertex */
                memcpy(vb, v, 12);
                unsigned n0 = urand(3) ? home : urand(nodes + 3);   /* some node indices out of range: clamped to 0 */
                unsigned n1 = urand(2) ? (n0 + 1) % (nodes + 2) : urand(nodes + 3);
                uint16_t wq = urand(3) ? 32767 : (uint16_t)urand(32768);
                if (urand(20) == 0) wq = 32734;   /* beside the 0.999 line */
                vb[20] = (uint8_t)n0; vb[21] = (uint8_t)n1;
                memcpy(vb + 22, &wq, 2);
            }
        }
        float centre[MAXN * 3], radius[MAXN];
        uint64_t part_nodes[MAXP];
        const uint64_t all = model_bounds_build(verts, vcount, parts, nparts, nodes, centre, radius, part_nodes);
        models++;
        /* spheres contain their vertices, in every image a vertex can take; part sets hold the vertex's nodes */
        uint64_t seen = 0;
        for (unsigned p = 0; p < nparts; p++) {
            uint32_t first, count;
            memcpy(&first, parts + p * 40 + 4, 4); memcpy(&count, parts + p * 40 + 8, 4);
            for (uint32_t i = first; i < first + count; i++) {
                const uint8_t *vb = verts + i * 24;
                float v[3]; uint16_t wq;
                memcpy(v, vb, 12); memcpy(&wq, vb + 22, 2);
                unsigned n0 = vb[20], n1 = vb[21];
                if (n0 >= nodes) n0 = 0;
                if (n1 >= nodes) n1 = n0;
                const int blended = wq * (1.0f / 32767.0f) < 0.999f && n1 != n0;
                blended_total += blended;
                const unsigned members[2] = { n0, n1 };
                for (int s = 0; s < 1 + blended; s++) {
                    const unsigned n = members[s];
                    const float dx = v[0] - centre[n * 3], dy = v[1] - centre[n * 3 + 1], dz = v[2] - centre[n * 3 + 2];
                    if (sqrtf(dx * dx + dy * dy + dz * dz) > radius[n] * (1.0f + 1e-6f) || radius[n] < 0.0f) contain_fail++;
                    if (!((part_nodes[p] >> n) & 1)) contain_fail++;
                    seen |= 1ull << n;
                }
            }
        }
        if (seen != all) contain_fail++;
        /* a node no vertex moves has no sphere */
        for (unsigned n = 0; n < nodes; n++)
            if ((((all >> n) & 1) == 0) != (radius[n] < 0.0f)) contain_fail++;

        for (int pose = 0; pose < 60; pose++) {
            /* this frame: each node a similarity (uniform scale, rotation) and a view space position around the placement; the camera's frustum numbers */
            const int mode = pose % POSE_MODES;
            float scale = frange(0.4f, 2.5f);
            if (mode == 1) scale = -frange(0.4f, 2.5f);
            if (mode == 3) scale = frange(5.0f, 60.0f);
            if (mode == 5) scale = frange(0.001f, 0.2f);
            float spread = 3.0f, far_lo = 30.0f, far_hi = 200.0f;
            float origin[3] = { frange(-40, 40), frange(-40, 40), frange(-20, 70) };
            if (mode == 3) {   /* the cinematic far plane of space exteriors (8192) with a ship thousands of wu away, and a big scale */
                spread = 100.0f;
                if (urand(2)) { far_lo = 8000.0f; far_hi = 8200.0f; origin[0] = frange(-6000, 6000); origin[1] = frange(-6000, 6000); origin[2] = frange(3000, 8300); }
                else { origin[0] = frange(-3000, 3000); origin[1] = frange(-3000, 3000); origin[2] = frange(-100, 3000); far_lo = 1000.0f; far_hi = 4000.0f; }
            }
            shz_vec4_t rows[MAXN][3];
            make_pose_rows(mode, scale, nodes, origin, spread, rows);
            const float kx = frange(0.4f, 2.0f), ky = frange(0.3f, 1.5f), nz = frange(0.05f, 0.5f), fz = frange(far_lo, far_hi);
            const float gkx = GUARD * kx, gky = GUARD * ky;
            const mb_frustum_t fr = mb_frustum(kx, ky, nz, fz);
            const uint8_t keep = urand(3) ? 0xFF : (uint8_t)~(1u << 1);   /* a distant model or a shooter keeps no far plane */
            uint8_t out[64];
            float shrunk[MAXN];
            for (unsigned n = 0; n < nodes; n++) shrunk[n] = radius[n] * shrink;
            const int inside = mb_nodes_classify(&fr, centre, shrunk, all, nodes, scale, (const shz_vec4_t (*)[3])rows, out, 1);
            uint8_t out_quiet[64];
            if (mb_nodes_classify(&fr, centre, shrunk, all, nodes, scale, (const shz_vec4_t (*)[3])rows, out_quiet, 0) != 0) set_out_fail++;   /* not asked: 0 */
            for (unsigned n = 0; n < nodes; n++) if (((all >> n) & 1) && out_quiet[n] != out[n]) set_out_fail++;
            const int whole = (mb_set_out(out, all) & keep & OUT_PLANES) != 0;
            culled_placements += whole;
            inside_placements += inside;

            /* the real per vertex outcodes of the whole vertex array, as part_vertices computes them */
            static uint8_t oc[MAXV];
            for (uint32_t i = 0; i < vcount; i++) {
                const uint8_t *vb = verts + i * 24;
                float v[3]; uint16_t wq;
                memcpy(v, vb, 12); memcpy(&wq, vb + 22, 2);
                unsigned n0 = vb[20], n1 = vb[21];
                if (n0 >= nodes) n0 = 0;
                if (n1 >= nodes) n1 = n0;
                const float w = wq * (1.0f / 32767.0f);
                const shz_vec4_t v4 = shz_vec4_init(v[0], v[1], v[2], 1.0f);
                shz_vec3_t p = shz_vec3_init(shz_vec4_dot(rows[n0][0], v4), shz_vec4_dot(rows[n0][1], v4), shz_vec4_dot(rows[n0][2], v4));
                if (w < 0.999f && n1 != n0) {
                    shz_vec3_t q = shz_vec3_init(shz_vec4_dot(rows[n1][0], v4), shz_vec4_dot(rows[n1][1], v4), shz_vec4_dot(rows[n1][2], v4));
                    p = shz_vec3_add(shz_vec3_scale(p, w), shz_vec3_scale(q, 1.0f - w));
                }
                oc[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz) & keep;
                vertices_checked++;
            }
            int all_parts_culled = 1;
            for (unsigned p = 0; p < nparts; p++) {
                uint32_t first, count;
                memcpy(&first, parts + p * 40 + 4, 4); memcpy(&count, parts + p * 40 + 8, 4);
                const unsigned bits = mb_set_out(out, part_nodes[p]) & keep & OUT_PLANES;
                tested_parts++;
                if (bits) {
                    culled_parts++;
                    for (int b = 0; b < 6; b++) culled_by_plane[b] += (bits >> b) & 1;
                    /* every vertex shares at least one plane with the verdict: all of them are beyond it */
                    unsigned common = OUT_PLANES;
                    for (uint32_t i = first; i < first + count; i++) common &= oc[i];
                    if (count && (common & bits) != bits) { violations++; mode_viol[mode]++; }
                    mode_culled[mode]++;
                } else {
                    kept_parts++;
                    all_parts_culled &= count == 0;
                }
            }
            if (whole)   /* a whole placement skipped: every part must be (the part set is inside the union) */
                for (unsigned p = 0; p < nparts; p++)
                    if (!(mb_set_out(out, part_nodes[p]) & keep & OUT_PLANES) && part_nodes[p]) violations++;
            if (whole && !all_parts_culled) {   /* and then no vertex of any part may be inside all planes */
                unsigned common = OUT_PLANES;
                for (uint32_t i = 0; i < vcount; i++) common &= oc[i];
                if (!(common & keep)) violations++;
            }
            if (inside)   /* wholly inside: no vertex has any outcode bit, the guard band included */
                for (uint32_t i = 0; i < vcount; i++)
                    if (oc[i] & (OUT_PLANES | OUT_GUARD)) inside_fail++;
        }
    }
    printf("models %ld vertices %ld blended %ld parts %ld culled %ld kept %ld placements culled %ld inside %ld violations %ld inside_fail %ld contain_fail %ld planes",
           models, vertices_checked, blended_total, tested_parts, culled_parts, kept_parts, culled_placements, inside_placements, violations, inside_fail, contain_fail);
    for (int b = 0; b < 6; b++) printf(" %ld", culled_by_plane[b]);
    printf(" modes");
    for (int m = 0; m < POSE_MODES; m++) printf(" %ld/%ld", mode_viol[m], mode_culled[m]);
    printf(" set_out_fail %ld\n", set_out_fail);
    if (mutate) {
        if (violations == 0) { printf("FAIL: a radius scaled by %.2f found no false cull, the test has no power\n", shrink); return 1; }
        return 0;
    }
    if (violations || inside_fail || contain_fail || set_out_fail) return 1;
    if (culled_parts < 2000 || kept_parts < 2000 || culled_placements < 200 || inside_placements < 100 || blended_total < 5000) { printf("FAIL: vacuous run\n"); return 1; }
    for (int b = 0; b < 6; b++) if (culled_by_plane[b] < 50) { printf("FAIL: plane %d barely exercised\n", b); return 1; }
    for (int m = 0; m < POSE_MODES; m++) if (mode_culled[m] < 100) { printf("FAIL: pose mode %d barely exercised\n", m); return 1; }
    return 0;
}
