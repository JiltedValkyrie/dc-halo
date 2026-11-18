/* F-BSP-OUTCODE-CLASS: level.c xform_positions (the class-specialised copy of the direct loop, extracted into the included header by tests/test_bsp_outcode_class.py) must store, for
 * every vertex of every chunk, the byte the full outcode_k gives, and return the OR of them: random chunks (a box of vertices), random views, near / far / frustum numbers, the chunk
 * classes 0 / 1 / 2 all hit (counted, a vacuous run fails). Usage: bsp_outcode_class_test [mutate]  mutate gives every chunk a too small box: the test must then see a wrong
 * outcode (exit 0 only if it does). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bsp_xform.h"
#include <sh4zam_dce/shz_dce_xform.h>   /* level.c includes it: xform_positions runs shz_dce_xform_vertex32 (its software form on the host: the plain loop) */

typedef struct { uint16_t cluster, material; uint32_t first_index, index_count, first_vertex, vertex_count; float lo[3], hi[3]; uint32_t pad; } bsp_chunk;
static float *xf;
static uint8_t *xf_out;
static shz_mat3x4_t view_mat;
static float frustum_x, frustum_y, near_z, frame_far_z;
#include "level_slice.h"   /* xform_positions_cls / xform_positions, copied from level.c */

static uint32_t rng_state = 24680u;
static float frand(void) { rng_state = rng_state * 1664525u + 1013904223u; return (float)(rng_state >> 8) * (1.0f / 16777216.0f); }
static float fr(float a, float b) { return a + (b - a) * frand(); }

int main(int argc, char **argv) {
    (void)argv;
    const int mutate = argc > 1;
    enum { MAXV = 300 };
    xf = malloc((size_t)MAXV * XF_STRIDE * sizeof(float));
    xf_out = malloc(MAXV);
    bsp_vertex *src = malloc(sizeof(bsp_vertex) * (MAXV + 4));
    long chunks = 0, bad = 0, any_bad = 0, cls_n[3] = { 0, 0, 0 };
    for (int t = 0; t < 60000; t++) {
        float q[4], n2;
        do { n2 = 0; for (int k = 0; k < 4; k++) { q[k] = fr(-1, 1); n2 += q[k] * q[k]; } } while (n2 < 0.1f || n2 > 1.0f);
        const float s = 1.0f / sqrtf(n2), x = q[0] * s, y = q[1] * s, z = q[2] * s, w = q[3] * s;
        const float rot[9] = { 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y) };
        float e[12];   /* column major 3x4: elem[3 k + j] = world axis k's j-th view coordinate; the translation last */
        for (int k = 0; k < 3; k++) for (int j = 0; j < 3; j++) e[3 * k + j] = rot[3 * j + k];
        e[9] = fr(-30, 30); e[10] = fr(-30, 30); e[11] = fr(-5, 60);
        memcpy(view_mat.elem, e, sizeof(e));
        frustum_x = fr(0.4f, 2.0f); frustum_y = fr(0.3f, 1.5f); near_z = fr(0.01f, 0.5f); frame_far_z = fr(40.0f, 400.0f);
        const float cen[3] = { fr(-60, 60), fr(-60, 60), fr(-60, 100) }, half = (t % 3 == 0) ? fr(0.2f, 3.0f) : fr(1.0f, 30.0f);
        const uint32_t n = 16 + (uint32_t)(frand() * (MAXV - 16));
        bsp_chunk c;
        memset(&c, 0, sizeof(c));
        c.vertex_count = n;
        for (int a = 0; a < 3; a++) { c.lo[a] = 1e30f; c.hi[a] = -1e30f; }
        for (uint32_t i = 0; i < n; i++) {
            memset(&src[i], 0, sizeof(src[i]));
            const float p[3] = { cen[0] + fr(-half, half), cen[1] + fr(-half, half), cen[2] + fr(-half, half) };
            src[i].x = p[0]; src[i].y = p[1]; src[i].z = p[2]; src[i].u = fr(0, 4); src[i].v = fr(0, 4);
            for (int a = 0; a < 3; a++) { if (p[a] < c.lo[a]) c.lo[a] = p[a]; if (p[a] > c.hi[a]) c.hi[a] = p[a]; }
        }
        if (mutate) for (int a = 0; a < 3; a++) { c.lo[a] = cen[a]; c.hi[a] = cen[a]; }   /* a box too small for its vertices: the classes lie */
        const uint32_t got = xform_positions(&c, src);
        shz_xmtrx_load_3x4(&view_mat);
        uint32_t ref_any = 0;
        const float kx = frustum_x, ky = frustum_y, gkx = GUARD * kx, gky = GUARD * ky;
        for (uint32_t i = 0; i < n; i++) {
            const shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z));
            const uint8_t oc = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, near_z, frame_far_z);
            if (oc != xf_out[i]) bad++;
            ref_any |= oc;
        }
        if (got != ref_any) any_bad++;
        chunks++;
        if (!mutate) {
            static xf_planes_t pl;
            xf_planes_get(&pl, view_mat.elem, kx, ky, gkx, gky, near_z, frame_far_z);
            cls_n[xf_classify(&pl, c.lo, c.hi)]++;
        }
    }
    printf("chunks %ld bad %ld any_bad %ld classes %ld/%ld/%ld\n", chunks, bad, any_bad, cls_n[0], cls_n[1], cls_n[2]);
    if (mutate) return bad || any_bad ? 0 : 1;
    if (bad || any_bad) return 1;
    if (cls_n[0] < 500 || cls_n[1] < 500 || cls_n[2] < 500) { printf("FAIL: vacuous run\n"); return 1; }
    return 0;
}
