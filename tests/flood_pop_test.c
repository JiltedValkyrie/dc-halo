/* Host test for src/flood_pop.c (#153, option C). tests/test_flood_pop.py builds and runs it.
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/flood_pop_test.c src/flood_pop.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "flood_pop.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, tol) (fabsf((float)(a) - (float)(b)) <= (tol))

/* the drag ODE integrated numerically (midpoint, 2000 steps): dv/dt = -k v + g (z only) */
static void integrate(const float o[3], const float v0[3], float t, float out[3]) {
    const int n = 2000;
    float p[3] = { o[0], o[1], o[2] }, v[3] = { v0[0], v0[1], v0[2] };
    const float dt = t / n;
    for (int i = 0; i < n; i++) {
        const float ax = -FP_DRAG * v[0], ay = -FP_DRAG * v[1], az = -FP_DRAG * v[2] - FP_GRAVITY;
        const float vm[3] = { v[0] + 0.5f * dt * ax, v[1] + 0.5f * dt * ay, v[2] + 0.5f * dt * az };
        p[0] += dt * vm[0]; p[1] += dt * vm[1]; p[2] += dt * vm[2];
        v[0] += dt * ax; v[1] += dt * ay; v[2] += dt * az;
    }
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
}

static void test_sizes_and_table(void) {
    CHECK(sizeof(fp_slot_t) <= 32, "per-death state %lu B > 32 B", (unsigned long)sizeof(fp_slot_t));
    CHECK(sizeof(flp_vel) == 384, "velocity table %lu B, want 384", (unsigned long)sizeof(flp_vel));
    for (int i = 0; i < FP_VEL_N; i++) {
        const float m = sqrtf(flp_vel[i][0] * flp_vel[i][0] + flp_vel[i][1] * flp_vel[i][1] + flp_vel[i][2] * flp_vel[i][2]);
        CHECK(m > 0.55f && m < 1.05f, "velocity %d magnitude %.3f outside 0.6..1.0", i, m);
        CHECK(flp_vel[i][2] > 0.0f, "velocity %d points down", i);
    }
    CHECK(flp_hash(7, 3) == flp_hash(7, 3), "hash not deterministic");
    CHECK(flp_hash(7, 3) != flp_hash(7, 4), "hash ignores the index");
}

static void test_counts(void) {
    CHECK(flp_bit_count(FP_KIND_INFECTION, 0) == 8 && flp_bit_count(FP_KIND_INFECTION, 1) == 16, "infection bits tier 0/1 not 8/16");
    CHECK(flp_bit_count(FP_KIND_INFECTION, 2) == 24 && flp_bit_count(FP_KIND_INFECTION, 3) == 32, "infection bits tier 2/3 not 24/32");
    CHECK(flp_bit_count(FP_KIND_COMBAT, 1) == 16, "combat-type bits not the infection table");
    CHECK(flp_bit_count(FP_KIND_CARRIER, 1) == 30 && flp_bit_count(FP_KIND_CARRIER, 3) == 30, "carrier bits not 30");
    CHECK(flp_bit_count(FP_KIND_CARRIER, 0) == 15, "carrier Performance bits not 15");
    CHECK(flp_bit_count(FP_KIND_GUN, 2) == 8, "gun bits not 8");
    CHECK(flp_item_count(FP_KIND_INFECTION, 3) == 33, "infection items: 1 cloud + 32 bits");
    CHECK(flp_item_count(FP_KIND_CARRIER, 3) == 1 + 1 + 30 + 12, "carrier items: cloud, flare, 30 bits, 12 skins");
    CHECK(flp_item_count(FP_KIND_CARRIER, 0) == 1 + 1 + 15 + 6, "carrier Performance items");
    CHECK(flp_item_count(FP_KIND_GUN, 2) == 11, "gun-kill items: cloud, 8 bits, 2 big");
}

static void test_lifetimes(void) {
    CHECK(NEAR(FP_SIZE_INFECTION * FP_BODY_R_INFECTION, 0.26f, 1e-6f), "infection cloud full radius not 0.26");
    CHECK(NEAR(FP_SIZE_COMBAT * FP_BODY_R_COMBAT, 0.52f, 1e-6f), "combat cloud full radius not 0.52");
    CHECK(NEAR(FP_SIZE_COMBAT * FP_BODY_R_ELITE, 0.572f, 1e-5f), "elite cloud full radius not 0.572");
    CHECK(NEAR(FP_SIZE_CARRIER * FP_BODY_R_CARRIER, 0.84f, 1e-6f), "carrier cloud full radius not 0.84");
    CHECK(NEAR(flp_cloud_hold(FP_KIND_INFECTION) + FP_INF_FADE, 0.5f, 1e-6f), "infection cloud not gone by 0.5 s");
    CHECK(NEAR(flp_cloud_hold(FP_KIND_COMBAT) + FP_COMBAT_FADE, 1.8f, 1e-6f), "combat cloud not gone by 1.8 s");
    CHECK(NEAR(flp_cloud_hold(FP_KIND_CARRIER) + FP_CARRIER_FADE, 3.0f, 1e-6f), "carrier cloud not gone by 3.0 s");
    CHECK(NEAR(flp_cloud_hold(FP_KIND_CARRIER), 2.0f, 1e-6f), "carrier cloud not held 2 s");
    /* the cloud grows from 0.75 x full to full in 0.4 s */
    CHECK(NEAR(flp_cloud_radius(FP_KIND_INFECTION, 0.20f, 0.0f), 0.75f * 0.26f, 1e-6f), "infection cloud start not 0.75 x");
    CHECK(NEAR(flp_cloud_radius(FP_KIND_INFECTION, 0.20f, 0.4f), 0.26f, 1e-6f), "infection cloud not full at 0.4 s");
    CHECK(NEAR(flp_cloud_radius(FP_KIND_INFECTION, 0.20f, 2.0f), 0.26f, 1e-6f), "infection cloud grows past full");
    /* alpha: peak 0.35 held, then the fade */
    CHECK(NEAR(flp_cloud_alpha(FP_KIND_CARRIER, 1.0f), 0.30f, 1e-6f), "carrier cloud alpha during hold not the tag 0.30");
    CHECK(NEAR(flp_cloud_alpha(FP_KIND_CARRIER, 2.5f), 0.15f, 1e-5f), "carrier cloud alpha at mid fade not 0.15");
    CHECK(NEAR(flp_cloud_alpha(FP_KIND_INFECTION, 0.1f), 0.5f, 1e-6f), "infection cloud alpha not 0.35");
    CHECK(NEAR(flp_life(FP_KIND_CARRIER), 3.0f, 1e-6f), "carrier pop life not 3.0");
    CHECK(NEAR(flp_life(FP_KIND_INFECTION), FP_BIT_LIFE, 1e-6f), "infection pop life not its bits");
}

static void test_items(void) {
    const float o[3] = { 10.0f, 4.0f, 1.0f };
    flp_reset();
    const int s = flp_start(FP_KIND_CARRIER, 3, o, 0x1234u, FP_BODY_R_CARRIER);
    CHECK(s >= 0, "start failed");
    const fp_slot_t *sl = flp_slot((unsigned)s);
    CHECK(sl != NULL && sl->live, "slot not live");
    fp_item_t it;
    /* the closed form equals the numeric integration of the drag ODE for a bit (no ground) */
    const float e = flp_decay(sl);
    const float t = 0.3f;
    CHECK(fabsf(sl->age) < 1e-6f, "fresh slot not age 0");
    flp_update(t);
    sl = flp_slot((unsigned)s);
    CHECK(sl != NULL, "slot died early");
    const unsigned bit = 2;   /* the first bit: item 2 (cloud, flare, bits) */
    CHECK(flp_item(sl, flp_decay(sl), bit, &it), "bit spent at 0.3 s");
    const unsigned vi = flp_hash(sl->seed, bit) & (FP_VEL_N - 1);
    const float v0[3] = { flp_vel[vi][0] * 1.4f, flp_vel[vi][1] * 1.4f, flp_vel[vi][2] * 1.4f };
    float ref[3];
    integrate(o, v0, t, ref);
    /* tolerance 0.012 wu: shz_expf (SH4ZAM, fast) is accurate to about 2 percent, the closed form's only error (under 1 px at 5 m) */
    for (int k = 0; k < 3; k++) CHECK(NEAR(it.pos[k], ref[k], 0.012f), "bit %d axis %d closed %.5f numeric %.5f", (int)bit, k, it.pos[k], ref[k]);
    (void)e;
    /* the carrier cloud: one item, large, rises */
    CHECK(flp_item(sl, flp_decay(sl), 0, &it) && it.cloud == 1, "carrier cloud missing");
    CHECK(it.r > 0.5f && it.r <= 0.84f + 1e-5f, "carrier cloud radius %.3f not 0.5..0.84 wu", it.r);
    CHECK(NEAR(it.pos[2], o[2] + FP_CLOUD_RISE * t, 1e-5f), "cloud does not rise 0.2 wu/s");
    CHECK(NEAR(it.rgb[0], FP_TINT_CARRIER_R, 1e-6f) && NEAR(it.rgb[2], FP_TINT_CARRIER_B, 1e-6f), "carrier cloud tint not the tag tint");
    /* the flare is clamped and additive and gone by 0.25 s */
    CHECK(flp_item(sl, flp_decay(sl), 1, &it) == 0, "flare alive past 0.25 s");
    /* skins gone by 0.4 s: at 0.3 s still there */
    CHECK(flp_item(sl, flp_decay(sl), 2 + 30, &it) && it.r == FP_SKIN_R_BIG, "first skin not the big half");
    CHECK(flp_item(sl, flp_decay(sl), 2 + 30 + 11, &it) && it.r == FP_SKIN_R_SMALL, "last skin not the small half");
    CHECK(flp_item(sl, flp_decay(sl), 2 + 30 + 12, &it) == 0, "a 13th skin");
    flp_update(0.2f);   /* age 0.5 s */
    sl = flp_slot((unsigned)s);
    CHECK(sl != NULL, "carrier pop gone at 0.5 s");
    CHECK(sl && flp_item(sl, flp_decay(sl), 2 + 30, &it) == 0, "skin alive at 0.5 s (gone by 0.4)");
    /* roll: a per-piece angle, the same at the same age, a different one for another piece */
    fp_item_t a, b;
    flp_item(sl, flp_decay(sl), 2, &a);
    flp_item(sl, flp_decay(sl), 3, &b);
    CHECK(fabsf(a.rot - b.rot) > 1e-4f, "two bits share a roll");
    CHECK(a.rot >= -20.0f && a.rot <= 20.0f, "roll out of range");
}

static void test_infection_gone_by_half_second(void) {
    flp_reset();
    const float o[3] = { 0.0f, 0.0f, 0.0f };
    flp_start(FP_KIND_INFECTION, 1, o, 99u, FP_BODY_R_INFECTION);
    flp_update(0.49f);
    const fp_slot_t *sl = flp_slot(0);
    fp_item_t it;
    CHECK(sl && flp_item(sl, flp_decay(sl), 0, &it), "infection cloud gone before 0.5 s");
    flp_update(0.02f);   /* 0.51 s */
    sl = flp_slot(0);
    CHECK(!sl || flp_item(sl, flp_decay(sl), 0, &it) == 0, "infection cloud alive at 0.51 s");
}

static void test_slots(void) {
    const float o[3] = { 0.0f, 0.0f, 0.0f };
    flp_reset();
    for (unsigned i = 0; i < FP_SLOTS; i++) flp_start(FP_KIND_INFECTION, 1, o, i + 1, FP_BODY_R_INFECTION);
    CHECK(flp_live() == FP_SLOTS, "8 pops not 8 live");
    flp_update(0.1f);
    flp_start(FP_KIND_INFECTION, 1, o, 100u, FP_BODY_R_INFECTION);   /* the 9th replaces the oldest, never fails */
    CHECK(flp_live() == FP_SLOTS, "9th pop changed the live count");
    /* carriers: a second carrier replaces the first (FP_CARRIER_LIVE 1) */
    flp_reset();
    flp_start(FP_KIND_CARRIER, 3, o, 1u, FP_BODY_R_CARRIER);
    flp_update(0.2f);
    flp_start(FP_KIND_CARRIER, 3, o, 2u, FP_BODY_R_CARRIER);
    CHECK(flp_carriers_live() == 1, "two carrier pops live (FP_CARRIER_LIVE 1)");
    CHECK(flp_live() == 1, "carrier replacement left a ghost slot");
}

static void test_fill(void) {
    CHECK(NEAR(flp_fill_scale(0.0f, 100.0f, 100.0f), 1.0f, 1e-6f), "fits: scale 1");
    CHECK(NEAR(flp_fill_scale(0.0f, 400.0f, 100.0f), 0.5f, 1e-6f), "400 into 100: scale 0.5");
    CHECK(NEAR(flp_fill_scale(90.0f, 400.0f, 100.0f), sqrtf(0.025f), 1e-5f), "base 90: scale sqrt(0.025)");
    CHECK(NEAR(flp_fill_scale(120.0f, 400.0f, 100.0f), 0.0f, 1e-6f), "base over cap: scale 0");
    float full[6] = { 100.0f, 100.0f, 100.0f, 100.0f, 100.0f, 100.0f }, sc[6];
    unsigned waited = flp_cloud_allot(0.0f, full, 3, 100.0f, sc);   /* 1 / 2 / 3 carriers: 3 clouds at 100 each into 100 */
    CHECK(waited == 0 && NEAR(sc[0], sqrtf(1.0f / 3.0f), 1e-5f), "3 clouds into 100: each sqrt(1/3), none waits");
    waited = flp_cloud_allot(0.0f, full, 6, 100.0f, sc);            /* 6 clouds: the last two wait, the rest at 0.5 */
    CHECK(waited == 2 && NEAR(sc[0], 0.5f, 1e-5f) && NEAR(sc[3], 0.5f, 1e-5f) && sc[4] == 0.0f && sc[5] == 0.0f, "6 clouds: 2 wait (the last), 4 at 0.5");
    /* a culled cloud is passed as area 0 (level.c draw_flood_pop pass 1 keeps its index): it takes no room and makes no cloud wait */
    float cull[3] = { 0.0f, 100.0f, 100.0f };
    waited = flp_cloud_allot(0.0f, cull, 3, 100.0f, sc);
    CHECK(waited == 0 && NEAR(sc[1], sqrtf(0.5f), 1e-5f) && NEAR(sc[2], sqrtf(0.5f), 1e-5f), "culled first cloud (area 0): the two visible ones at sqrt(1/2)");
    CHECK(FP_FILL_SCREEN_FRACTION == 0.25f, "death fill cap not 0.25 screen");
}

static void test_near_cap(void) {
    const float px = 457.0f;
    /* at 0.5 m a 1 wu cloud would be 457 px half side; capped to 120 px */
    CHECK(NEAR(flp_near_cap(1.0f, 0.5f, px) * px / 0.5f, FP_CLOUD_MAX_HALF_PX, 1e-3f), "near cap not 120 px half side");
    CHECK(NEAR(flp_near_cap(0.1f, 5.0f, px), 0.1f, 1e-6f), "a far small cloud is changed by the near cap");
}

static void test_gun_kill(void) {
    flp_reset();
    const float o[3] = { 1.0f, 1.0f, 1.0f };
    flp_start(FP_KIND_GUN, 3, o, 5u, FP_BODY_R_COMBAT);
    const fp_slot_t *sl = flp_slot(0);
    fp_item_t it;
    CHECK(flp_item(sl, flp_decay(sl), 0, &it) && NEAR(it.r, 0.75f * 0.52f, 1e-5f), "gun-kill cloud not 0.75 x the combat cloud at birth");
    flp_update(0.4f);
    sl = flp_slot(0);
    CHECK(sl && flp_item(sl, flp_decay(sl), 0, &it) && NEAR(it.r, 0.52f, 1e-5f), "gun-kill cloud not the combat cloud (0.52 at 0.40 body) at 0.4 s");
    flp_update(1.3f);
    sl = flp_slot(0);
    CHECK(sl && flp_item(sl, flp_decay(sl), 0, &it), "gun-kill cloud gone before 1.8 s");
    flp_update(0.11f);
    sl = flp_slot(0);
    CHECK(!sl || flp_item(sl, flp_decay(sl), 0, &it) == 0, "gun-kill cloud alive past 1.8 s");
}

/* #153 Lead 2026-11-09: a carrier killed by a blast gets the CARRIER pop (its cloud and tint), not the combat cloud; the cloud is the carrier's at birth */
static void test_blast_carrier_cloud(void) {
    flp_reset();
    const float o[3] = { 1.0f, 1.0f, 1.0f };
    flp_start(FP_KIND_CARRIER, 3, o, 9u, FP_BODY_R_CARRIER);
    const fp_slot_t *sl = flp_slot(0);
    fp_item_t it;
    CHECK(sl && sl->kind == FP_KIND_CARRIER, "blast-killed carrier did not start a carrier pop");
    CHECK(sl && flp_item(sl, flp_decay(sl), 0, &it), "carrier cloud item missing");
    CHECK(NEAR(it.rgb[0], FP_TINT_CARRIER_R, 1e-5f) && NEAR(it.rgb[1], FP_TINT_CARRIER_G, 1e-5f) && NEAR(it.rgb[2], FP_TINT_CARRIER_B, 1e-5f),
          "carrier cloud not the carrier tint");
    CHECK(NEAR(it.alpha, flp_cloud_alpha(FP_KIND_CARRIER, 0.0f), 1e-5f), "carrier cloud alpha is not the carrier form's");
    CHECK(!NEAR(FP_TINT_CARRIER_R, FP_TINT_COMBAT_R, 1e-3f), "carrier and combat tints are the same");
    flp_reset();
}

int main(void) {
    test_sizes_and_table();
    test_counts();
    test_lifetimes();
    test_items();
    test_infection_gone_by_half_second();
    test_slots();
    test_fill();
    test_near_cap();
    test_gun_kill();
    test_blast_carrier_cloud();
    printf("flood_pop_test: %s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures ? 1 : 0;
}
