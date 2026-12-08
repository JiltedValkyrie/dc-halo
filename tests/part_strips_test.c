/* F-PART-STRIPS-LOCALS: level.c part_strips_fast (extracted into level_slice.h by tests/test_part_strips.py) must send the stream the generic triangle loop of draw_part sends: the same
 * vertices in the same order with the same flags, the same clip_emit calls at the same points, the same verts_left / frame_vertices / frame_triangles afterwards and the strip closed. The
 * reference below is the loop and the mstrip_* helpers as they were before the change (level.c, PERF_NOTES 2026-10-21). Random parts: strips and loose triangles, indices past the vertex count,
 * outcodes with near / guard / plane bits, culled and uncut, a list budget from 3 to 3000 (the budget runs out inside parts). Every record also carries the store queue address its
 * vertex went to: the fast path keeps that address in a register (ksma_sqsend_begin / _end, stubbed below as KOSMOS Maths defines them) and must hand it back to KallistiOS's pvr_dr_addr
 * before each clip_emit and at its end, so the two queues keep alternating across both senders. Usage: part_strips_test [mutate]  mutate drops the EOL flag
 * of the fast path's last vertex: the test must then FAIL (exit 0 only if it does). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "bsp_xform.h"

#define LEVEL_HOT
#define PVR_CMD_VERTEX 0xE0000000u
#define PVR_CMD_VERTEX_EOL 0xF0000000u
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t;

typedef struct { uint32_t kind; uint32_t addr; uint32_t w[8]; } rec_t;   /* kind 0 vertex (flags, argb, oargb, x, y, z, u, v as bits), 1 clip_emit (three xf indices); addr: the queue address after it */
static rec_t *rec; static size_t nrec, caprec;
static int mutate;
static void push(const rec_t *r) { if (nrec == caprec) { caprec = caprec ? caprec * 2 : 4096; rec = realloc(rec, caprec * sizeof(rec_t)); } rec[nrec++] = *r; }
static pvr_vertex_t dr_slot;
static uint32_t pvr_dr_addr = 0xe0000000u;   /* KallistiOS's store queue address: each vertex flips bit 5 (SQ0 / SQ1) */
static pvr_vertex_t *pvr_dr_target(void) { pvr_dr_addr ^= 32u; return &dr_slot; }
static void pvr_dr_commit(pvr_vertex_t *v) {
    rec_t r; memset(&r, 0, sizeof(r)); r.kind = 0; r.addr = pvr_dr_addr;
    uint32_t fl = v->flags;
    r.w[0] = fl; r.w[1] = v->argb; r.w[2] = v->oargb;
    memcpy(&r.w[3], &v->x, 4); memcpy(&r.w[4], &v->y, 4); memcpy(&r.w[5], &v->z, 4); memcpy(&r.w[6], &v->u, 4); memcpy(&r.w[7], &v->v, 4);
    push(&r);
}
/* ksma_sqsend.h's three calls as the fast path uses them: the address in a register between begin and end, each vertex on the other queue */
static uint32_t ksma_sqsend_begin(void) { return pvr_dr_addr; }
static void ksma_sqsend_end(uint32_t sq) { pvr_dr_addr = sq; }
static uint32_t ksma_sqsend_vtx_oargb(uint32_t sq, uint32_t flags, float x, float y, float z, float u, float v, uint32_t argb, uint32_t oargb) {
    rec_t r; memset(&r, 0, sizeof(r)); r.kind = 0;
    sq ^= 32u; r.addr = sq;
    r.w[0] = flags; r.w[1] = argb; r.w[2] = oargb;
    memcpy(&r.w[3], &x, 4); memcpy(&r.w[4], &y, 4); memcpy(&r.w[5], &z, 4); memcpy(&r.w[6], &u, 4); memcpy(&r.w[7], &v, 4);
    push(&r);
    return sq;
}

static float *xf, *xf_scr;
static uint32_t *xf_argb;
static uint8_t *xf_out;
static uint32_t ship_fog_oargb, verts_left, frame_vertices, frame_triangles;
static int mstrip_open;
static uint32_t mstrip_pending;
static const uint32_t ta_mod2 = 0;

static void clip_emit(const float *p0, const float *p1, const float *p2) {
    rec_t r; memset(&r, 0, sizeof(r)); r.kind = 1;
    for (int k = 0; k < 3; k++) (void)pvr_dr_target();   /* emit sends its three vertices through KallistiOS's address */
    r.addr = pvr_dr_addr;
    r.w[0] = (uint32_t)((p0 - xf) / XF_STRIDE); r.w[1] = (uint32_t)((p1 - xf) / XF_STRIDE); r.w[2] = (uint32_t)((p2 - xf) / XF_STRIDE);
    push(&r);
    verts_left = verts_left > 3 ? verts_left - 3 : 0;   /* what an emitted triangle costs the list */
    frame_vertices += 3;
}

#include "level_back.h"    /* back_facing, copied from level.c */
#include "level_slice.h"   /* part_strip_send / part_strips_fast, copied from level.c */

/* ---- the reference: mstrip_* and the generic loop as they were ---- */
static inline void mstrip_send(uint32_t i, uint32_t flags) {
    const float *s = &xf_scr[i * 4], *o = &xf[i * XF_STRIDE];
    pvr_vertex_t *out = pvr_dr_target();
    out->flags = flags;
    out->argb = xf_argb[i];
    out->oargb = ship_fog_oargb;
    out->x = s[0]; out->y = s[1]; out->z = s[2];
    out->u = o[3]; out->v = o[4];
    pvr_dr_commit(out);
}
static inline void mstrip_close(void) { if (mstrip_open) { mstrip_send(mstrip_pending, PVR_CMD_VERTEX_EOL); mstrip_open = 0; } }
static inline void mstrip_put(uint32_t i) {
    if (mstrip_open) mstrip_send(mstrip_pending, PVR_CMD_VERTEX);
    mstrip_pending = i;
    mstrip_open = 1;
    verts_left = verts_left > 1u + ta_mod2 ? verts_left - 1u - ta_mod2 : 0;
    frame_vertices++;
}
static void ref_loop(const uint16_t *idx, uint32_t index_count, uint32_t vertex_count, int cull, uint8_t reject) {
    uint32_t s1 = UINT32_MAX, s2 = UINT32_MAX;
    mstrip_open = 0;
    for (uint32_t i = 0; i + 2 < index_count && verts_left > 6; i += 3) {
        const uint32_t a = idx[i], b = idx[i + 1], cc = idx[i + 2];
        if (a >= vertex_count || b >= vertex_count || cc >= vertex_count) continue;
        if (xf_out[a] & xf_out[b] & xf_out[cc] & reject) continue;
        if (cull && back_facing(&xf[a * XF_STRIDE], &xf[b * XF_STRIDE], &xf[cc * XF_STRIDE])) continue;
        if (!((xf_out[a] | xf_out[b] | xf_out[cc]) & (OUT_NEAR | OUT_GUARD))) {
            uint32_t next = UINT32_MAX;
            if (mstrip_open) {
                if ((a == s1 && b == s2) || (a == s2 && b == s1)) next = cc;
                else if ((b == s1 && cc == s2) || (b == s2 && cc == s1)) next = a;
                else if ((a == s1 && cc == s2) || (a == s2 && cc == s1)) next = b;
            }
            if (next != UINT32_MAX) { mstrip_put(next); s1 = s2; s2 = next; }
            else { mstrip_close(); mstrip_put(a); mstrip_put(b); mstrip_put(cc); s1 = b; s2 = cc; }
            frame_triangles++;
        } else {
            mstrip_close();
            clip_emit(&xf[a * XF_STRIDE], &xf[b * XF_STRIDE], &xf[cc * XF_STRIDE]);
        }
    }
    mstrip_close();
}

static uint32_t rng_state = 1357911u;
static uint32_t urand(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 8; }
static float frand(void) { return (float)(urand() & 0xFFFFFF) * (1.0f / 16777216.0f); }

int main(int argc, char **argv) {
    (void)argv;
    mutate = argc > 1;
    enum { MAXV = 80, MAXI = 600 };
    xf = malloc(MAXV * XF_STRIDE * sizeof(float)); xf_scr = malloc(MAXV * 4 * sizeof(float)); xf_argb = malloc(MAXV * 4); xf_out = malloc(MAXV);
    uint16_t idx[MAXI];
    long parts = 0, bad = 0, sent = 0, tris_seen = 0, budget_cut = 0;
    for (int t = 0; t < 40000; t++) {
        const uint32_t nv = 6 + urand() % (MAXV - 6);
        for (uint32_t i = 0; i < nv; i++) {
            for (int k = 0; k < XF_STRIDE; k++) xf[i * XF_STRIDE + k] = frand() * 20.0f - 10.0f + (k == 2 ? 12.0f : 0.0f);
            for (int k = 0; k < 4; k++) xf_scr[i * 4 + k] = frand() * 640.0f;
            xf_argb[i] = urand() * 2654435761u;
            const uint32_t r = urand() % 20;
            xf_out[i] = r < 12 ? 0 : r < 14 ? OUT_NEAR : r < 15 ? OUT_GUARD : (uint8_t)(1u << (2 + urand() % 4)) | (r > 17 ? (uint8_t)(1u << (2 + urand() % 4)) : 0);
        }
        uint32_t ni = 0;
        const uint32_t want = 3 * (4 + urand() % 160);
        uint32_t s1 = 0, s2 = 1;
        while (ni + 3 <= want && ni + 3 <= MAXI) {
            uint32_t a, b, c;
            if (urand() % 3) { a = s1; b = s2; c = urand() % nv; if (urand() % 2) { a = s2; b = s1; } }   /* continue the last edge, either order */
            else { a = urand() % nv; b = urand() % nv; c = urand() % nv; }
            if (urand() % 4 == 0) { const uint32_t tmp = a; a = b; b = c; c = tmp; }
            if (urand() % 97 == 0) c = nv + urand() % 4;   /* past the vertex count */
            idx[ni++] = (uint16_t)a; idx[ni++] = (uint16_t)b; idx[ni++] = (uint16_t)c;
            s1 = s2; s2 = c % nv;
        }
        const int cull = urand() % 3 != 0;
        const uint8_t reject = urand() % 2 ? 63 : 127;
        const uint32_t budget = urand() % 4 == 0 ? 3 + urand() % 60 : 3 + urand() % 3000;
        const uint32_t fog = urand() % 5 == 0 ? urand() : 0;

        const uint32_t addr0 = 0xe0000000u | (urand() & 32u);
        nrec = 0; ship_fog_oargb = fog; verts_left = budget; frame_vertices = frame_triangles = 0; mstrip_open = 0; pvr_dr_addr = addr0;
        ref_loop(idx, ni, nv, cull, reject);
        const size_t n_ref = nrec; const uint32_t vl_ref = verts_left, fv_ref = frame_vertices, ft_ref = frame_triangles, addr_ref = pvr_dr_addr;
        rec_t *ref = malloc((n_ref + 1) * sizeof(rec_t)); memcpy(ref, rec, n_ref * sizeof(rec_t));
        nrec = 0; ship_fog_oargb = fog; verts_left = budget; frame_vertices = frame_triangles = 0; mstrip_open = 1; pvr_dr_addr = addr0;   /* the caller zeroed it; fast must leave 0 */
        mstrip_open = 0;
        part_strips_fast(idx, ni, nv, cull, reject);
        if (mutate && nrec) rec[nrec - 1].w[0] ^= 0x10000000u;
        int same = nrec == n_ref && verts_left == vl_ref && frame_vertices == fv_ref && frame_triangles == ft_ref && mstrip_open == 0 && pvr_dr_addr == addr_ref && !memcmp(ref, rec, n_ref * sizeof(rec_t));
        if (!same) bad++;
        free(ref);
        parts++; sent += (long)n_ref; tris_seen += ft_ref; budget_cut += vl_ref <= 6;
    }
    printf("parts %ld records %ld triangles %ld budget_stops %ld bad %ld\n", parts, sent, tris_seen, budget_cut, bad);
    if (mutate) return bad ? 0 : 1;
    if (bad) return 1;
    if (parts < 1000 || sent < 100000 || budget_cut < 500) { printf("FAIL: vacuous run\n"); return 1; }
    return 0;
}
