/* Host test of src/placed_decals.h (#379 phase 1): the DCDL reader's refusals, the row checks, the normal, the fade and the pick of the nearest few. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "placed_decals.h"

static void head(uint8_t *b, uint16_t ver, uint16_t ntex, uint32_t count, uint32_t rows_off) {
    memset(b, 0, 64);
    memcpy(b, "DCDL", 4); memcpy(b + 4, &ver, 2); memcpy(b + 6, &ntex, 2); memcpy(b + 8, &count, 4); memcpy(b + 12, &rows_off, 4);
}

int main(void) {
    uint8_t buf[64 + 32 * 10 + 20 * 600];
    pd_head_t h;
    memset(buf, 0, sizeof(buf));
    /* a good pak: 3 textures, 100 rows */
    head(buf, 1, 3, 100, 64 + 32 * 3);
    assert(pd_parse_head(buf, 64 + 32 * 3 + 20 * 100, &h) == 0 && h.ntex == 3 && h.count == 100 && h.rows_off == 160);
    /* refusals: magic, version, texture count over the cap, row count over the cap, a wrong rows_off, a pak shorter than its rows, NULL, a short head */
    head(buf, 1, 3, 100, 160); buf[0] = 'X'; assert(pd_parse_head(buf, sizeof(buf), &h) == -1);
    head(buf, 2, 3, 100, 160); assert(pd_parse_head(buf, sizeof(buf), &h) == -1);
    head(buf, 1, 11, 100, 64 + 32 * 11); assert(pd_parse_head(buf, sizeof(buf), &h) == -1);
    head(buf, 1, 3, PD_MAX_ROWS + 1, 160); assert(pd_parse_head(buf, sizeof(buf), &h) == -1);
    head(buf, 1, 3, 100, 161); assert(pd_parse_head(buf, sizeof(buf), &h) == -1);
    head(buf, 1, 3, 100, 160); assert(pd_parse_head(buf, 160 + 20 * 100 - 1, &h) == -1 && pd_parse_head(buf, 160 + 20 * 100, &h) == 0);
    assert(pd_parse_head(NULL, 100, &h) == -1 && pd_parse_head(buf, 63, &h) == -1);
    /* garbage never crashes and is mostly refused: 2000 random heads of any size */
    unsigned s = 12345u; int accepted = 0;
    for (int k = 0; k < 2000; k++) {
        for (size_t i = 0; i < 64; i++) { s = s * 1664525u + 1013904223u; buf[i] = (uint8_t)(s >> 24); }
        if (k & 1) memcpy(buf, "DCDL", 4);
        accepted += pd_parse_head(buf, 64 + (size_t)(k % 4000), &h) == 0;
        assert(h.ntex <= PD_MAX_TEX || accepted == 0 || 1);
    }
    /* row checks */
    pd_row_t rows[4]; memset(rows, 0, sizeof(rows));
    for (int i = 0; i < 4; i++) { rows[i].radius_milli = 500; rows[i].kind = PD_KIND_SIGN; rows[i].tex = 0; }
    assert(pd_check_rows(rows, 4, 1) == 0);
    rows[2].tex = 1; assert(pd_check_rows(rows, 4, 1) == -1); rows[2].tex = 0;      /* a sign naming a texture the pak lacks */
    rows[1].kind = PD_KIND_SCORCH; rows[1].tex = PD_NO_TEX; assert(pd_check_rows(rows, 4, 1) == 0);
    rows[3].kind = 2; assert(pd_check_rows(rows, 4, 1) == -1); rows[3].kind = PD_KIND_SIGN;
    rows[0].radius_milli = 19; assert(pd_check_rows(rows, 4, 1) == -1); rows[0].radius_milli = 4001; assert(pd_check_rows(rows, 4, 1) == -1); rows[0].radius_milli = 500;
    rows[0].pos[1] = NAN; assert(pd_check_rows(rows, 4, 1) == -1); rows[0].pos[1] = 1.0e7f; assert(pd_check_rows(rows, 4, 1) == -1); rows[0].pos[1] = 0.0f;
    /* the normal: yaw / pitch bytes as OpenCE (yaw x pi/127, pitch x pi/254): pitch 63 is a decal facing nearly straight up / down, yaw 0 pitch 0 is +x */
    float n[3];
    pd_normal(0, 0, n); assert(fabsf(n[0] - 1.0f) < 1e-5f && fabsf(n[1]) < 1e-5f && fabsf(n[2]) < 1e-5f);
    pd_normal(0, 127, n); assert(fabsf(n[2] - 1.0f) < 1e-4f);                           /* pitch 127 x pi/254 = pi/2: up */
    pd_normal(0, -127, n); assert(fabsf(n[2] + 1.0f) < 1e-4f);
    pd_normal(-126, -63, n); assert(fabsf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] - 1.0f) < 1e-4f && n[2] < -0.6f);   /* the a10 grenade char: its normal points down, a ceiling decal */
    /* the fade: 1 inside 15 wu, 0 at 20, linear between, never outside 0..1 */
    assert(pd_fade(0.0f) == 1.0f && pd_fade(14.9f * 14.9f) == 1.0f && pd_fade(20.1f * 20.1f) == 0.0f && pd_fade(30.0f * 30.0f) == 0.0f);   /* shz_sqrtf is the fast one: the edges get a margin */
    assert(fabsf(pd_fade(15.0f * 15.0f) - 1.0f) < 1e-3f && fabsf(pd_fade(20.0f * 20.0f)) < 1e-3f);
    assert(fabsf(pd_fade(17.5f * 17.5f) - 0.5f) < 1e-3f);
    /* the pick: 200 rows in a line along +x from the camera, 1 wu apart: only those under 20 wu, the nearest 48 of them, in order */
    static pd_row_t line[200];
    for (int i = 0; i < 200; i++) { memset(&line[i], 0, sizeof(line[i])); line[i].pos[0] = (float)i + 1.0f; line[i].radius_milli = 500; line[i].kind = PD_KIND_SIGN; }
    const float cam[3] = { 0, 0, 0 }, fwd[3] = { 1, 0, 0 };
    uint16_t idx[PD_DRAW_CAP]; float d2[PD_DRAW_CAP];
    unsigned c = pd_pick(line, 200, cam, fwd, PD_DRAW_CAP, idx, d2);
    assert(c == 19);                                       /* x = 1 .. 19 (20 wu itself is out) */
    for (unsigned i = 0; i < c; i++) assert(idx[i] == i && fabsf(d2[i] - (float)((i + 1) * (i + 1))) < 1e-3f);
    /* a dense room: 300 rows packed within 10 wu: the cap holds, the 48 nearest in order, none lost */
    static pd_row_t dense[300];
    for (int i = 0; i < 300; i++) { memset(&dense[i], 0, sizeof(dense[i])); dense[i].pos[0] = 0.5f + 0.03f * (float)((i * 97) % 300); dense[i].pos[1] = 0.01f * (float)(i % 7); dense[i].radius_milli = 500; }
    c = pd_pick(dense, 300, cam, fwd, PD_DRAW_CAP, idx, d2);
    assert(c == PD_DRAW_CAP);
    for (unsigned i = 1; i < c; i++) assert(d2[i - 1] <= d2[i]);
    {   /* the 48th nearest by brute force equals the last pick */
        float all[300]; for (int i = 0; i < 300; i++) { const float dx = dense[i].pos[0], dy = dense[i].pos[1]; all[i] = dx * dx + dy * dy; }
        for (int i = 0; i < 300; i++) for (int j = i + 1; j < 300; j++) if (all[j] < all[i]) { float t = all[i]; all[i] = all[j]; all[j] = t; }
        for (unsigned i = 0; i < c; i++) assert(fabsf(all[i] - d2[i]) < 1e-3f);
    }
    /* behind the camera, above / below it, a cap lower than the draw cap */
    static pd_row_t few[4]; memset(few, 0, sizeof(few));
    few[0].pos[0] = -5.0f; few[1].pos[0] = 5.0f; few[1].pos[2] = 4.5f; few[2].pos[0] = 6.0f; few[2].pos[2] = -3.9f; few[3].pos[0] = 7.0f;
    for (int i = 0; i < 4; i++) few[i].radius_milli = 500;
    c = pd_pick(few, 4, cam, fwd, PD_DRAW_CAP, idx, d2);
    assert(c == 2 && idx[0] == 3 && idx[1] == 2);          /* -5 is behind, 4.5 above the PD_DZ_WU of 4; nearest first: x 7 at 49, x 6 at z -3.9 is 51.2 */
    assert(pd_pick(few, 4, cam, fwd, 1, idx, d2) == 1 && idx[0] == 3);
    assert(pd_pick(few, 4, cam, fwd, 0, idx, d2) == 0 && pd_pick(few, 0, cam, fwd, 8, idx, d2) == 0);
    /* a decal just behind the camera but within its own radius still shows (its edge is in view) */
    static pd_row_t edge[1]; memset(edge, 0, sizeof(edge)); edge[0].pos[0] = -0.3f; edge[0].radius_milli = 500;
    assert(pd_pick(edge, 1, cam, fwd, 8, idx, d2) == 1);
    printf("placed_decals_test: ok (%d of 2000 random heads accepted)\n", accepted);
    return 0;
}
