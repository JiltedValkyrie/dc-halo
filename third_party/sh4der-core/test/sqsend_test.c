/* SH4DER-PVR: host test for include/sh4der_sqsend.h
   test/sqsend_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Built on SH4ZAM's software back end (the Makefile's SH4ZAM and SH4ZAM-DCE includes); runs the
   plain C references and packers of shz_dce_sqsend.h, the sh4der_sqsend_* names.

   Verifies:
   1. Packed AoS struct sizes (32 B ground = 1 OC line, 16 B model = 2/OC line, 32 B TA record).
   2. AoS packing from SoA inputs (ground + model) preserves every float and ARGB bit-for-bit.
   3. Bit-identical 32-byte TA vertex records across:
        (a) SoA ground/model strip walk (matching ta_run / direct SQ SoA)
        (b) AoS ground/model strip walk (sh4der_sqsend_ground_aos_ref / _model_aos_ref)
      over a ~11,000-vertex mesh matching demo/psm/sqbench/'s strip geometry.
   4. Edge cases: degenerate strips (cols < 2, count < 3), overflow guard, EOL flag placement.
*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sh4der_sqsend.h"

/* Geometry matching demo/psm/sqbench:
   Ground: 30 strips x 100 cols = 30 * 200 = 6,000 vertices (31 x 100 = 3,100 grid verts)
   Model:  500 strips x 10 verts = 5,000 vertices (2,500 unique model verts)
   Total:  11,000 vertices/frame. */
#define G_ROWS    31u
#define G_COLS    100u
#define G_VERTS   (G_ROWS * G_COLS)
#define G_STRIPS  (G_ROWS - 1u)
#define G_OUT     (G_STRIPS * G_COLS * 2u)

#define M_VERTS   2500u
#define M_STRIPS  500u
#define M_SLEN    10u
#define M_OUT     (M_STRIPS * M_SLEN)

#define TOTAL_OUT (G_OUT + M_OUT)

static float    g_scr[G_VERTS * 3u];
static float    g_uv[G_VERTS * 2u];
static uint32_t g_col[G_VERTS];

static float    m_scr[M_VERTS * 3u];
static uint32_t m_col[M_VERTS];
static uint16_t m_idx[M_STRIPS * M_SLEN];

static sh4der_sqsend_gvtx_t g_aos[G_VERTS];
static sh4der_sqsend_mvtx_t m_aos[M_VERTS];

static sh4der_sqsend_rec_t rec_soa[TOTAL_OUT];
static sh4der_sqsend_rec_t rec_aos[TOTAL_OUT];

static void fail(const char *msg) {
    fprintf(stderr, "FAIL: %s\n", msg);
    exit(1);
}

static void build_scene(void) {
    unsigned r, c, s, i;

    for (r = 0u; r < G_ROWS; r++) {
        for (c = 0u; c < G_COLS; c++) {
            const unsigned idx = r * G_COLS + c;
            g_scr[idx * 3u + 0u] = 20.0f + (float)c * 6.0f;
            g_scr[idx * 3u + 1u] = 200.0f + (float)r * 8.0f;
            g_scr[idx * 3u + 2u] = 0.05f + (float)r * 0.01f;
            g_uv[idx * 2u + 0u]  = (float)c * 0.25f;
            g_uv[idx * 2u + 1u]  = (float)r * 0.25f;
            g_col[idx]           = 0xff000000u | ((r * 7u & 0xffu) << 16) | ((c * 2u & 0xffu) << 8) | 0x40u;
        }
    }
    for (i = 0u; i < M_VERTS; i++) {
        m_scr[i * 3u + 0u] = 80.0f + (float)(i % 64u) * 7.5f;
        m_scr[i * 3u + 1u] = 40.0f + (float)(i / 64u) * 5.0f;
        m_scr[i * 3u + 2u] = 0.20f + (float)(i & 15u) * 0.005f;
        m_col[i]           = 0xff200000u | ((i * 13u) & 0x00ffffu);
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const unsigned base = (s * 5u) % (M_VERTS - M_SLEN);
        for (i = 0u; i < M_SLEN; i++) m_idx[s * M_SLEN + i] = (uint16_t)(base + i);
    }
}

static void emit_soa(sh4der_sqsend_ref_t *ref) {
    unsigned r, c, s, i;

    for (r = 0u; r < G_STRIPS; r++) {
        const unsigned row0 = r * G_COLS;
        const unsigned row1 = (r + 1u) * G_COLS;
        for (c = 0u; c < G_COLS; c++) {
            const unsigned i0 = row0 + c;
            const unsigned i1 = row1 + c;
            const int eol = (c + 1u == G_COLS);
            sh4der_sqsend_ref_emit(ref, SH4DER_SQSEND_CMD_VTX,
                                   g_scr[i0 * 3u], g_scr[i0 * 3u + 1u], g_scr[i0 * 3u + 2u],
                                   g_uv[i0 * 2u], g_uv[i0 * 2u + 1u], g_col[i0]);
            sh4der_sqsend_ref_emit(ref, eol ? SH4DER_SQSEND_CMD_EOL : SH4DER_SQSEND_CMD_VTX,
                                   g_scr[i1 * 3u], g_scr[i1 * 3u + 1u], g_scr[i1 * 3u + 2u],
                                   g_uv[i1 * 2u], g_uv[i1 * 2u + 1u], g_col[i1]);
        }
    }
    for (s = 0u; s < M_STRIPS; s++) {
        const uint16_t *idx = &m_idx[s * M_SLEN];
        for (i = 0u; i < M_SLEN; i++) {
            const unsigned v = idx[i];
            const int eol = (i + 1u == M_SLEN);
            sh4der_sqsend_ref_emit(ref, eol ? SH4DER_SQSEND_CMD_EOL : SH4DER_SQSEND_CMD_VTX,
                                   m_scr[v * 3u], m_scr[v * 3u + 1u], m_scr[v * 3u + 2u],
                                   0.0f, 0.0f, m_col[v]);
        }
    }
}

static void emit_aos(sh4der_sqsend_ref_t *ref) {
    unsigned r, s;

    for (r = 0u; r < G_STRIPS; r++) {
        sh4der_sqsend_ground_aos_ref(ref, &g_aos[r * G_COLS], &g_aos[(r + 1u) * G_COLS], G_COLS);
    }
    for (s = 0u; s < M_STRIPS; s++) {
        sh4der_sqsend_model_aos_ref(ref, m_aos, &m_idx[s * M_SLEN], M_SLEN);
    }
}

int main(void) {
    sh4der_sqsend_ref_t ref_soa, ref_aos, ref_edge;
    sh4der_sqsend_rec_t small_buf[2];
    unsigned i, eol_count = 0u;

    if (sizeof(sh4der_sqsend_gvtx_t) != 32u) fail("gvtx size != 32");
    if (sizeof(sh4der_sqsend_mvtx_t) != 16u) fail("mvtx size != 16");
    if (sizeof(sh4der_sqsend_rec_t)  != 32u) fail("rec size != 32");

    build_scene();
    sh4der_sqsend_pack_ground(g_aos, g_scr, g_uv, g_col, NULL, G_VERTS);
    sh4der_sqsend_pack_model(m_aos, m_scr, m_col, M_VERTS);

    sh4der_sqsend_ref_init(&ref_soa, rec_soa, TOTAL_OUT);
    sh4der_sqsend_ref_init(&ref_aos, rec_aos, TOTAL_OUT);
    emit_soa(&ref_soa);
    emit_aos(&ref_aos);

    if (ref_soa.n != TOTAL_OUT || ref_soa.overflow != 0u) fail("SoA vertex count mismatch");
    if (ref_aos.n != TOTAL_OUT || ref_aos.overflow != 0u) fail("AoS vertex count mismatch");
    if (memcmp(rec_soa, rec_aos, sizeof rec_soa) != 0) fail("AoS output differs from SoA output");

    for (i = 0u; i < TOTAL_OUT; i++) {
        if (rec_aos[i].flags == SH4DER_SQSEND_CMD_EOL) eol_count++;
        else if (rec_aos[i].flags != SH4DER_SQSEND_CMD_VTX) fail("unexpected flags word");
        if (rec_aos[i].oargb != 0u) fail("oargb not zero");
    }
    if (eol_count != G_STRIPS + M_STRIPS) fail("EOL count != strip count");

    /* Edge cases: degenerate strips emit nothing; overflow is counted cleanly. */
    sh4der_sqsend_ref_init(&ref_edge, small_buf, 2u);
    sh4der_sqsend_ground_aos_ref(&ref_edge, g_aos, g_aos + G_COLS, 1u);
    sh4der_sqsend_model_aos_ref(&ref_edge, m_aos, m_idx, 2u);
    if (ref_edge.n != 0u || ref_edge.overflow != 0u) fail("degenerate strips emitted vertices");

    sh4der_sqsend_ground_aos_ref(&ref_edge, g_aos, g_aos + G_COLS, 2u);
    if (ref_edge.n != 2u || ref_edge.overflow != 2u) fail("overflow guard failed");

    printf("sqsend_test: PASS (%u vertices bit-identical, %u strips, 32B/16B AoS)\n",
           TOTAL_OUT, eol_count);
    return 0;
}
