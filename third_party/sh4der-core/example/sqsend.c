/* SH4DER-PVR: the store-queue sender, quick start (runs on a host, no console).
   example/sqsend.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Packs a small ground strip and a small model strip, then builds the same 32-byte records the sender gives the
   graphics chip, with the sender's plain C reference, and checks the command words: every vertex of a strip is
   PVR_CMD_VERTEX (0xe0000000) and only the strip's last is EOL (0xf0000000). On a host it builds on SH4ZAM's
   software back end, which has the references and not the senders. On a Dreamcast you call the real sender
   instead of the reference (the block under _arch_dreamcast; not compiled here). */

#include <stdio.h>
#include "sh4der_sqsend.h"

#define COLS 3u                          /* a ground strip: two rows of 3 vertices send 6 */
#define MODEL_VERTS 4u                   /* a model strip: 4 vertices, 4 indices */

/* the packed arrays: 32-byte aligned, so each vertex starts a cache line (a textured vertex is 32 bytes, an untextured 16) */
static sh4der_sqsend_gvtx_t ground[2u * COLS] __attribute__((aligned(32)));
static sh4der_sqsend_mvtx_t model[MODEL_VERTS] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t recs[16];     /* the records the chip would receive (32 bytes each, aligned by their type) */

int main(void) {
    /* screen space: x, y in pixels, and 1 / w (bigger is nearer) as the third number of each vertex */
    float scr_g[2u * COLS * 3u], uv_g[2u * COLS * 2u], scr_m[MODEL_VERTS * 3u];
    uint32_t argb_g[2u * COLS], argb_m[MODEL_VERTS];
    const uint16_t idx[MODEL_VERTS] = { 0, 1, 2, 3 };
    sh4der_sqsend_ref_t ref;
    unsigned i, bad = 0;

    for (i = 0; i < 2u * COLS; i++) {
        scr_g[3u * i] = 100.0f + 20.0f * (float)(i % COLS); scr_g[3u * i + 1u] = i < COLS ? 100.0f : 120.0f; scr_g[3u * i + 2u] = 0.5f;
        uv_g[2u * i] = (float)(i % COLS); uv_g[2u * i + 1u] = i < COLS ? 0.0f : 1.0f;
        argb_g[i] = 0xffffffffu;
    }
    for (i = 0; i < MODEL_VERTS; i++) {
        scr_m[3u * i] = 300.0f + 10.0f * (float)i; scr_m[3u * i + 1u] = 200.0f + 10.0f * (float)(i & 1u); scr_m[3u * i + 2u] = 0.25f;
        argb_m[i] = 0xff808080u;
    }

    /* 1. Pack once, when the vertices change (the screen's x, y, 1 / w with the texture and colour words). */
    sh4der_sqsend_pack_ground(ground, scr_g, uv_g, argb_g, NULL, 2u * COLS);
    sh4der_sqsend_pack_model(model, scr_m, argb_m, MODEL_VERTS);

    /* 2. Send. On a Dreamcast, inside pvr_list_begin() .. pvr_list_end() of a direct list, after the polygon header:
#ifdef _arch_dreamcast
         uint32_t sq = sh4der_sqsend_begin();
         sq = sh4der_sqsend_ground_aos(sq, ground, ground + COLS, COLS);
         sq = sh4der_sqsend_model_aos(sq, model, idx, MODEL_VERTS);
         sh4der_sqsend_end(sq);            before any pvr_prim, pvr_dr_target or pvr_list_end
       Here, the same words into a buffer: */
    sh4der_sqsend_ref_init(&ref, recs, 16);
    sh4der_sqsend_ground_aos_ref(&ref, ground, ground + COLS, COLS);
    sh4der_sqsend_model_aos_ref(&ref, model, idx, MODEL_VERTS);

    /* 3. The commands: 2 x COLS records for the ground strip, MODEL_VERTS for the model strip; each strip ends once. */
    for (i = 0; i < ref.n; i++) {
        const int last = i == 2u * COLS - 1u || i == 2u * COLS + MODEL_VERTS - 1u;

        if (recs[i].flags != (last ? SH4DER_SQSEND_CMD_EOL : SH4DER_SQSEND_CMD_VTX)) bad++;
    }
    printf("records %u (expect %u), overflow %u, wrong command words %u\n", (unsigned)ref.n, 2u * COLS + MODEL_VERTS, (unsigned)ref.overflow, bad);
    return (ref.n == 2u * COLS + MODEL_VERTS && !ref.overflow && !bad) ? 0 : 1;
}
