/* Host test for src/bsp_xform.h (the BSP chunk transform loops of level.c xform_chunk): the new loops give byte for byte the xf / xf_out / xf_argb
 * of the loop they replaced, on real BSP geometry from many camera poses, and the box classes never claim an outcode bit that a vertex has.
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/bsp_xform_test.c -lm -o build/bsp_xform_test
 *   build/bsp_xform_test [file.dcb ...]     (default: assets_build/disc/a10/bsp/a10a.dcb and a few others when present) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bsp_xform.h"

typedef struct {
    uint16_t cluster, material;
    uint32_t first_index, index_count, first_vertex, vertex_count;
    float lo[3], hi[3];
    uint32_t pad;
} bsp_chunk;

static int failures;
#define CHECK(cond) do { if (!(cond)) { if (failures++ < 20) printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static uint32_t rng = 12345u;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) * (1.0f / 16777216.0f); }

/* The loop before: ftrv, store, outcode_k, u v. */
static void ref_positions(float *o, uint8_t *oc, const bsp_vertex *s, uint32_t n, float kx, float ky, float gkx, float gky, float nz, float fz) {
    for (uint32_t i = 0; i < n; i++) {
        shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(s[i].x, s[i].y, s[i].z));
        o[i * XF_STRIDE + 0] = p.x; o[i * XF_STRIDE + 1] = p.y; o[i * XF_STRIDE + 2] = p.z;
        oc[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz);
        o[i * XF_STRIDE + 3] = s[i].u; o[i * XF_STRIDE + 4] = s[i].v;
    }
}

/* The colour code before, for the LIT / ADD modes without sample or beam. */
static uint32_t ref_argb(uint32_t alpha, uint32_t bytes, float bk, int unit, int floor_on) {
    float r = ((bytes >> 16) & 255) * bk, g = ((bytes >> 8) & 255) * bk, b = (bytes & 255) * bk;
    int exact = unit;
    if (floor_on) {
        uint32_t mx = (bytes >> 16) & 255, mg = (bytes >> 8) & 255, mb = bytes & 255;
        mx = mx > mg ? mx : mg; mx = mx > mb ? mx : mb;
        if (mx < 26) exact = 0;
        flashlight_floor(&r, &g, &b);
    }
    return exact ? alpha | (bytes & 0x00ffffffu) : pack_rgb(alpha, r, g, b);
}

static void test_dark_lane(void) {
    for (uint32_t c = 0; c < (1u << 24); c++) {
        const uint32_t rr = c >> 16, gg = (c >> 8) & 255, bb = c & 255;
        uint32_t mx = rr > gg ? rr : gg; mx = mx > bb ? mx : bb;
        if (xf_dark(0x80000000u | c) != (mx < 26)) { CHECK(0); return; }
    }
}

static void test_colours(void) {
    const float bk = 1.0f / 255.0f;
    enum { N = 4096 };
    static bsp_vertex v[N];
    static uint32_t out[N];
    for (int round = 0; round < 6; round++) {
        for (int i = 0; i < N; i++) {
            rng = rng * 1664525u + 1013904223u;
            uint32_t c = rng >> 8;
            if (round & 1) c &= 0x1f1f1f;   /* many dark vertices */
            v[i].argb = 0xa5000000u | c;
        }
        for (int fl = 0; fl < 2; fl++) {
            xf_argb_exact(v, out, N, 0xff000000u, fl, bk);
            for (int i = 0; i < N; i++) CHECK(out[i] == ref_argb(0xff000000u, v[i].argb, bk, 1, fl));
        }
    }
}

static void look(float *e, float px, float py, float pz, float yaw, float pitch, float roll) {
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    shz_vec3_t f = shz_vec3_init(cy * cp, sy * cp, sp);
    shz_vec3_t l0 = shz_vec3_init(-sy, cy, 0.0f);
    shz_vec3_t u0 = shz_vec3_cross(f, l0);   /* up */
    shz_vec3_t r0 = shz_vec3_neg(l0);
    shz_vec3_t r = shz_vec3_add(shz_vec3_scale(r0, cr), shz_vec3_scale(u0, sr));
    shz_vec3_t u = shz_vec3_sub(shz_vec3_scale(u0, cr), shz_vec3_scale(r0, sr));
    e[0] = r.x; e[1] = u.x; e[2] = f.x;
    e[3] = r.y; e[4] = u.y; e[5] = f.y;
    e[6] = r.z; e[7] = u.z; e[8] = f.z;
    shz_vec3_t eye = shz_vec3_init(px, py, pz);
    e[9] = -shz_vec3_dot(eye, r); e[10] = -shz_vec3_dot(eye, u); e[11] = -shz_vec3_dot(eye, f);
}

static unsigned long long vtx_cls[3], chunks_cls[3], vtx_total;
static unsigned long long bit_vtx[7];
static unsigned long long lazy_chunks, lazy_total;

static void run_bsp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("skip %s\n", path); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *bsp = malloc((size_t)n);
    if (fread(bsp, 1, (size_t)n, f) != (size_t)n || memcmp(bsp, "DCBS", 4)) { printf("bad %s\n", path); fclose(f); free(bsp); return; }
    fclose(f);
    if (bsp[4] >= 8) { printf("skip %s: DCBS v%u packs its vertices (20 B, #138 366b9b42): tests/bsp_vpack_test.c covers the unpack\n", path, (unsigned)bsp[4]); free(bsp); return; }
    uint32_t counts[7], offsets[7];
    memcpy(counts, bsp + 8, sizeof(counts)); memcpy(offsets, bsp + 64, sizeof(offsets));
    const bsp_chunk *chunks = (const bsp_chunk *)(bsp + offsets[2]);
    const bsp_vertex *verts = (const bsp_vertex *)(bsp + offsets[3]);
    float start[3]; memcpy(start, bsp + 92, sizeof(start));
    const uint32_t nc = counts[2];
    uint32_t maxv = 0;
    for (uint32_t i = 0; i < nc; i++) {
        CHECK(chunks[i].first_vertex + chunks[i].vertex_count <= counts[3]);
        if (chunks[i].vertex_count > maxv) maxv = chunks[i].vertex_count;
        /* the box must hold the vertices (the classes rely on it) */
        for (uint32_t k = 0; k < chunks[i].vertex_count; k++) {
            const bsp_vertex *v = &verts[chunks[i].first_vertex + k];
            const float p[3] = { v->x, v->y, v->z };
            for (int a = 0; a < 3; a++) CHECK(p[a] >= chunks[i].lo[a] - 0.005f && p[a] <= chunks[i].hi[a] + 0.005f);
        }
    }
    float *xa = malloc((size_t)(maxv + 8) * XF_STRIDE * sizeof(float)), *xb = malloc((size_t)(maxv + 8) * XF_STRIDE * sizeof(float));
    uint8_t *oa = malloc(maxv + 8), *ob = malloc(maxv + 8);
    static xf_planes_t pl;
    const float kxs[4] = { 1.0f, 1.3f, 0.9f, 1.8f }, kys[4] = { 0.75f, 0.98f, 0.7f, 1.4f }, nzs[4] = { 0.0117f, 0.1f, 0.01f, 0.25f }, fzs[4] = { 90.0f, 60.0f, 400.0f, 45.0f };
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (uint32_t i = 0; i < counts[3]; i += 7) {
        const float p[3] = { verts[i].x, verts[i].y, verts[i].z };
        for (int a = 0; a < 3; a++) { if (p[a] < lo[a]) lo[a] = p[a]; if (p[a] > hi[a]) hi[a] = p[a]; }
    }
    rng = 777u;
    for (int pose = 0; pose < 90; pose++) {
        float px, py, pz;
        if (pose == 0) { px = start[0]; py = start[1]; pz = start[2] + 0.6f; }
        else if (pose % 3 == 0) { const bsp_vertex *v = &verts[(uint32_t)(frand() * (counts[3] - 1))]; px = v->x + (frand() - 0.5f) * 0.4f; py = v->y + (frand() - 0.5f) * 0.4f; pz = v->z + 0.5f; }
        else { px = lo[0] + frand() * (hi[0] - lo[0]); py = lo[1] + frand() * (hi[1] - lo[1]); pz = lo[2] + frand() * (hi[2] - lo[2]); }
        float e[12];
        look(e, px, py, pz, frand() * 6.2831853f, (frand() - 0.5f) * 1.6f, pose % 5 == 4 ? (frand() - 0.5f) * 0.6f : 0.0f);
        const int q = pose & 3;
        const float kx = kxs[q], ky = kys[q], gkx = GUARD * kx, gky = GUARD * ky, nz = nzs[q], fz = fzs[q];
        shz_mat3x4_t m; memcpy(m.elem, e, sizeof(e));
        xf_planes_get(&pl, e, kx, ky, gkx, gky, nz, fz);
        for (uint32_t ci = 0; ci < nc; ci++) {
            const bsp_chunk *c = &chunks[ci];
            const bsp_vertex *src = &verts[c->first_vertex];
            const uint32_t nv = c->vertex_count;
            shz_xmtrx_load_3x4(&m);
            memset(xa, 0xAB, (size_t)nv * XF_STRIDE * sizeof(float)); memset(xb, 0xAB, (size_t)nv * XF_STRIDE * sizeof(float));
            ref_positions(xa, oa, src, nv, kx, ky, gkx, gky, nz, fz);
            const int cls = xf_classify(&pl, c->lo, c->hi);
            shz_xmtrx_load_3x4(&m);
            uint32_t any;
            if (cls == 0) any = xfp_loop(xb, ob, src, nv, 0, kx, ky, gkx, gky, nz, fz);
            else if (cls == 1) any = xfp_loop(xb, ob, src, nv, 1, kx, ky, gkx, gky, nz, fz);
            else any = xfp_loop(xb, ob, src, nv, 2, kx, ky, gkx, gky, nz, fz);
            uint32_t ref_any = 0;
            for (uint32_t i = 0; i < nv; i++) {
                CHECK(oa[i] == ob[i]);
                ref_any |= oa[i];
                for (int k = 0; k < 5; k++) CHECK(memcmp(&xa[i * XF_STRIDE + k], &xb[i * XF_STRIDE + k], 4) == 0);
                for (int bit = 0; bit < 7; bit++) bit_vtx[bit] += (oa[i] >> bit) & 1;
            }
            CHECK(any == ref_any);
            if (cls == 0) CHECK(ref_any == 0);
            if (cls == 1) CHECK((ref_any & ~(uint32_t)(4 | 8 | 16 | 32)) == 0);
            uint32_t all = 0xffu;
            for (uint32_t i = 0; i < nv; i++) all &= oa[i];
            if (all & OUT_PLANES) continue;   /* statistics: only chunks that are not wholly outside a plane, as the ones draw_chunk gets */
            vtx_cls[cls] += nv; chunks_cls[cls]++; vtx_total += nv;
            lazy_total++; lazy_chunks += !(ref_any & (OUT_NEAR | OUT_GUARD));
        }
    }
    free(xa); free(xb); free(oa); free(ob); free(bsp);
    printf("%s: %u chunks, %u vertices, boxes ok\n", path, (unsigned)nc, (unsigned)counts[3]);
}

int main(int argc, char **argv) {
    test_dark_lane();
    test_colours();
    if (argc > 1) {
        for (int i = 1; i < argc; i++) run_bsp(argv[i]);
    } else {
        static const char *def[] = { "assets_build/disc/a10/bsp/a10a.dcb", "assets_build/disc/a10/bsp/a10b.dcb", "assets_build/disc/a30/bsp/a30_a.dcb",
                                     "assets_build/disc/b30/bsp/b30a.dcb", "assets_build/disc/a50/bsp/a50_hangar.dcb" };
        for (unsigned i = 0; i < sizeof(def) / sizeof(def[0]); i++) run_bsp(def[i]);
    }
    if (vtx_total)
        printf("outcode class by vertices (random poses, chunks not wholly outside a plane): none %.1f%%  sides only %.1f%%  full %.1f%% ; chunks without a near/guard vertex %.1f%%\n",
               100.0 * vtx_cls[0] / vtx_total, 100.0 * vtx_cls[1] / vtx_total, 100.0 * vtx_cls[2] / vtx_total, 100.0 * lazy_chunks / lazy_total);
    if (failures) { printf("%d FAILURES\n", failures); return 1; }
    printf("bsp_xform_test OK\n");
    return 0;
}
