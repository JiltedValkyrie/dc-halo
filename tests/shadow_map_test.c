/* SH4DOW MAP (src/shadow_map.h) on the host: the projection, the basis, the triangle fill and the coverage texture, the slots and their ramp, the weight band. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "shadow_map.h"

static unsigned covered(const shmap_bits_t *b, int grid) {
    unsigned n = 0;
    for (int j = 0; j < grid; j++) for (int i = 0; i < grid; i++) n += (unsigned)((b->row[j] >> i) & 1u);
    return n;
}

static void test_project_and_basis(void) {
    const float n[3] = { 0, 0, 1 }, q[3] = { 0, 0, 0 }, down[3] = { 0, 0, -1 }, lean[3] = { 0.7071f, 0, -0.7071f }, p[3] = { 1, 2, 3 };
    float o[3];
    assert(shmap_project(p, down, q, n, o) && fabsf(o[0] - 1) < 1e-5f && fabsf(o[1] - 2) < 1e-5f && fabsf(o[2]) < 1e-5f);
    assert(shmap_project(p, lean, q, n, o) && fabsf(o[0] - 4) < 1e-3f && fabsf(o[2]) < 1e-4f);   /* a 45 degree light carries the point as far as it is high */
    const float flat[3] = { 1, 0, 0 };
    assert(!shmap_project(p, flat, q, n, o));
    float u[3], v[3];
    const float ref[3] = { 1, 0, 0.3f };
    assert(shmap_basis(n, ref, u, v) && fabsf(u[0] - 1) < 1e-5f && fabsf(u[2]) < 1e-5f && fabsf(v[1] - 1) < 1e-5f);
    assert(!shmap_basis(n, n, u, v));
}

static void test_tri_fill(void) {
    shmap_bits_t b;
    shmap_clear(&b);
    const float a[2] = { 0, 0 }, c[2] = { 64, 0 }, d[2] = { 0, 64 };
    shmap_tri(&b, 64, a, c, d);
    const unsigned n = covered(&b, 64);
    assert(n > 2000 && n < 2100);   /* half of 64 x 64 = 2048 sample centres (the diagonal splits them) */
    shmap_clear(&b);
    const float p0[2] = { 10, 10 }, p1[2] = { 20, 10 }, p2[2] = { 10, 20 }, q2[2] = { 20, 20 };
    shmap_tri(&b, 64, p0, p1, p2);
    shmap_tri(&b, 64, p1, q2, p2);   /* the two halves of a 10 x 10 square: every centre once, no gap on the shared edge */
    assert(covered(&b, 64) == 100);
    shmap_clear(&b);
    const float o0[2] = { -30, -30 }, o1[2] = { 90, -30 }, o2[2] = { 30, 100 };
    shmap_tri(&b, 64, o0, o1, o2);   /* off the grid on every side: clipped, never written outside */
    for (int j = 0; j < 64; j++) assert(b.row[j] != 0);
    shmap_clear(&b);
    const float e0[2] = { 5, 5 }, e1[2] = { 5, 5 }, e2[2] = { 5, 5 };
    shmap_tri(&b, 64, e0, e1, e2);
    assert(covered(&b, 64) == 0);
}

static void test_texture(void) {
    shmap_bits_t b;
    shmap_clear(&b);
    const float a[2] = { 16, 16 }, c[2] = { 48, 16 }, d[2] = { 16, 48 }, e[2] = { 48, 48 };
    shmap_tri(&b, 64, a, c, d);
    shmap_tri(&b, 64, c, e, d);   /* a square of 32 x 32 samples = 8 x 8 texels, full */
    uint16_t tex[SHMAP_SIDE * SHMAP_SIDE];
    const unsigned total = shmap_texture(&b, &SHMAP_CFG_CHAR, 1.0f, tex);
    assert(total == 32 * 32);
    assert(tex[8 * SHMAP_SIDE + 8] == 0xFFFF);   /* inside: full white */
    assert(tex[0] == 0 && tex[SHMAP_SIDE - 1] == 0 && tex[(SHMAP_SIDE - 1) * SHMAP_SIDE] == 0);
    shmap_texture(&b, &SHMAP_CFG_CHAR, 0.75f, tex);   /* MASK_ALPHA_SCALE: a texel's value is its coverage x the scale */
    assert(tex[8 * SHMAP_SIDE + 8] == (uint16_t)((23u << 11) | (47u << 5) | 23u));   /* 0.75 x 31 = 23.25, x 63 = 47.25 */
    for (int j = 0; j < 64; j++) b.row[j] = ~0ull;   /* a full grid: the ring is still 0 (clamped UV never smears a lit edge) */
    shmap_texture(&b, &SHMAP_CFG_CHAR, 1.0f, tex);
    for (int i = 0; i < SHMAP_SIDE; i++)
        assert(tex[i] == 0 && tex[(SHMAP_SIDE - 1) * SHMAP_SIDE + i] == 0 && tex[i * SHMAP_SIDE] == 0 && tex[i * SHMAP_SIDE + SHMAP_SIDE - 1] == 0);
    assert(tex[5 * SHMAP_SIDE + 5] == 0xFFFF);
}

static void test_vehicle_cfg(void) {
    const shmap_cfg_t cfg = { SHMAP_VEH_SIDE, SHMAP_VEH_SUB, 6.0f };
    const float pts[4][3] = { { -2, -1, 5 }, { 2, -1, 5 }, { 2, 1, 5 }, { -2, 1, 5 } };   /* a 4 x 2 hull, 5 above the floor */
    const uint16_t tris[6] = { 0, 1, 2, 0, 2, 3 };
    const float q[3] = { 0, 0, 0 }, n[3] = { 0, 0, 1 }, d[3] = { 0, 0, -1 }, ref[3] = { 1, 0, 0 };
    shmap_quad_t quad;
    shmap_bits_t bits;
    assert(shmap_build(pts, 4, tris, 2, 3, q, n, d, ref, &cfg, &quad, &bits));
    assert(fabsf(quad.c[0]) < 1e-4f && fabsf(quad.c[2]) < 1e-4f && fabsf(quad.u[0] - 3.0f) < 1e-4f);   /* pinned straight under, centred on the footprint */
    uint16_t tex[SHMAP_VEH_SIDE * SHMAP_VEH_SIDE];
    const unsigned total = shmap_texture(&bits, &cfg, 1.0f, tex);
    const float expect = (4.0f / 6.0f) * (2.0f / 6.0f) * 64.0f * 64.0f;   /* the footprint's share of the 64 x 64 samples */
    assert(fabsf((float)total - expect) < 0.03f * expect);
    assert(tex[16 * SHMAP_VEH_SIDE + 16] == 0xFFFF && tex[2 * SHMAP_VEH_SIDE + 16] == 0);
}

static void test_build_character(void) {
    const float pts[3][3] = { { 0, 0, 0 }, { 0.3f, 0, 0 }, { 0, 0.3f, 0.6f } };
    const uint16_t tris[3] = { 0, 1, 2 };
    const float q[3] = { 0, 0, 0 }, n[3] = { 0, 0, 1 }, ref[3] = { 1, 0, 0 };
    const float down[3] = { 0, 0, -1 }, lean[3] = { 0.7071f, 0, -0.7071f }, along[3] = { 1, 0, 0 };
    shmap_quad_t a, b;
    shmap_bits_t ba, bb;
    assert(shmap_build(pts, 3, tris, 1, 3, q, n, down, ref, &SHMAP_CFG_CHAR, &a, &ba));
    assert(shmap_build(pts, 3, tris, 1, 3, q, n, lean, ref, &SHMAP_CFG_CHAR, &b, &bb));
    assert(covered(&ba, 64) > 0 && covered(&bb, 64) > 0 && b.c[0] > a.c[0] + 0.1f);   /* the light leans the patch away from the feet */
    assert(!shmap_build(pts, 3, tris, 1, 3, q, n, along, ref, &SHMAP_CFG_CHAR, &a, &ba));
    const uint16_t bad[3] = { 0, 1, 9 };
    assert(shmap_build(pts, 3, bad, 1, 3, q, n, down, ref, &SHMAP_CFG_CHAR, &a, &ba) && covered(&ba, 64) == 0);   /* a bad index is skipped, never read */
}

static void test_slots(void) {
    shmap_state_t s;
    memset(&s, 0, sizeof(s));
    const uint16_t cand[6] = { 10, 11, 12, 13, 14, 15 };
    const float d2[6] = { 1, 4, 9, 16, 25, 36 };
    shmap_update(&s, cand, d2, 6, 0.0f);
    int used = 0;
    for (int k = 0; k < SHMAP_SLOTS; k++) used += s.slot[k].used;
    assert(used == SHMAP_TARGET && shmap_slot_of(&s, 14) < 0 && shmap_slot_of(&s, 13) >= 0);   /* the 4 nearest take a slot */
    for (int f = 0; f < 3; f++) shmap_update(&s, cand, d2, 6, 0.1f);
    assert(s.slot[shmap_slot_of(&s, 10)].ramp == 1.0f);   /* 0.25 s up */
    const uint16_t cand2[6] = { 14, 10, 11, 12, 13, 15 };
    const float d22[6] = { 0.25f, 1, 4, 9, 10, 25 };   /* a new nearest: 13 is the fifth (10 <= 9 x 1.32): it holds its slot, so the four held are full and 14 waits */
    shmap_update(&s, cand2, d22, 6, 0.1f);
    assert(shmap_slot_of(&s, 14) < 0 && shmap_slot_of(&s, 13) >= 0 && s.slot[shmap_slot_of(&s, 13)].target == 1);
    const float d24[6] = { 0.25f, 1, 4, 9, 16, 25 };   /* 13 now past the hold edge (16 > 11.9): it ramps out, 14 takes a free slot at once */
    shmap_update(&s, cand2, d24, 6, 0.1f);
    assert(s.slot[shmap_slot_of(&s, 13)].target == 0 && s.slot[shmap_slot_of(&s, 13)].ramp < 1.0f && shmap_slot_of(&s, 14) >= 0);
    for (int f = 0; f < 4; f++) shmap_update(&s, cand2, d24, 6, 0.1f);
    assert(shmap_slot_of(&s, 13) < 0);   /* freed at 0, no pop: it left through the ramp */
    const uint16_t cand3[1] = { 14 };   /* the rest leave: each ramps out, then frees its slot */
    const float d23[1] = { 0.25f };
    shmap_update(&s, cand3, d23, 1, 0.1f);
    const int k10 = shmap_slot_of(&s, 10);
    assert(k10 >= 0 && s.slot[k10].ramp < 1.0f && s.slot[k10].target == 0);
    for (int f = 0; f < 4; f++) shmap_update(&s, cand3, d23, 1, 0.1f);
    assert(shmap_slot_of(&s, 10) < 0 && shmap_slot_of(&s, 14) >= 0);
}

static void test_weight(void) {
    shmap_state_t s;
    memset(&s, 0, sizeof(s));
    s.slot[2] = (shmap_slot_t){ .placement = 7, .used = 1, .target = 1, .ramp = 0.5f, .init = 1, .band = 0.5f };
    assert(fabsf(shmap_weight(&s, 2) - 0.25f) < 1e-5f && shmap_weight(&s, -1) == 0.0f);
}

/* #486 A2: the hand-off between the mask and the foot cones: full mask to the hold band's far edge, cones past it, a time swap over SHMAP_RAMP, no flicker on the line, a cut snaps. */
static void test_hand_off(void) {
    shmap_slot_t sl = { .placement = 1, .used = 1, .target = 1, .ramp = 1.0f };
    shmap_hand_update(&sl, 9.0f, 1.0f, 0, 0.016f);   /* the first call: the near side, the mask owns it at once */
    assert(!sl.far && sl.band == 1.0f);
    for (float d = 9.0f; d <= 10.5f; d += 0.1f) { shmap_hand_update(&sl, d, 1.0f, 0, 0.016f); assert(sl.band == 1.0f); }   /* no fade through the old 8 - 10 wu band */
    shmap_hand_update(&sl, 10.6f, 1.0f, 0, 0.0625f);   /* past the line: the swap starts, a quarter of the ramp */
    assert(sl.far && fabsf(sl.band - 0.75f) < 1e-5f);
    for (int i = 0; i < 4; i++) shmap_hand_update(&sl, 10.6f, 1.0f, 0, 0.0625f);
    assert(sl.band == 0.0f);   /* cones only, after SHMAP_RAMP */
    shmap_hand_update(&sl, 10.0f, 1.0f, 0, 0.1f);   /* on the line, inside the hold band: stays with the cones */
    shmap_hand_update(&sl, 9.6f, 1.0f, 0, 0.1f);
    assert(sl.far && sl.band == 0.0f);
    shmap_hand_update(&sl, 9.4f, 1.0f, 0, 0.0625f);   /* back inside 9.5: the mask again, over the ramp */
    assert(!sl.far && fabsf(sl.band - 0.25f) < 1e-5f);
    shmap_hand_update(&sl, 9.4f, 1.0f, 1, 0.016f);   /* a camera cut: the target at once, no fade carried across it */
    assert(sl.band == 1.0f);
    shmap_hand_update(&sl, 12.0f, 1.0f, 1, 0.016f);
    assert(sl.far && sl.band == 0.0f);
    shmap_slot_t z = { .placement = 2, .used = 1 };   /* a slot born far: the cones, no mask to fade in */
    shmap_hand_update(&z, 10.3f, 1.0f, 0, 0.016f);
    assert(z.far && z.band == 0.0f);
    shmap_slot_t k = { .placement = 3, .used = 1 };   /* the scope's zoom stretches the hand-off */
    shmap_hand_update(&k, 15.0f, 2.0f, 0, 0.016f);
    assert(!k.far);
    shmap_hand_update(&k, 21.5f, 2.0f, 0, 0.016f);
    assert(k.far);
}

/* The vehicle pools (2026-11-27): the same slots with their own size and target, the chunked texture, the vehicle's own band. */
static void test_pools_and_rows(void) {
    shmap_slot_t sl[SHMAP_VEH_SLOTS];
    memset(sl, 0, sizeof(sl));
    const uint16_t cand[4] = { 1, 2, 3, 4 };
    const float d2[4] = { 1, 4, 9, 16 };
    shmap_slots_update(sl, SHMAP_VEH_SLOTS, SHMAP_VEH_TARGET, cand, d2, 4, 0.0f);
    int used = 0, four = 0;
    for (int k = 0; k < SHMAP_VEH_SLOTS; k++) { used += sl[k].used; four |= sl[k].used && sl[k].placement == 4; }
    assert(used == SHMAP_VEH_TARGET && !four);   /* 3 target: the fourth waits (the spare slot is for a leaver) */
    shmap_slot_t fly[SHMAP_FLY_SLOTS];
    memset(fly, 0, sizeof(fly));
    shmap_slots_update(fly, SHMAP_FLY_SLOTS, SHMAP_FLY_TARGET, cand, d2, 4, 0.0f);
    assert(fly[0].used && fly[1].used && fly[0].placement != fly[1].placement);   /* two flyers, two slots */
    for (int f = 0; f < 3; f++) shmap_slots_update(fly, SHMAP_FLY_SLOTS, SHMAP_FLY_TARGET, cand, d2, 4, 0.1f);
    const uint16_t gone[1] = { 2 };
    const float gd[1] = { 4 };
    shmap_slots_update(fly, SHMAP_FLY_SLOTS, SHMAP_FLY_TARGET, gone, gd, 1, 0.1f);   /* 1 leaves: it ramps out and holds its slot, 2 stays; nothing else takes the slot yet */
    assert(fly[0].placement == 1 && fly[0].target == 0 && fly[0].ramp < 1.0f && fly[1].placement == 2 && fly[1].target == 1);
    for (int f = 0; f < 4; f++) shmap_slots_update(fly, SHMAP_FLY_SLOTS, SHMAP_FLY_TARGET, gone, gd, 1, 0.1f);
    assert(!fly[0].used);   /* freed through the ramp */
    /* a vehicle's band: full to 28 m (9.2 wu), 0 at 37 m (12.2 wu), the zoom stretches it */
    assert(shmap_band_wu(9.0f, 1.0f, SHMAP_VEH_RANGE_FULL, SHMAP_VEH_RANGE_END) == 1.0f && shmap_band_wu(12.2f, 1.0f, SHMAP_VEH_RANGE_FULL, SHMAP_VEH_RANGE_END) == 0.0f);
    assert(fabsf(shmap_band_wu(10.7f, 1.0f, SHMAP_VEH_RANGE_FULL, SHMAP_VEH_RANGE_END) - 0.5f) < 1e-4f && shmap_band_wu(18.0f, 2.0f, SHMAP_VEH_RANGE_FULL, SHMAP_VEH_RANGE_END) == 1.0f);
    /* the 64 x 64 flyer mask in 1 KB chunks equals the whole one */
    static shmap_bits_t b;
    shmap_clear(&b);
    const float t0[2] = { 5, 5 }, t1[2] = { 60, 8 }, t2[2] = { 30, 58 };
    shmap_tri(&b, 64, t0, t1, t2);
    const shmap_cfg_t cfg = { SHMAP_FLY_SIDE, SHMAP_FLY_SUB, 0.0f };
    static uint16_t whole[64 * 64], part[8 * 64];
    const unsigned total = shmap_texture(&b, &cfg, 1.0f, whole);
    unsigned sum = 0;
    for (int r = 0; r < 64; r += 8) {
        sum += shmap_texture_rows(&b, &cfg, 1.0f, r, 8, part);
        assert(memcmp(part, whole + r * 64, sizeof(part)) == 0);
    }
    assert(sum == total && total > 500);
    assert(whole[30 * 64 + 30] == 0xFFFF && whole[2 * 64 + 2] == 0 && whole[0] == 0);   /* inside the triangle white, outside none, the ring none */
    /* the 32 x 32 vehicle mask at 2 x 2 samples a texel: half a texel of coverage reads half */
    static shmap_bits_t v;
    shmap_clear(&v);
    for (int j = 20; j < 22; j++) v.row[j] = 0x3ull << 20;   /* one texel (2 x 2 samples) at 10, 10 whole */
    v.row[24] = 0x1ull << 24;                                   /* one sample of the texel at 12, 12 */
    static uint16_t tex[32 * 32];
    const shmap_cfg_t vc = { SHMAP_VEH_SIDE, SHMAP_VEH_SUB, 0.0f };
    shmap_texture(&v, &vc, 1.0f, tex);
    assert(tex[10 * 32 + 10] == 0xFFFF && tex[12 * 32 + 12] != 0 && tex[12 * 32 + 12] != 0xFFFF);
}

int main(void) {
    test_pools_and_rows();
    test_project_and_basis();
    test_tri_fill();
    test_texture();
    test_vehicle_cfg();
    test_build_character();
    test_slots();
    test_weight(); test_hand_off();
    puts("shadow_map_test: ok");
    return 0;
}
