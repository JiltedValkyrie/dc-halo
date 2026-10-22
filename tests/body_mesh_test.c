/* src/body_mesh.c on the host (tests/test_body_mesh.py runs it).
 *   body_mesh_test                                                     synthetic meshes: loading, refusals, permutations, rays
 *   body_mesh_test rays <bodymesh.bin> <body> <matrices> <rays> <shield_down> [reps]
 *       matrices: f32 node count, then 12 f32 per render node (anim_mat_t layout); rays: f32 count, then origin, dir, t_max (7 f32) each.
 *       Prints the struck material per ray (-1 none); with reps, then "ns_per_ray N" over reps passes of every ray. */
#include "body_mesh.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

/* One body: one region of two permutations (the shield swap when `swap`), render permutations 0 -> 0, 1 -> 1. Piece 0 (perm 0): a square in
 * the x = 1 plane, material 3; piece 1 (perm 1): a smaller square at x = 2, material 2. Vertex step 1/8192. */
static uint32_t synthetic(uint8_t *out, int swap) {
    memset(out, 0, 512);
    memcpy(out, "DCBK", 4); put16(out + 4, 1); put16(out + 6, 1); put32(out + 8, 12);
    uint8_t *b = out + 12;
    put32(b, 77); put32(b + 4, 88);
    float step = 1.0f / 8192.0f; memcpy(b + 8, &step, 4);
    put16(b + 12, 2); b[14] = 1;
    uint8_t *rg = b + 16;
    rg[0] = 0; rg[1] = 2; rg[2] = swap ? BODY_MESH_SHIELD_SWAP : 0; rg[4] = 0; rg[5] = 1;
    uint8_t *pc = rg + 12;   /* 20 B pieces: ..., bounding sphere centre (int16 x3) and radius (u16), in vertex steps */
    pc[0] = 0; pc[1] = 0; pc[2] = 0; put16(pc + 4, 0); put16(pc + 6, 4); put16(pc + 8, 0); put16(pc + 10, 2);
    put16(pc + 12, 8192); put16(pc + 14, 0); put16(pc + 16, 0); put16(pc + 18, 11800);   /* (1, 0, 0), r 1.44 */
    pc += 20;
    pc[0] = 0; pc[1] = 0; pc[2] = 1; put16(pc + 4, 4); put16(pc + 6, 4); put16(pc + 8, 2); put16(pc + 10, 2);
    put16(pc + 12, 16384); put16(pc + 14, 0); put16(pc + 16, 0); put16(pc + 18, 2950);   /* (2, 0, 0), r 0.36 */
    int16_t *v = (int16_t *)(void *)(pc + 20);
    const float sq[2][4][3] = { { { 1, -1, -1 }, { 1, 1, -1 }, { 1, 1, 1 }, { 1, -1, 1 } },
                                { { 2, -0.25f, -0.25f }, { 2, 0.25f, -0.25f }, { 2, 0.25f, 0.25f }, { 2, -0.25f, 0.25f } } };
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < 4; i++)
            for (int k = 0; k < 3; k++) *v++ = (int16_t)(sq[s][i][k] * 8192.0f);
    uint8_t *t = (uint8_t *)v;
    const uint8_t tris[4][4] = { { 0, 1, 2, 3 }, { 0, 2, 3, 3 }, { 0, 1, 2, 2 }, { 0, 2, 3, 2 } };
    memcpy(t, tris, sizeof(tris));
    return (uint32_t)(t + sizeof(tris) - out);
}

static float node_scale = 1.0f;
static int identity_node(void *user, unsigned node, float m[12]) {
    (void)user;
    if (node) return 0;
    memset(m, 0, 12 * sizeof(float));
    m[0] = m[4] = m[8] = node_scale;
    return 1;
}

static void synthetic_tests(void) {
    static uint8_t buf[512] __attribute__((aligned(4)));
    uint32_t size = synthetic(buf, 1);
    body_mesh_set_t set;
    CHECK(body_mesh_load(&set, buf, size) == 0, "a valid file loads");
    body_mesh_t b;
    CHECK(body_mesh_body(&set, 0, &b) && b.coll_tag == 77 && b.model_tag == 88 && b.piece_count == 2 && b.triangle_count == 4, "its body");
    CHECK(!body_mesh_body(&set, 1, &b), "no body 1");
    body_mesh_body(&set, 0, &b);
    uint8_t perm[BODY_MESH_MAX_REGIONS];
    const float o[3] = { 0, 0, 0 }, d[3] = { 1, 0, 0 }, back[3] = { -1, 0, 0 }, zero[3] = { 0, 0, 0 };
    float t = 0;
    body_mesh_choose_permutations(&b, NULL, 0, perm);
    CHECK(perm[0] == 0, "shield up: permutation 0");
    CHECK(body_mesh_ray(&b, perm, identity_node, NULL, o, d, 10.0f, &t) == 3 && t > 0.999f && t < 1.001f, "the perm 0 square, material 3 at t 1 (%g)", t);
    CHECK(body_mesh_ray(&b, perm, identity_node, NULL, o, d, 0.5f, &t) == -1, "beyond t_max: no hit");
    CHECK(body_mesh_ray(&b, perm, identity_node, NULL, o, back, 10.0f, &t) == -1, "behind the origin: no hit");
    CHECK(body_mesh_ray(&b, perm, identity_node, NULL, o, zero, 10.0f, &t) == -1, "a zero length ray: no hit, no NaN");
    /* J0 regression (named so a future change cannot lose it): the shield-swap region goes to its second permutation while the shield is down */
    body_mesh_choose_permutations(&b, NULL, 1, perm);
    CHECK(perm[0] == 1, "J0: shield down -> the ~shield_off permutation");
    CHECK(body_mesh_ray(&b, perm, identity_node, NULL, o, d, 10.0f, &t) == 2 && t > 1.999f && t < 2.001f, "J0: the big shield no longer blocks (%g)", t);
    const uint8_t shown1[1] = { 1 };
    body_mesh_choose_permutations(&b, shown1, 0, perm);
    CHECK(perm[0] == 1, "the drawn render permutation picks its collision twin");
    node_scale = 2.0f;   /* a uniformly scaled node: the square stands at x = 2, t keeps world units */
    body_mesh_choose_permutations(&b, NULL, 0, perm);
    CHECK(body_mesh_ray(&b, perm, identity_node, NULL, o, d, 10.0f, &t) == 3 && t > 1.999f && t < 2.001f, "scaled node (%g)", t);
    node_scale = 1.0f;
    /* the render side of the swap (level.c shield_swap_prepare): the region's render region and the render permutation of collision permutation 1 */
    uint8_t sr[BODY_MESH_MAX_REGIONS], sp[BODY_MESH_MAX_REGIONS];
    CHECK(body_mesh_shield_swaps(&set, 0, 88, sr, sp, BODY_MESH_MAX_REGIONS) == 1 && sr[0] == 0 && sp[0] == 1, "swap: render region 0 -> permutation 1");
    CHECK(body_mesh_shield_swaps(&set, -1, 88, sr, sp, BODY_MESH_MAX_REGIONS) == 1 && sp[0] == 1, "a body found by its render model (a corpse)");
    CHECK(body_mesh_shield_swaps(&set, 0, 89, sr, sp, BODY_MESH_MAX_REGIONS) == 0, "another model: no swap");
    CHECK(body_mesh_shield_swaps(&set, -1, 89, sr, sp, BODY_MESH_MAX_REGIONS) == 0, "no body of that model: no swap");
    CHECK(body_mesh_shield_swaps(&set, 1, 88, sr, sp, BODY_MESH_MAX_REGIONS) == 0, "no body 1: no swap");
    CHECK(body_mesh_shield_swaps(&set, 0, 88, sr, sp, 0) == 0, "max 0 writes nothing");
    CHECK(body_mesh_shield_swaps(NULL, 0, 88, sr, sp, BODY_MESH_MAX_REGIONS) == 0, "no set");
    buf[12 + 16 + 5] = BODY_MESH_NONE;
    CHECK(body_mesh_shield_swaps(&set, 0, 88, sr, sp, BODY_MESH_MAX_REGIONS) == 0, "permutation 1 has no render twin: no swap");
    buf[12 + 16 + 5] = 1;
    size = synthetic(buf, 0);
    body_mesh_load(&set, buf, size);
    body_mesh_body(&set, 0, &b);
    body_mesh_choose_permutations(&b, NULL, 1, perm);
    CHECK(perm[0] == 0, "no swap flag: the shield state changes nothing");
    CHECK(body_mesh_shield_swaps(&set, 0, 88, sr, sp, BODY_MESH_MAX_REGIONS) == 0, "no swap flag: nothing to swap on screen");
    /* refusals */
    CHECK(body_mesh_load(&set, buf, size - 1) == -1, "truncated");
    buf[0] = 'X'; CHECK(body_mesh_load(&set, buf, size) == -1, "bad magic"); buf[0] = 'D';
    uint8_t *tri = buf + size - 16;
    tri[1] = 9; CHECK(body_mesh_load(&set, buf, size) == -1, "a triangle corner outside its piece"); tri[1] = 1;
    buf[12 + 16 + 12 + 2] = 5; CHECK(body_mesh_load(&set, buf, size) == -1, "a piece permutation past its region's"); buf[12 + 16 + 12 + 2] = 0;
    put32(buf + 8, 13); CHECK(body_mesh_load(&set, buf, size) == -1, "an unaligned body"); put32(buf + 8, 12);
    CHECK(body_mesh_load(&set, buf, size) == 0, "restored");
}

typedef struct { unsigned count; const float *m; } mats_t;
static int file_node(void *user, unsigned node, float m[12]) {
    const mats_t *s = user;
    if (node >= s->count) return 0;
    memcpy(m, s->m + node * 12u, 12 * sizeof(float));
    return 1;
}

static float *read_floats(const char *path, long *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    float *p = malloc((size_t)size);
    if (p && fread(p, 1, (size_t)size, f) != (size_t)size) { free(p); p = NULL; }
    fclose(f);
    *n = size / 4;
    return p;
}

static int rays_mode(int argc, char **argv) {
    long n = 0, nm = 0, nr = 0;
    uint8_t *mesh = (uint8_t *)read_floats(argv[2], &n);
    float *mats = read_floats(argv[4], &nm), *rays = read_floats(argv[5], &nr);
    body_mesh_set_t set;
    body_mesh_t b;
    if (!mesh || !mats || !rays || body_mesh_load(&set, mesh, (uint32_t)(n * 4)) || !body_mesh_body(&set, (unsigned)atoi(argv[3]), &b)) {
        puts("FAIL load");
        return 1;
    }
    mats_t ms = { (unsigned)mats[0], mats + 1 };
    uint8_t perm[BODY_MESH_MAX_REGIONS];
    uint8_t shown[BODY_MESH_MAX_REGIONS];
    memset(shown, 0, sizeof(shown));
    body_mesh_choose_permutations(&b, shown, atoi(argv[6]), perm);
    unsigned count = (unsigned)rays[0];
    for (unsigned i = 0; i < count; i++) {
        const float *r = rays + 1 + i * 7u;
        printf("%d\n", body_mesh_ray(&b, perm, file_node, &ms, r, r + 3, r[6], NULL));
    }
    if (argc > 7) {
        int reps = atoi(argv[7]), sink = 0;
        clock_t c0 = clock();
        for (int k = 0; k < reps; k++)
            for (unsigned i = 0; i < count; i++) { const float *r = rays + 1 + i * 7u; sink += body_mesh_ray(&b, perm, file_node, &ms, r, r + 3, r[6], NULL); }
        double ns = (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / ((double)reps * count);
        printf("ns_per_ray %.0f %d\n", ns, sink & 1);
    }
    return 0;
}

/* swaps <bodymesh.bin> <body or -1> <model tag>: "swaps N" then "region perm" per pair (body_mesh_shield_swaps). */
static int swaps_mode(char **argv) {
    long n = 0;
    uint8_t *mesh = (uint8_t *)read_floats(argv[2], &n);
    body_mesh_set_t set;
    if (!mesh || body_mesh_load(&set, mesh, (uint32_t)(n * 4))) { puts("FAIL load"); return 1; }
    uint8_t r[BODY_MESH_MAX_REGIONS], p[BODY_MESH_MAX_REGIONS];
    unsigned count = body_mesh_shield_swaps(&set, atoi(argv[3]), (uint32_t)strtoul(argv[4], NULL, 0), r, p, BODY_MESH_MAX_REGIONS);
    printf("swaps %u\n", count);
    for (unsigned i = 0; i < count; i++) printf("%u %u\n", r[i], p[i]);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 6 && !strcmp(argv[1], "rays")) return rays_mode(argc, argv);
    if (argc > 4 && !strcmp(argv[1], "swaps")) return swaps_mode(argv);
    synthetic_tests();
    printf(failures ? "FAILED %d\n" : "body_mesh ok\n", failures);
    return failures != 0;
}
