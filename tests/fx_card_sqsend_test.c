/* F-FX-CARD-SQSEND: level.c fx_quad_send / card_quad_send (and world_header, the header half of prim_world), extracted into fx_card_slice.h by tests/test_fx_card_sqsend.py, must send
 * the TA what draw_fx's and emit_card's pvr_prim code sent before: the same 32-byte transfers in the same order (the header, then four vertices), and the same ta_mod2. The reference
 * below is that code as it was (level.c prim_world and the two vertex loops). Random quads, headers and fog / gallery / shadow state. The new path keeps the store queue address in
 * a register (ksma_sqsend_begin / _end, stubbed below as KOSMOS Maths defines them): every transfer must take the other queue, starting from KallistiOS's pvr_dr_addr, and the
 * address must be handed back at the end. Exit 0 and "bad 0" when every transfer matches. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#define PVR_CMD_VERTEX 0xE0000000u
#define PVR_CMD_VERTEX_EOL 0xF0000000u
#define PVR_BLEND_ONE 1u
#define PVR_BLEND_DESTCOLOR 4u
#define PVR_FOG_VERTEX 1u
#define PVR_TA_CMD_MODIFIERMODE (1u << 6)
#define PVR_TA_CMD_TXRENABLE (1u << 3)
typedef struct { uint32_t cmd, mode1, mode2, mode3, mode2_1, mode3_1, d3, d4; } pvr_poly_hdr_t;   /* KallistiOS's eight words, the fields level.c names */
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t;

typedef struct { uint32_t addr, w[8]; } xfer_t;   /* one 32-byte transfer to the TA; addr: the store queue it went through (0 for pvr_prim) */
#define CAP 64
static xfer_t got[CAP], want[CAP];
static unsigned ngot, nwant;
static uint32_t pvr_dr_addr = 0xe0000000u;

static uint8_t ta_mod2;
static int into_got;   /* 1 while the new prim_world runs: its pvr_prim goes to got[] */
static void pvr_prim(const void *data, size_t size) {   /* level.c level_prim: a header (cmd not 111b) ends a two-volume run; then KallistiOS's sq_fast_cpy to the TA, not through pvr_dr_addr */
    if ((*(const uint32_t *)data >> 29) != 7u) ta_mod2 = 0;
    xfer_t *x = into_got ? got : want;
    unsigned *n = into_got ? &ngot : &nwant;
    for (size_t o = 0; o < size; o += 32) { x[*n].addr = 0; memcpy(x[*n].w, (const char *)data + o, 32); (*n)++; }
}
static uint32_t ksma_sqsend_begin(void) { return pvr_dr_addr; }
static void ksma_sqsend_end(uint32_t sq) { pvr_dr_addr = sq; }
static uint32_t put(uint32_t sq, const uint32_t w[8]) { sq ^= 32u; got[ngot].addr = sq; memcpy(got[ngot].w, w, 32); ngot++; return sq; }
static uint32_t ksma_sqsend_hdr(uint32_t sq, const pvr_poly_hdr_t *hdr) { uint32_t w[8]; memcpy(w, hdr, 32); return put(sq, w); }
static uint32_t ksma_sqsend_vtx_oargb(uint32_t sq, uint32_t flags, float x, float y, float iw, float u, float v, uint32_t argb, uint32_t oargb) {
    pvr_vertex_t o = { flags, x, y, iw, u, v, argb, oargb };
    uint32_t w[8]; memcpy(w, &o, 32); return put(sq, w);
}
static uint32_t ksma_sqsend_vtx(uint32_t sq, uint32_t flags, float x, float y, float iw, float u, float v, uint32_t argb) { return ksma_sqsend_vtx_oargb(sq, flags, x, y, iw, u, v, argb, 0u); }

static float scr_mid, focal, xsq, rscale_x, rscale;
static uint32_t ship_fog_oargb, prim_mod_cmd;
static int fog_on, ship_vfog;
static uint8_t gallery_bias, gallery_ss, tf_point, shadow_tint;

#include "fx_card_slice.h"   /* world_header, prim_world, fx_quad_send, card_quad_send, copied from level.c */

/* ---- the reference: prim_world and the two loops as they were ---- */
static void ref_prim_world(const pvr_poly_hdr_t *h) {
    const int fog = fog_on && ((h->mode2 >> 26) & 7u) != PVR_BLEND_ONE && ((h->mode2 >> 29) & 7u) != PVR_BLEND_DESTCOLOR;
    if (fog || prim_mod_cmd || gallery_bias) {
        pvr_poly_hdr_t f = *h;
        if (gallery_bias) f.mode2 = (f.mode2 & ~(0xFu << 8)) | ((uint32_t)(gallery_bias & 0xFu) << 8) | ((uint32_t)gallery_ss << 12);
        if (tf_point) f.mode2 &= ~(3u << 13);
        if (fog) f.mode2 &= ~(3u << 22);
        if (fog && ship_vfog) {
            f.mode2 |= (uint32_t)PVR_FOG_VERTEX << 22;
            f.cmd |= 1u << 2;
        }
        f.cmd |= prim_mod_cmd;
        const int two = prim_mod_cmd && shadow_tint;
        if (two) {
            f.cmd |= PVR_TA_CMD_MODIFIERMODE;
            f.mode2_1 = f.mode2;
            f.mode3_1 = f.mode3;
        }
        pvr_prim(&f, sizeof(f));
        ta_mod2 = (uint8_t)(two ? ((f.cmd & PVR_TA_CMD_TXRENABLE) ? 1 : 2) : 0);
    } else
        pvr_prim((void *)h, sizeof(*h));
}
static void ref_fx(const pvr_poly_hdr_t *hdr, float vx, float vy, float co, float si, float inv, const float uv[4], uint32_t argb) {
    pvr_prim(hdr, sizeof(*hdr));
    for (int k = 0; k < 4; k++) {
        float cx = (k & 1) ? 1.0f : -1.0f, cy = (k & 2) ? -1.0f : 1.0f;
        pvr_vertex_t v;
        v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.oargb = 0;
        v.argb = argb;
        v.x = scr_mid + (vx + cx * co - cy * si) * inv * focal * xsq * rscale_x;
        v.y = 240.0f * rscale - (vy + cx * si + cy * co) * inv * focal * rscale;
        v.z = inv;
        v.u = (k & 1) ? uv[2] : uv[0];
        v.v = (k & 2) ? uv[3] : uv[1];
        pvr_prim(&v, sizeof(v));
    }
}
static void ref_card(const pvr_poly_hdr_t *hdr, const float q[4][3], const float uv[4], uint32_t argb) {
    ref_prim_world(hdr);
    for (int i = 0; i < 4; i++) {
        float inv = shz_invf_fsrra(q[i][2]);
        pvr_vertex_t v;
        v.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.oargb = ship_fog_oargb;
        v.argb = argb;
        v.x = scr_mid + q[i][0] * inv * focal * xsq * rscale_x;
        v.y = 240.0f * rscale - q[i][1] * inv * focal * rscale;
        v.z = inv;
        v.u = (i & 1) ? uv[2] : uv[0];
        v.v = (i & 2) ? uv[3] : uv[1];
        pvr_prim(&v, sizeof(v));
    }
}

static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static float rf(float lo, float hi) { return lo + (hi - lo) * (float)(rnd() & 0xffffffu) / 16777216.0f; }

int main(void) {
    unsigned bad = 0, xfers = 0;
    for (int it = 0; it < 20000; it++) {
        scr_mid = rf(300.0f, 680.0f); focal = rf(200.0f, 600.0f); xsq = rf(0.75f, 1.0f); rscale = (rnd() & 1) ? 1.0f : 0.5f; rscale_x = rscale * ((rnd() & 1) ? 2.0f : 1.0f);
        fog_on = rnd() & 1; ship_vfog = rnd() & 1; prim_mod_cmd = (rnd() & 3) == 0 ? (1u << 7) : 0u; gallery_bias = (rnd() & 3) == 0 ? (uint8_t)(rnd() & 31u) : 0;
        gallery_ss = (uint8_t)(rnd() & 1u); tf_point = (uint8_t)(rnd() & 1u); shadow_tint = (uint8_t)(rnd() & 1u); ship_fog_oargb = (rnd() & 1) ? rnd() : 0u;
        pvr_poly_hdr_t hdr;
        uint32_t *hw = (uint32_t *)&hdr;
        for (int k = 0; k < 8; k++) hw[k] = rnd();
        hdr.cmd = (hdr.cmd & 0x1fffffffu) | 0x80000000u;   /* a polygon header's command (PVR_CMD_POLYHDR): never 111b, the vertex command */
        if ((rnd() & 3) == 0) hdr.mode2 = (hdr.mode2 & ~(7u << 26)) | (PVR_BLEND_ONE << 26);   /* additive: never fogged */
        float uv[4] = { rf(0, 1), rf(0, 1), rf(0, 1), rf(0, 1) };
        uint32_t argb = rnd();
        const int card = it % 3;   /* 0 a particle, 1 a card, 2 prim_world alone */
        nwant = ngot = 0;
        uint8_t mod_want, mod_got;
        const uint32_t dr0 = pvr_dr_addr;
        if (!card) {
            float vx = rf(-50, 50), vy = rf(-50, 50), co = rf(-2, 2), si = rf(-2, 2), inv = rf(0.001f, 10.0f);
            ta_mod2 = 7; ref_fx(&hdr, vx, vy, co, si, inv, uv, argb); mod_want = ta_mod2;
            ta_mod2 = 7; fx_quad_send(&hdr, vx, vy, co, si, inv, uv, argb); mod_got = ta_mod2;
        } else if (card == 2) {
            ta_mod2 = 7; ref_prim_world(&hdr); mod_want = ta_mod2;
            ta_mod2 = 7; into_got = 1; prim_world(&hdr); into_got = 0; mod_got = ta_mod2;
        } else {
            float q[4][3];
            for (int i = 0; i < 4; i++) { q[i][0] = rf(-500, 500); q[i][1] = rf(-500, 500); q[i][2] = rf(0.05f, 2000.0f); }
            ta_mod2 = 7; ref_card(&hdr, (const float (*)[3])q, uv, argb); mod_want = ta_mod2;
            ta_mod2 = 7; card_quad_send(&hdr, (const float (*)[3])q, uv, argb); mod_got = ta_mod2;
        }
        const unsigned n = card == 2 ? 1u : 5u;
        int b = ngot != n || nwant != n || mod_want != mod_got;
        uint32_t a = dr0;
        for (unsigned k = 0; !b && k < n; k++) {
            if (card != 2) a ^= 32u;   /* prim_world sends through KallistiOS's pvr_prim, not the ping-pong */
            b |= memcmp(got[k].w, want[k].w, 32) != 0 || got[k].addr != (card == 2 ? 0u : a);   /* the same words; each transfer on the other queue */
        }
        b |= pvr_dr_addr != a;   /* the address handed back to KallistiOS */
        xfers += ngot;
        if (b && bad++ < 5) printf("mismatch at %d (%s)\n", it, card == 1 ? "card" : card == 2 ? "prim_world" : "particle");
    }
    printf("cases 20000 transfers %u bad %u\n", xfers, bad);
    /* The sequence level.c's 64-byte vertex senders read ta_mod2 after: a WORLD SERIES receiver header (two-volume, ta_mod2 1 or 2), then a plain particle or
     * card header on the translucent list. Old and new must leave the same ta_mod2 after each step, and the receiver step must really be two-volume. */
    unsigned seq_bad = 0, seq_two = 0;
    for (int it = 0; it < 4000; it++) {
        pvr_poly_hdr_t world, quad;
        uint32_t *ww = (uint32_t *)&world, *qw = (uint32_t *)&quad;
        for (int k = 0; k < 8; k++) { ww[k] = rnd(); qw[k] = rnd(); }
        world.cmd = (world.cmd & 0x1fffffffu) | 0x80000000u;
        quad.cmd = (quad.cmd & 0x1fffffffu) | 0x80000000u;
        float uv[4] = { rf(0, 1), rf(0, 1), rf(0, 1), rf(0, 1) }, q[4][3];
        for (int i = 0; i < 4; i++) { q[i][0] = rf(-500, 500); q[i][1] = rf(-500, 500); q[i][2] = rf(0.05f, 2000.0f); }
        const uint32_t argb = rnd();
        const float vx = rf(-50, 50), vy = rf(-50, 50), co = rf(-2, 2), si = rf(-2, 2), inv = rf(0.001f, 10.0f);
        fog_on = rnd() & 1; ship_vfog = rnd() & 1; gallery_bias = 0;
        uint8_t m[2][2];
        nwant = ngot = 0;
        for (int side = 0; side < 2; side++) {
            prim_mod_cmd = 1u << 7; shadow_tint = 1; ta_mod2 = 0;
            if (side) { into_got = 1; prim_world(&world); into_got = 0; } else ref_prim_world(&world);
            m[side][0] = ta_mod2;
            prim_mod_cmd = 0;   /* the translucent list */
            if (it & 1) { if (side) card_quad_send(&quad, (const float (*)[3])q, uv, argb); else ref_card(&quad, (const float (*)[3])q, uv, argb); }
            else { if (side) fx_quad_send(&quad, vx, vy, co, si, inv, uv, argb); else ref_fx(&quad, vx, vy, co, si, inv, uv, argb); }
            m[side][1] = ta_mod2;
        }
        seq_two += m[0][0] != 0;
        int b = m[0][0] != m[1][0] || m[0][1] != m[1][1] || m[0][0] == 0 || ngot != 6 || nwant != 6;
        for (unsigned k = 0; !b && k < 6; k++) b |= memcmp(got[k].w, want[k].w, 32) != 0;
        if (b && seq_bad++ < 5) printf("sequence mismatch at %d: mod %u,%u / %u,%u\n", it, m[0][0], m[0][1], m[1][0], m[1][1]);
    }
    printf("sequences 4000 two-volume %u bad %u\n", seq_two, seq_bad);
    return bad != 0 || seq_bad != 0;
}
