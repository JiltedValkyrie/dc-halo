/* Sky DCMD loader fuzz (Junior 2026-11-14): level.c load_sky_mesh, the function text itself (tests/test_loader_fuzz.py cuts it out of the source into the include below), fed
 * truncated, garbage and mutated DCMD blobs. Its malloc is a block that ENDS at an unreadable page, so one byte read past the blob is an access violation. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "dcmd_fit.h"

static void *gmalloc(size_t n) {
#ifdef _WIN32
    const size_t page = 4096, span = (n + page - 1) / page * page + page;
    uint8_t *base = VirtualAlloc(NULL, span + page, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD old;
    if (!base) exit(2);
    VirtualProtect(base + span, page, PAGE_NOACCESS, &old);
    uint8_t *p = base + span - n;
    return p - (uintptr_t)p % 8;   /* malloc's alignment (up to 7 slack bytes behind) */
#else
    return malloc(n ? n : 1);
#endif
}
static void gfree(void *p) { (void)p; }   /* the pages stay (small harness) */
#define printf(...) ((void)0)   /* the refusal row is not the result */
#define malloc(n) gmalloc(n)
#define free(p) gfree(p)

#define SKY_MAX_VERTICES 288
#define SKY_MAX_INDICES 1536
typedef struct { float v[SKY_MAX_VERTICES][5]; uint16_t idx[SKY_MAX_INDICES]; uint16_t sphere, galaxy; } sky_mesh_t;
static sky_mesh_t sky_mesh[2];
static uint8_t sky_mesh_ready[2];
static unsigned sky_dcmd_refused;
typedef struct { FILE *file; uint32_t offset, size; } model_row_t;
static const void *model_pak = (void *)1, *model_index = (void *)1;
static uint32_t model_index_count = 1;
static const uint8_t *blob_src;
static size_t blob_len;
static uint32_t find_tag(const void *t, uint32_t c, const char *n) { (void)t; (void)n; return c - 1; }
static void model_row(const void *p, const void *t, uint32_t k, int b, model_row_t *r) { (void)p; (void)t; (void)k; (void)b; r->file = NULL; r->offset = 0; r->size = (uint32_t)blob_len; }
static int loading_read(FILE *f, uint32_t off, void *dst, uint32_t n) { (void)f; (void)off; memcpy(dst, blob_src, n); return 1; }
#define shz_sqrtf sqrtf
typedef struct { float x, y, z; } shz_vec3_t;
static shz_vec3_t shz_vec3_init(float x, float y, float z) { shz_vec3_t v = { x, y, z }; return v; }
static float shz_vec3_dot(shz_vec3_t a, shz_vec3_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

#include "sky_dcmd_extract.inc"

static uint32_t rs = 0x9e3779b9u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static size_t seed_blob(uint8_t *b) {
    memset(b, 0, 400);
    memcpy(b, "DCMD", 4);
    const uint16_t h[8] = { 0, 0, 1, 1, 1, 1, 1, 0 };
    const uint32_t vc = 3, ic = 3, off[9] = { 0, 96, 136, 0, 184, 200, 208, 248, 320 };
    const float us = 1.0f, vs = 1.0f;
    memcpy(b + 4, h, 16); memcpy(b + 20, &vc, 4); memcpy(b + 24, &ic, 4); memcpy(b + 28, &us, 4); memcpy(b + 32, &vs, 4); memcpy(b + 36, off, 36);
    strcpy((char *)b + 96, "space");
    b[202] = 1;   /* geometry 0: first part 0, one part */
    const uint32_t part[4] = { 0, 3, 0, 3 };
    memcpy(b + 208 + 4, part, 16);
    const float verts[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    for (int i = 0; i < 3; i++) memcpy(b + 248 + 24 * i, verts[i], 12);
    const uint16_t idx[3] = { 0, 1, 2 };
    memcpy(b + 320, idx, 6);
    return 326;
}
static void run(const uint8_t *b, size_t n) { blob_src = b; blob_len = n; load_sky_mesh(0, "sky"); }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    uint8_t seed[400], w[400];
    const size_t n = seed_blob(seed);
    run(seed, n);
    if (!sky_mesh_ready[0]) { fprintf(stdout, "sky_dcmd_fuzz_test: the seed blob does not load\n"); return 1; }
    for (size_t cut = 0; cut <= n; cut++) run(seed, cut);
    for (unsigned r = 0; r < 60000; r++) {
        memcpy(w, seed, n);
        for (unsigned k = 1 + rnd() % 4; k; k--) {
            const size_t at = rnd() % n;
            switch (rnd() % 3) { case 0: w[at] = (uint8_t)rnd(); break; case 1: w[at] ^= (uint8_t)(1u << (rnd() & 7)); break; default: if (at + 4 <= n) { const uint32_t v = rnd() & 1 ? 0xffffffffu : rnd(); memcpy(w + at, &v, 4); } }
        }
        run(w, rnd() % 4 ? n : rnd() % (n + 1));
        if (r % 16 == 0) { for (size_t i = 4; i < n; i++) w[i] = (uint8_t)rnd(); run(w, n); }
        if (r % 5 == 0 && n >= 96) {   /* the region table is the last 40 bytes of the blob and its name has no NUL: strstr must not read on */
            uint32_t o1 = (uint32_t)(n - 40);
            memcpy(w, seed, n);
            memcpy(w + 36 + 4, &o1, 4);
            memset(w + o1, 'x', 40);
            run(w, n);
        }
        if (r % 7 == 0) { memset(w + 96, 'x', 40); run(w, n); }   /* a region name with no NUL */
    }
    fprintf(stdout, "sky_dcmd_fuzz_test: ok (%u refused)\n", sky_dcmd_refused);
    return 0;
}
