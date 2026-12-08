/* skin_chunk (src/level.c) against the inline two-node blend it replaced, on the host (SH4ZAM's software back end).
 *
 * The game's 24-byte model vertex (x y z floats, normal, uv, then node 0, node 1 and the uint16 weight at bytes 20..23) is read by KOSMOS Maths'
 * ksma_skin_blend2 with stride 24 and the skin word at byte 20, 32 vertices at a time as skin_chunk calls it, with bones built from the node
 * matrices as build_ctx builds draw_ctx.row. The old loop is copied here as level.c had it. Random models of 1 to 64 nodes, node indices up to
 * 255 (past the model's nodes too), weights across the whole range and both sides of the 0.999 cut, parts of 1 to 200 vertices (chunk tails).
 * A vertex on one node (weight >= 0.999 or the same node twice, after the index rules) must give the same bits; a blended one must stay within
 * the rounding of the two images. Prints one summary line; exit 1 on any failure. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_skin.h>

#if !KSMA_SH4
shz_xmtrx__t *shz_xmtrx_state_(void) { static shz_xmtrx__t state; return &state; }   /* SH4ZAM's software XMTRX (its library, which defines it, is not linked) */
#endif

#ifndef REC_STRIDE   /* the vertex record's size and the skin word's byte in it: tests/test_skin_chunk.py passes level.c's own */
#define REC_STRIDE 24
#endif
#ifndef WORD_AT
#define WORD_AT 20
#endif

#define MAX_NODES 64
#define SKIN_CHUNK 32u
static shz_mat3x4_t node[MAX_NODES];
static shz_vec4_t row[MAX_NODES][3];
static uint8_t rec[200 * REC_STRIDE] __attribute__((aligned(4)));
static float got[SKIN_CHUNK * 3];
static shz_vec3_t before[200];   /* the old loop's positions of the whole part, made first: ksma_skin_blend2 leaves its own matrix in XMTRX */

static uint32_t rng = 2463534242u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static float rf(float a, float b) { return a + (b - a) * (float)(rnd() & 0xFFFFFF) * (1.0f / 16777215.0f); }

/* The old loop's position (src/level.c part_vertices and draw_part before skin_chunk). */
static shz_vec3_t old_position(const uint8_t *vb, unsigned nodes, unsigned *loaded) {
    const float *vs = (const float *)vb;
    unsigned n0 = vb[WORD_AT], n1 = vb[WORD_AT + 1];
    float w = *(const uint16_t *)(vb + WORD_AT + 2) * (1.0f / 32767.0f);
    if (n0 >= nodes) n0 = 0;
    if (n1 >= nodes) n1 = n0;
    if (n0 != *loaded) { shz_xmtrx_load_3x4(&node[n0]); *loaded = n0; }
    shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(vs[0], vs[1], vs[2]));
    if (w < 0.999f && n1 != n0) {
        shz_vec4_t v4 = shz_vec4_init(vs[0], vs[1], vs[2], 1.0f);
        shz_vec3_t q = shz_vec3_init(shz_vec4_dot(row[n1][0], v4), shz_vec4_dot(row[n1][1], v4), shz_vec4_dot(row[n1][2], v4));
        p = shz_vec3_add(shz_vec3_scale(p, w), shz_vec3_scale(q, 1.0f - w));
    }
    return p;
}

int main(void) {
    unsigned long one = 0, blended = 0, bits_bad = 0, bound_bad = 0, past = 0, cut = 0;
    for (int model = 0; model < 400; model++) {
        const unsigned nodes = 1u + rnd() % MAX_NODES;
        for (unsigned n = 0; n < nodes; n++) {   /* any 3 x 4, as a posed, scaled, placed node can be */
            float *e = node[n].elem;
            for (int k = 0; k < 9; k++) e[k] = rf(-1.5f, 1.5f);
            e[9] = rf(-40.0f, 40.0f); e[10] = rf(-40.0f, 40.0f); e[11] = rf(-40.0f, 40.0f);
            row[n][0] = shz_vec4_init(e[0], e[3], e[6], e[9]);   /* build_ctx's rows */
            row[n][1] = shz_vec4_init(e[1], e[4], e[7], e[10]);
            row[n][2] = shz_vec4_init(e[2], e[5], e[8], e[11]);
        }
        const uint32_t count = 1u + rnd() % 200u;
        unsigned run = rnd() % nodes;
        for (uint32_t i = 0; i < count; i++) {
            uint8_t *v = rec + i * REC_STRIDE;
            const float p[3] = { rf(-3.0f, 3.0f), rf(-3.0f, 3.0f), rf(-3.0f, 3.0f) };
            memcpy(v, p, 12);
            for (int k = 12; k < REC_STRIDE; k++) v[k] = (uint8_t)rnd();
            if (rnd() % 8 == 0) run = rnd() % 256;   /* runs by node 0, as convert_models.py stores them; sometimes past the model's nodes */
            v[WORD_AT] = (uint8_t)run;
            const uint32_t kind = rnd() % 6;
            v[WORD_AT + 1] = kind == 0 ? v[WORD_AT] : (uint8_t)(kind == 1 ? rnd() % 256 : rnd() % nodes);
            const uint16_t q = kind == 2 ? 32767 : kind == 3 ? (uint16_t)(32730 + rnd() % 10) : (uint16_t)(rnd() % 32768);
            memcpy(v + WORD_AT + 2, &q, 2);
        }
        unsigned loaded = 0xFFFF;
        for (uint32_t i = 0; i < count; i++) before[i] = old_position(rec + i * REC_STRIDE, nodes, &loaded);
        for (uint32_t i = 0; i < count; i++) {
            if (!(i & (SKIN_CHUNK - 1)))
                ksma_skin_blend2(got, 12, rec + i * REC_STRIDE, REC_STRIDE, WORD_AT, (const ksma_skin_bone_t *)row, nodes, count - i < SKIN_CHUNK ? count - i : SKIN_CHUNK);
            const float *g = &got[(i & (SKIN_CHUNK - 1)) * 3];
            const uint8_t *vb = rec + i * REC_STRIDE;
            const shz_vec3_t o = before[i];
            unsigned n0 = vb[WORD_AT], n1 = vb[WORD_AT + 1];
            uint16_t q;
            memcpy(&q, vb + WORD_AT + 2, 2);
            if (n0 >= nodes) { n0 = 0; past++; }
            if (n1 >= nodes) n1 = n0;
            if (q >= 32730 && q < 32740 && n1 != n0) cut++;
            const float want[3] = { o.x, o.y, o.z };
            if (q >= KSMA_SKIN_SOLO || n1 == n0) {
                one++;
                if (memcmp(g, want, 12)) bits_bad++;
            } else {
                blended++;
                const float *v = (const float *)vb;
                for (int r = 0; r < 3; r++) {   /* both images' four products and their sum, the rounding scale of either form */
                    const float *a = (const float *)&row[n0][r], *b = (const float *)&row[n1][r];
                    float scale = fabsf(want[r]) + fabsf(a[3]) + fabsf(b[3]);
                    for (int k = 0; k < 3; k++) scale += fabsf(a[k] * v[k]) + fabsf(b[k] * v[k]);
                    if (!(fabsf(g[r] - want[r]) <= scale * 0x1p-19f)) bound_bad++;
                }
            }
        }
    }
    printf("one-node %lu (bits differ %lu) blended %lu (past the bound %lu) node 0 past the model %lu near the cut %lu\n", one, bits_bad, blended, bound_bad, past, cut);
    return bits_bad || bound_bad || !one || !blended || !past || !cut;
}
