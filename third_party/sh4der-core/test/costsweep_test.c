/* SH4DER-PVR: the cost sweep test (sh4der_costsweep.h)

   test/costsweep_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the sweep on made-up figures: the reference runs first; every frame of the run is stepped once, in
   settings, moves, then the two passes; a lead frame is not counted; the frame figures come from pass T only and leave
   out a skipped frame; the effect's own part is its render plus the screen less the reference's screen at the same
   frame (the reference's own part is its render alone), when the rest of the screen changes frame by frame; the
   costliest move, the band against 5 .. 10 ms and the largest setting within the budget; the refusals; and the pages:
   no line over 64 characters, one page break, every setting's row and the verdict.
*/

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_costsweep.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static char lines[200][160];
static unsigned nlines, breaks, longest;

static void say(const char *fmt, ...) {
    va_list ap;
    size_t n;

    va_start(ap, fmt);
    vsnprintf(lines[nlines % 200u], sizeof lines[0], fmt, ap);
    va_end(ap);
    n = strlen(lines[nlines % 200u]);
    if (n > longest) longest = (unsigned)n;
    nlines++;
}

static void brk(void) { breaks++; }

static int said(const char *s) {
    unsigned i;

    for (i = 0; i < nlines && i < 200u; i++) if (strstr(lines[i], s)) return 1;
    return 0;
}

int main(void) {
    static const sh4der_costsweep_set_t set[3] = { { "D10", 10.0f, 0u, 1 }, { "OFF", 0.0f, 0u, 0 }, { "D20", 20.0f, 0u, 1 } };
    /* the made-up console: the screen's time is the rest of the picture (a slope over the move's frames) plus the layer's
       cost of the setting on that move, in set[]'s order; the map's render is 1.5 ms in every setting */
    static const uint32_t layer_by_set[3][2] = { { 2000u, 3000u }, { 0u, 0u }, { 7000u, 6500u } };
    sh4der_campath_move_t mv[2];
    static sh4der_costsweep_t c;
    sh4der_costsweep_view_t v;
    unsigned stepped = 0u, order_seen[3] = { 0u, 0u, 0u }, nseen = 0u, last_set = 99u, s, m, frame_t[3][2], bad_lead = 0u;
    const char *head[2] = { "route A, the shadow only", "made-up figures" };

    mv[0].kind = SH4DER_CAMPATH_LINE; mv[0].x0 = 0.0f; mv[0].z0 = 0.0f; mv[0].yaw0 = 0.0f; mv[0].len = 1.0f; mv[0].speed = 0.25f; mv[0].side = 1; mv[0].lead = 2u;
    mv[1].kind = SH4DER_CAMPATH_SPIN; mv[1].x0 = 0.0f; mv[1].z0 = 0.0f; mv[1].yaw0 = 0.0f; mv[1].len = 1.5707963f; mv[1].speed = 0.5f; mv[1].side = 1; mv[1].lead = 2u;
    CHECK(sh4der_campath_body(&mv[0]) == 9u && sh4der_campath_body(&mv[1]) == 5u);

    CHECK(sh4der_costsweep_init(&c, set, 3u, 1u, mv, 2u));
    CHECK(c.order[0] == 1u && c.order[1] == 0u && c.order[2] == 2u);
    CHECK(sh4der_costsweep_total(&c) == 2u * (11u + 7u) * 3u);
    memset(frame_t, 0, sizeof frame_t);
    while (sh4der_costsweep_step(&c, &v)) {
        sh4der_costsweep_frame_t fr;
        const unsigned i = c.f >= mv[v.move].lead ? c.f - mv[v.move].lead : 0u;
        const uint32_t lay = layer_by_set[v.set][v.move];

        if (v.set != last_set) { order_seen[nseen++ % 3u] = v.set; last_set = v.set; }
        if (c.f < mv[v.move].lead && v.counted) bad_lead++;
        memset(&fr, 0, sizeof fr);
        fr.verts = lay / 10u;                        /* 0, 200 .. 700 vertices */
        fr.ta_events = (v.set == 2u && v.move == 1u && i == 3u) ? 2u : 0u;
        if (!v.wait) {
            fr.frame_us = 16000u + lay / 4u + 10u * i;
            fr.skip = v.counted && i == 1u;          /* one frame a pass T waits for a texture of its own */
            if (v.counted && !fr.skip) frame_t[v.set][v.move]++;
        } else {
            fr.pvr_a_us = 1500u;
            fr.pvr_b_us = 9000u + 40u * i + 700u * v.move + lay;
        }
        sh4der_costsweep_record(&c, &fr);
        stepped++;
    }
    CHECK(c.done && stepped == sh4der_costsweep_total(&c) && c.frames == stepped);
    CHECK(nseen == 3u && order_seen[0] == 1u && order_seen[1] == 0u && order_seen[2] == 2u);
    CHECK(bad_lead == 0u);
    CHECK(!sh4der_costsweep_step(&c, &v));
    for (s = 0; s < 3u; s++)
        for (m = 0; m < 2u; m++) {
            const sh4der_costsweep_stat_t *t = &c.st[s][m];
            const unsigned body = sh4der_campath_body(&mv[m]);
            const int32_t lay = (int32_t)layer_by_set[s][m];

            CHECK(t->frame.n == body - 1u && t->skipped == 1u && t->frame.n == frame_t[s][m]);
            CHECK(t->part.n == body && t->a.n == body && t->verts.n == body);
            CHECK(t->part.worst == 1500 + lay && t->part.sum == (int64_t)body * (1500 + lay));   /* the slope is taken off frame by frame */
            CHECK(sh4der_costsweep_mean_u(&t->verts) == (unsigned)lay / 10u);
            CHECK(t->frame.worst == 16000 + lay / 4 + 10 * (int32_t)(body - 1u));
        }
    CHECK(c.st[2][1].ta == 4u && c.st[0][0].ta == 0u);   /* both passes */
    CHECK(sh4der_costsweep_costliest(&c, 0u, 0) == 1u && sh4der_costsweep_costliest(&c, 2u, 0) == 0u);
    CHECK(sh4der_costsweep_band(&c, 0u, 0, SH4DER_COSTSWEEP_LO_US, SH4DER_COSTSWEEP_HI_US) == -1);   /* D10: 4.5 ms */
    CHECK(sh4der_costsweep_band(&c, 2u, 0, SH4DER_COSTSWEEP_LO_US, SH4DER_COSTSWEEP_HI_US) == 0);    /* D20: 8.5 ms */
    CHECK(sh4der_costsweep_band(&c, 2u, 1, 5000u, 8000u) == 1);
    CHECK(sh4der_costsweep_largest_within(&c, 0, SH4DER_COSTSWEEP_HI_US) == 2);
    CHECK(sh4der_costsweep_largest_within(&c, 0, 6000u) == 0);
    CHECK(sh4der_costsweep_largest_within(&c, 0, 1000u) == -1);

    sh4der_costsweep_report(&c, "SHADOW FADE (test)", head, 2u, SH4DER_COSTSWEEP_LO_US, SH4DER_COSTSWEEP_HI_US, say, brk);
    CHECK(longest <= 64u && breaks == 1u && nlines < 44u);
    CHECK(said("SHADOW FADE (test)") && said("made-up figures") && said("less OFF's screen"));
    CHECK(said("OFF  16.") && said("D10  16.") && said("D20  17."));
    CHECK(said("in 5..10 ms (mean): D20") && said("largest within 10 ms on the costliest move (mean): D20"));
    if (fails) { unsigned i; for (i = 0; i < nlines && i < 200u; i++) fprintf(stderr, "| %s\n", lines[i]); }

    {                                                /* the refusals */
        sh4der_campath_move_t big = mv[0];

        big.len = 300.0f; big.speed = 0.1f;          /* 6,001 counted frames */
        CHECK(!sh4der_costsweep_init(&c, set, 3u, 1u, &big, 1u) && c.done && !sh4der_costsweep_step(&c, &v));
        CHECK(!sh4der_costsweep_init(&c, set, 3u, 3u, mv, 2u));
        CHECK(!sh4der_costsweep_init(&c, set, 0u, 0u, mv, 2u));
        CHECK(!sh4der_costsweep_init(&c, set, 3u, 0u, mv, 0u));
        big = mv[1]; big.speed = 0.0f;
        CHECK(!sh4der_costsweep_init(&c, set, 3u, 0u, &big, 1u));
        nlines = 0u;
        sh4der_costsweep_report(&c, "X", NULL, 0u, 5000u, 10000u, say, NULL);
        CHECK(nlines == 1u && said("refused"));
    }
    printf("costsweep_test: %u frames stepped, %u B a run's state\n", stepped, (unsigned)sizeof c);
    printf(fails ? "costsweep_test: %d FAILED\n" : "costsweep_test: ok\n", fails);
    return fails != 0;
}
