/* SH4DER-PVR: fur test

   test/fur_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the fur routines: the defaults; bad arguments write nothing; shell 0 is the skin (no offset, no droop,
   alpha 255, full brightness); the offset, droop and alpha move monotonically and the last shell stays under layer 1;
   the droop is the cube of the layer; the strand sits along the normal; the grey (ambient floor, cap, facing); the packed
   colour; the root darkening; the hair texture (nibble ranges, cover 0 and 100, the share near the ask, the same bytes
   twice, a different seed differs, a pinned checksum).
*/

#include <math.h>
#include <stdio.h>
#include "../include/sh4der_fur.h"

#define TEX_CHECKSUM 0xa199c504u   /* FNV-1a over the 4,096 texels of seed 1, cover 35: a change to the hash or the nibbles fails until this is changed on purpose */
#define TEX_N        4096u

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR_(a, b, e) (fabsf((a) - (b)) <= (e))

static void defaults(void) {
    sh4der_fur_params_t p;
    sh4der_fur_shell_t s = { 7.0f, 7.0f, 7u, 7u };

    sh4der_fur_init(&p);
    CHECK(sh4der_fur_ok(&p));
    CHECK(p.shells == 16u && p.length == 0.25f && p.sway == 0.05f && p.ambient == 0.3f && p.root == 1.0f);
    sh4der_fur_init(0);

    CHECK(!sh4der_fur_shell(0, &p, 0u));
    CHECK(!sh4der_fur_shell(&s, 0, 0u));
    CHECK(!sh4der_fur_shell(&s, &p, p.shells));
    CHECK(s.puff == 7.0f && s.droop == 7.0f && s.alpha == 7u && s.dark == 7u);   /* a refused call writes nothing */

    p.shells = 0u;                         CHECK(!sh4der_fur_ok(&p));
    p.shells = SH4DER_FUR_SHELLS_MAX + 1u; CHECK(!sh4der_fur_ok(&p));
    p.shells = 16u; p.ambient = 1.5f;      CHECK(!sh4der_fur_ok(&p));
    p.ambient = 0.3f; p.root = -0.1f;      CHECK(!sh4der_fur_ok(&p));
    p.root = 1.0f; p.length = NAN;         CHECK(!sh4der_fur_ok(&p));
    p.length = 0.25f; p.sway = INFINITY;   CHECK(!sh4der_fur_ok(&p));
    p.sway = 0.05f;                        CHECK(sh4der_fur_ok(&p));
}

static void shells(void) {
    sh4der_fur_params_t p;
    sh4der_fur_shell_t s0, prev, s;
    uint32_t i;

    sh4der_fur_init(&p);
    CHECK(sh4der_fur_shell(&s0, &p, 0u));
    CHECK(s0.puff == 0.0f && s0.droop == 0.0f && s0.alpha == 0xFF000000u && s0.dark == SH4DER_FUR_DARK_ONE);

    prev = s0;
    for (i = 1u; i < p.shells; i++) {
        const float layer = (float)i / (float)p.shells;

        CHECK(sh4der_fur_shell(&s, &p, i));
        CHECK(s.puff > prev.puff && s.droop > prev.droop && s.alpha < prev.alpha);
        CHECK(NEAR_(s.puff, p.length * layer, 1e-6f));
        CHECK(NEAR_(s.droop, p.sway * layer * layer * layer, 1e-7f));
        CHECK(s.dark == SH4DER_FUR_DARK_ONE);
        prev = s;
    }
    CHECK(prev.puff < p.length && prev.alpha > 0u);                /* the last shell is under layer 1 and still visible */
    CHECK((prev.alpha >> 24) == 16u);                              /* 1 / 16 of 255, rounded */

    p.root = 0.5f;
    CHECK(sh4der_fur_shell(&s0, &p, 0u) && s0.dark == 128u);       /* the skin at half brightness */
    CHECK(sh4der_fur_shell(&s, &p, 15u) && s.dark > 240u && s.dark <= SH4DER_FUR_DARK_ONE);
    p.root = 0.0f;
    CHECK(sh4der_fur_shell(&s0, &p, 0u) && s0.dark == 0u);

    p.shells = 1u;                                                  /* one shell: the skin alone */
    CHECK(sh4der_fur_shell(&s, &p, 0u) && s.puff == 0.0f);
    p.shells = SH4DER_FUR_SHELLS_MAX;
    CHECK(sh4der_fur_shell(&s, &p, SH4DER_FUR_SHELLS_MAX - 1u) && s.puff < p.length);
}

static void geometry(void) {
    sh4der_fur_params_t p;
    sh4der_fur_shell_t s;
    const shz_vec3_t pos = shz_vec3_init(1.0f, -2.0f, 3.0f), n = shz_vec3_init(0.0f, 0.6f, 0.8f);
    shz_vec3_t v, g;

    sh4der_fur_init(&p);
    CHECK(sh4der_fur_shell(&s, &p, 8u));

    v = sh4der_fur_strand(pos, n, s.puff);
    CHECK(NEAR_(v.x, 1.0f, 1e-6f) && NEAR_(v.y, -2.0f + 0.6f * s.puff, 1e-6f) && NEAR_(v.z, 3.0f + 0.8f * s.puff, 1e-6f));
    v = sh4der_fur_strand(pos, n, 0.0f);
    CHECK(v.x == pos.x && v.y == pos.y && v.z == pos.z);

    g = sh4der_fur_droop(&s, shz_vec3_init(0.0f, -2.0f, 0.5f));
    CHECK(g.x == 0.0f && NEAR_(g.y, -2.0f * s.droop, 1e-7f) && NEAR_(g.z, 0.5f * s.droop, 1e-7f));
}

static void colour(void) {
    sh4der_fur_params_t p;
    sh4der_fur_shell_t s;
    const shz_vec3_t up = shz_vec3_init(0.0f, 1.0f, 0.0f), down = shz_vec3_init(0.0f, -1.0f, 0.0f);
    uint32_t g;

    sh4der_fur_init(&p);
    CHECK(sh4der_fur_grey(up, down, 0.3f) == 76u);                  /* facing away: the ambient floor, 0.3 x 255 truncated */
    CHECK(sh4der_fur_grey(up, up, 0.3f) == 255u);                   /* facing it: capped at 1 */
    CHECK(sh4der_fur_grey(up, up, 0.0f) == 255u);
    CHECK(sh4der_fur_grey(up, down, 0.0f) == 0u);
    g = sh4der_fur_grey(up, shz_vec3_init(0.6f, 0.8f, 0.0f), 0.1f); /* 0.1 + 0.8 */
    CHECK(g >= 228u && g <= 230u);

    CHECK(sh4der_fur_shell(&s, &p, 0u));
    CHECK(sh4der_fur_argb(&s, 255u) == 0xFFFFFFFFu);
    CHECK(sh4der_fur_argb(&s, 0u) == 0xFF000000u);
    CHECK(sh4der_fur_shell(&s, &p, 8u));
    CHECK((sh4der_fur_argb(&s, 100u) >> 24) == (s.alpha >> 24));
    CHECK((sh4der_fur_argb(&s, 100u) & 0xFFFFFFu) == 0x646464u);

    p.root = 0.5f;
    CHECK(sh4der_fur_shell(&s, &p, 0u));
    CHECK((sh4der_fur_argb(&s, 200u) & 0xFFFFFFu) == 0x646464u);    /* half of 200 in every channel */
    CHECK(sh4der_fur_argb_rgb(&s, 255u, 0xFFFFFFu) == (s.alpha | 0x7F7F7Fu));     /* white at full light: the root darkening alone */
    CHECK((sh4der_fur_argb_rgb(&s, 255u, 0xD8832Au) & 0xFFFFFFu) == 0x6B4114u);    /* orange at half: each channel x 0.5 (floor) */
    CHECK(sh4der_fur_argb_rgb(&s, 0u, 0xFFFFFFu) == s.alpha);
    p.root = 1.0f;
    CHECK(sh4der_fur_shell(&s, &p, 0u));
    CHECK(sh4der_fur_argb_rgb(&s, 255u, 0x123456u) == (s.alpha | 0x113355u));        /* full: at most one below (floor of x 255 / 256) */
}

static void texture(void) {
    static uint16_t a[TEX_N], b[TEX_N], c[TEX_N];
    uint32_t i, hairs = 0u, differ = 0u, sum = 2166136261u;

    sh4der_fur_texture(a, TEX_N, 1u, 35u);
    sh4der_fur_texture(b, TEX_N, 1u, 35u);
    sh4der_fur_texture(c, TEX_N, 2u, 35u);
    for (i = 0u; i < TEX_N; i++) {
        const uint32_t al = a[i] >> 12, r = (a[i] >> 8) & 15u, gg = (a[i] >> 4) & 15u, bb = a[i] & 15u;

        CHECK(r >= 10u && r <= 15u && r == gg && gg == bb);
        CHECK(al == 0u || (al >= 8u && al <= 15u));
        CHECK(a[i] == b[i]);
        hairs  += al != 0u;
        differ += a[i] != c[i];
        sum = (sum ^ a[i]) * 16777619u;
    }
    CHECK(hairs > TEX_N * 31u / 100u && hairs < TEX_N * 39u / 100u);   /* near the 35 asked for */
    CHECK(differ > TEX_N / 2u);                                        /* a new seed is a new noise */

    sh4der_fur_texture(b, TEX_N, 1u, 0u);
    for (i = 0u; i < TEX_N; i++) CHECK((b[i] >> 12) == 0u);
    sh4der_fur_texture(b, TEX_N, 1u, 100u);
    for (i = 0u; i < TEX_N; i++) CHECK((b[i] >> 12) >= 8u);

    b[0] = 0x1234u;
    sh4der_fur_texture(b, TEX_N, 1u, 101u);                            /* refused: nothing written */
    CHECK(b[0] == 0x1234u);
    CHECK(sh4der_fur_texel(0u, 1u, 101u) == 0u);
    sh4der_fur_texture(0, TEX_N, 1u, 35u);

    printf("fur texture checksum %08x\n", (unsigned)sum);
    CHECK(sum == TEX_CHECKSUM);
}

int main(void) {
    defaults();
    shells();
    geometry();
    colour();
    texture();
    if (fails) { fprintf(stderr, "%d checks failed\n", fails); return 1; }
    printf("fur_test: ok\n");
    return 0;
}
