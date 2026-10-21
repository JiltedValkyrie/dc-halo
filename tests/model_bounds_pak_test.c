/* Smoke test for src/model_bounds.h on SHIPPED model data: every DCMD in the given models.pak files (assets_build/<map>/models.pak) is bounded with
 * model_bounds_build, posed at random (rigid, negative scale, contraction) and viewed through a random frustum; a part, or placement, the sphere test calls
 * beyond a plane must have every vertex beyond that plane in level.c's real outcode_k (level_outcode.h, written by tests/test_model_bounds.py).
 * Also checks the data assumptions the cull rests on: node 0 below the node count, weights at most 32767, part tables inside the vertex array, 64 nodes at most.
 * Usage: model_bounds_pak_test <models.pak>... ; exits 1 on a violation, a broken assumption or when no model was found. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level_outcode.h"
#include "model_bounds.h"

static uint32_t rng_state = 777u;
static float frand(void) { rng_state = rng_state * 1664525u + 1013904223u; return (float)(rng_state >> 8) * (1.0f / 16777216.0f); }
static float fr(float a, float b) { return a + (b - a) * frand(); }

static void rotq(float r[9]) {
    float q[4], n2;
    do { n2 = 0; for (int k = 0; k < 4; k++) { q[k] = fr(-1, 1); n2 += q[k] * q[k]; } } while (n2 < 0.1f || n2 > 1.0f);
    const float s = 1 / sqrtf(n2), x = q[0] * s, y = q[1] * s, z = q[2] * s, w = q[3] * s;
    r[0] = 1 - 2 * (y * y + z * z); r[1] = 2 * (x * y - w * z);     r[2] = 2 * (x * z + w * y);
    r[3] = 2 * (x * y + w * z);     r[4] = 1 - 2 * (x * x + z * z); r[5] = 2 * (y * z - w * x);
    r[6] = 2 * (x * z - w * y);     r[7] = 2 * (y * z + w * x);     r[8] = 1 - 2 * (x * x + y * y);
}

int main(int argc, char **argv) {
    long models = 0, violations = 0, inside_fail = 0, bad_data = 0, vertices = 0, culled = 0, kept = 0, unbounded = 0;
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        const long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *pk = malloc((size_t)sz);
        if (fread(pk, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(pk); bad_data++; continue; }
        fclose(f);
        uint32_t count;
        memcpy(&count, pk + 4, 4);
        for (uint32_t k = 0; k < count; k++) {
            uint32_t off, size;
            memcpy(&off, pk + 8 + k * 12 + 4, 4);
            memcpy(&size, pk + 8 + k * 12 + 8, 4);
            if ((long)off + (long)size > sz || size < 80 || memcmp(pk + off, "DCMD", 4)) continue;
            const uint8_t *d = pk + off;
            uint16_t h[8];
            uint32_t vcount, o[10];
            memcpy(h, d + 4, 16);
            memcpy(&vcount, d + 20, 4);
            memcpy(o, d + 36, 40);
            const unsigned nodes = h[0], nparts = h[6];
            models++;
            if (nodes > MODEL_BOUNDS_MAX_NODES || o[7] + (size_t)vcount * 24 > size || o[6] + (size_t)nparts * 40 > size) { bad_data++; continue; }
            const uint8_t *V = d + o[7], *P = d + o[6];
            for (uint32_t i = 0; i < vcount; i++) {
                uint16_t w;
                memcpy(&w, V + i * 24 + 22, 2);
                if (w > 32767 || (nodes && V[i * 24 + 20] >= nodes)) bad_data++;
            }
            float *centre = malloc(nodes * 12 + 12), *radius = malloc(nodes * 4 + 4);
            uint64_t *part_nodes = malloc(nparts * 8 + 8);
            const uint64_t all = model_bounds_build(V, vcount, P, nparts, nodes, centre, radius, part_nodes);
            if (!all && vcount) { unbounded++; free(centre); free(radius); free(part_nodes); continue; }
            shz_vec4_t (*rows)[3] = malloc(nodes * sizeof(*rows) + 1);
            uint8_t *oc = malloc(vcount + 1);
            for (int pose = 0; pose < 12; pose++) {
                const int mode = pose % 3;   /* 0 rigid, 1 negative scale, 2 contraction */
                const float scale = (mode == 1 ? -1.0f : 1.0f) * fr(0.5f, 2.0f);
                const float org[3] = { fr(-60, 60), fr(-60, 60), fr(-10, 100) };
                for (unsigned n = 0; n < nodes; n++) {
                    float rot[9];
                    rotq(rot);
                    for (int q = 0; q < 3; q++) {
                        const float rs = mode == 2 ? fr(0.7f, 1.0f) : 1.0f;
                        rows[n][q] = shz_vec4_init(scale * rs * rot[q * 3], scale * rs * rot[q * 3 + 1], scale * rs * rot[q * 3 + 2], org[q] + fr(-2, 2));
                    }
                }
                const float kx = fr(0.4f, 2.0f), ky = fr(0.3f, 1.5f), nz = fr(0.05f, 0.5f), fz = fr(30, 300);
                const mb_frustum_t fr_ = mb_frustum(kx, ky, nz, fz);
                const uint8_t keep = frand() < 0.3f ? (uint8_t)~2u : 0xFF;
                uint8_t out[64];
                const int inside = mb_nodes_classify(&fr_, centre, radius, all, nodes, scale, (const shz_vec4_t (*)[3])rows, out, 1);
                for (uint32_t i = 0; i < vcount; i++) {
                    const uint8_t *vb = V + i * 24;
                    float v[3];
                    uint16_t wq;
                    memcpy(v, vb, 12);
                    memcpy(&wq, vb + 22, 2);
                    unsigned n0 = vb[20], n1 = vb[21];
                    if (n0 >= nodes) n0 = 0;
                    if (n1 >= nodes) n1 = n0;
                    const float w = wq * (1.0f / 32767.0f);
                    const shz_vec4_t v4 = shz_vec4_init(v[0], v[1], v[2], 1);
                    shz_vec3_t p = shz_vec3_init(shz_vec4_dot(rows[n0][0], v4), shz_vec4_dot(rows[n0][1], v4), shz_vec4_dot(rows[n0][2], v4));
                    if (w < 0.999f && n1 != n0) {
                        const shz_vec3_t q = shz_vec3_init(shz_vec4_dot(rows[n1][0], v4), shz_vec4_dot(rows[n1][1], v4), shz_vec4_dot(rows[n1][2], v4));
                        p = shz_vec3_add(shz_vec3_scale(p, w), shz_vec3_scale(q, 1 - w));
                    }
                    oc[i] = outcode_k(p.x, p.y, p.z, kx, ky, GUARD * kx, GUARD * ky, nz, fz) & keep;
                    vertices++;
                }
                for (unsigned p = 0; p < nparts; p++) {
                    uint32_t first, cnt;
                    memcpy(&first, P + p * 40 + 4, 4);
                    memcpy(&cnt, P + p * 40 + 8, 4);
                    const unsigned bits = mb_set_out(out, part_nodes[p]) & keep & OUT_PLANES;
                    if (!bits) { kept++; continue; }
                    culled++;
                    unsigned common = OUT_PLANES;
                    for (uint32_t i = first; i < first + cnt && i < vcount; i++) common &= oc[i];
                    if (cnt && (common & bits) != bits) violations++;
                }
                if (inside)
                    for (uint32_t i = 0; i < vcount; i++)
                        if (oc[i] & (OUT_PLANES | OUT_GUARD)) inside_fail++;
            }
            free(oc); free(rows); free(centre); free(radius); free(part_nodes);
        }
        free(pk);
    }
    printf("pak models %ld unbounded %ld vertices %ld parts culled %ld kept %ld violations %ld inside_fail %ld bad_data %ld\n",
           models, unbounded, vertices, culled, kept, violations, inside_fail, bad_data);
    if (!models || !culled || !kept) { printf("FAIL: vacuous run\n"); return 1; }
    return violations || inside_fail || bad_data || unbounded ? 1 : 0;
}
