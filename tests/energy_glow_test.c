/* Host test for src/energy_glow.h (the shared energy shot: the needler's needle and the plasma bolts; tests/test_energy_glow.py builds and runs it).
 * gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/energy_glow_test.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "energy_glow.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FOCAL_PX 457.0f          /* level.c: focal = 320 / tan(35 deg), rscale 1, the 640x480 frame */
#define NEEDLE_CORE_WU 0.0068f   /* needle_shape.h NEEDLE_HALF_WU: the CE half width of the 0.0136 wu section */
#define TICKS_PER_SECOND 30      /* cseries/cseries.h:34 */
#define WORLD_SPEED_WU_S 4.0f    /* the needle's speed: items/projectiles.c, 0.1333 wu a tick */

/* the frame's gate sim of one shot, in level.c's order: the core while more than 12 are left, then the halo and the tip while more than 400 (a full
 * shot = 12), then, for a flying needle, its three contrail quads while more than 400 each (12 more: a full flying shot = 24) */
typedef struct { uint32_t core, halo, tip, trail; } drops_t;
static uint32_t energy_shot_sim(uint32_t left, int end_on, int flying, drops_t *d) {
    if (energy_core_wanted(left)) left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; else { d->core++; return left; }
    if (energy_halo_wanted(left)) left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; else d->halo++;
    if (!end_on) {
        if (energy_halo_wanted(left)) left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; else d->tip++;
    }
    if (flying) {
        for (int k = 0; k < ENERGY_TRAIL_SEGS; k++) {
            if (energy_halo_wanted(left)) left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; else d->trail++;
        }
    }
    return left;
}

/* level.c's sampling, run as it runs: a head flying 1 wu a tick along +X from X 0 at tick 0, one call a tick. Every vertex of the drawn trail must be the head's
 * real position at its age, and the far end 18 ticks back, whatever the phase (the old sampling drew 12-17 ticks, a duplicated head at the due tick). */
static void trail_sampling(void) {
    float pt[ENERGY_TRAIL_SAMPLES][3] = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };
    uint32_t last = 0;
    int samples = 0, bad = 0, not_due_ok = 1;
    for (uint32_t tick = 1; tick <= 120; tick++) {
        const float head[3] = { (float)tick, 0.0f, 0.0f };
        samples += energy_trail_sample(pt, &last, tick, head);
        float out[ENERGY_TRAIL_SEGS + 1][3], age[ENERGY_TRAIL_SEGS + 1];
        energy_trail_polyline(head, pt, tick - last, out, age);
        if (tick < ENERGY_TRAIL_SPAN_TICKS) continue;   /* the history is the spawn's head (X 0) until 18 ticks have gone */
        for (int k = 0; k <= ENERGY_TRAIL_SEGS; k++) if (fabsf(out[k][0] - ((float)tick - age[k])) > 1e-4f) bad++;
        if (fabsf(age[ENERGY_TRAIL_SEGS] - (float)ENERGY_TRAIL_SPAN_TICKS) > 1e-6f || fabsf(out[ENERGY_TRAIL_SEGS][0] - ((float)tick - 18.0f)) > 1e-4f) bad++;
    }
    CHECK(samples == 20, "a sample every 6 ticks: 20 in 120 ticks (%d)", samples);
    CHECK(bad == 0, "every trail vertex is the head's real position its age ago, the far end 18 ticks back (%d off)", bad);
    CHECK(energy_trail_far_frac(0) == 1.0f && fabsf(energy_trail_far_frac(5) - 1.0f / 6.0f) < 1e-6f, "the far end's weight: 1 at a fresh sample, 1/6 at 5 ticks");
    float keep[ENERGY_TRAIL_SAMPLES][3];
    memcpy(keep, pt, sizeof(keep));
    const float other[3] = { -9.0f, 0.0f, 0.0f };
    not_due_ok = energy_trail_sample(pt, &last, last + 5, other) == 0 && memcmp(keep, pt, sizeof(keep)) == 0;
    CHECK(not_due_ok, "no sample before 6 ticks: the history is untouched");
    /* a slot not drawn for a whole trail (a cinema, a menu) starts again from its head: an old point never stretches it */
    const float far_head[3] = { 500.0f, 0.0f, 0.0f };
    const int refilled = energy_trail_sample(pt, &last, last + ENERGY_TRAIL_SPAN_TICKS, far_head);
    float out[ENERGY_TRAIL_SEGS + 1][3], age[ENERGY_TRAIL_SEGS + 1];
    energy_trail_polyline(far_head, pt, 0, out, age);
    CHECK(refilled && out[ENERGY_TRAIL_SEGS][0] == 500.0f && age[ENERGY_TRAIL_SEGS] == 18.0f, "a gap of a whole trail refills it with the head (%f)", out[ENERGY_TRAIL_SEGS][0]);
}

int main(void) {
    /* the colours: one path, the colour per weapon. The needle is the needler's pink, a bolt its own light (rgb565, as the old bolt code) */
    CHECK(energy_shot_rgb(1, 0, 1.0f) == 0xc060b8u, "the needler's pink (%06x)", (unsigned)energy_shot_rgb(1, 0, 1.0f));
    CHECK(energy_shot_rgb(1, 0x1234, 0.5f) == energy_scale_rgb(ENERGY_NEEDLER_RGB, 0.5f), "the needle ignores its light value");
    CHECK(energy_shot_rgb(1, 0, 1.0f) == (ENERGY_NEEDLER_RGB & 0xffffffu), "the colour has no alpha");
    CHECK(energy_rgb565(0x07e0, 1.0f) == 0x00ff00u, "rgb565 green (%06x)", (unsigned)energy_rgb565(0x07e0, 1.0f));
    CHECK(energy_rgb565(0x001f, 1.0f) == 0x0000ffu, "rgb565 blue (%06x)", (unsigned)energy_rgb565(0x001f, 1.0f));
    CHECK(energy_rgb565(0xf800, 1.0f) == 0xff0000u, "rgb565 red");
    CHECK(energy_shot_rgb(0, 0x07e0, 1.0f) != energy_shot_rgb(0, 0x001f, 1.0f) && energy_shot_rgb(0, 0x07e0, 1.0f) != energy_shot_rgb(1, 0, 1.0f),
          "each weapon has its own colour");
    CHECK(energy_shot_rgb(0, 0x07e0, 0.5f) == energy_rgb565(0x07e0, 0.5f), "a bolt's colour scales with its light");
    /* a bolt tag with no exported light (0) takes the fallback, not black: black's core is the grey 0x999999 that drew nothing useful */
    CHECK(energy_shot_rgb(0, 0, 1.0f) == energy_rgb565(ENERGY_BOLT_FALLBACK_RGB565, 1.0f) && energy_shot_rgb(0, 0, 1.0f) != 0u,
          "a bolt with no light colour takes the fallback (%06x)", (unsigned)energy_shot_rgb(0, 0, 1.0f));
    CHECK(energy_core_rgb(energy_shot_rgb(0, 0, 1.0f)) != 0x999999u, "its core is not the grey of black (%06x)", (unsigned)energy_core_rgb(energy_shot_rgb(0, 0, 1.0f)));
    CHECK(energy_scale_rgb(ENERGY_NEEDLER_RGB, 0.65f) == 0x7d3e78u, "the floor light at 0.65 (%06x)", (unsigned)energy_scale_rgb(ENERGY_NEEDLER_RGB, 0.65f));
    CHECK(energy_scale_rgb(ENERGY_NEEDLER_RGB, 2.0f) == 0xc060b8u && energy_scale_rgb(ENERGY_NEEDLER_RGB, -1.0f) == 0u, "scale is clamped to 0..1");
    /* the core: the shot's colour toward white (0.6): near white-pink for the needle, brighter than the halo in every channel */
    CHECK(energy_core_rgb(0xc060b8u) == 0xe6bfe3u, "the needle's core (%06x)", (unsigned)energy_core_rgb(0xc060b8u));
    const uint32_t core = energy_core_rgb(0x00ff00u);
    CHECK(core == 0x99ff99u, "the green core (%06x)", (unsigned)core);
    CHECK(((energy_core_rgb(0xc060b8u) >> 16) & 255u) >= 0xc0u && ((energy_core_rgb(0xc060b8u) >> 8) & 255u) >= 0x60u && (energy_core_rgb(0xc060b8u) & 255u) >= 0xb8u,
          "the core is never darker than its shot");

    /* the sizes on the screen: the CE width is under a pixel past about 7 wu, so the core keeps ENERGY_CORE_MIN_PX; the halo is wider and never under its minimum */
    CHECK(fabsf(2.0f * energy_px(NEEDLE_CORE_WU, FOCAL_PX, 0.1f) - 0.6216f) < 0.01f, "CE full width at 10 wu is about 0.62 px");
    CHECK(energy_clamp_px(energy_px(NEEDLE_CORE_WU, FOCAL_PX, 0.1f), ENERGY_CORE_MIN_PX) == ENERGY_CORE_MIN_PX, "the core at 10 wu is the 2 px minimum");
    CHECK(fabsf(energy_clamp_px(energy_px(NEEDLE_CORE_WU, FOCAL_PX, 1.0f), ENERGY_CORE_MIN_PX) - 3.1076f) < 0.01f, "the core at 1 wu is its own CE size (3.1 px)");
    CHECK(fabsf(energy_halo_px(2.0f) - 5.0f) < 1e-5f, "the halo of a 2 px core is 2.5 times it (5 px)");
    CHECK(fabsf(energy_halo_px(1.0f) - ENERGY_HALO_MIN_PX) < 1e-6f && ENERGY_HALO_MIN_PX == 4.5f, "the halo's least half width is 4.5 px (9 px across)");
    int halo_ok = 1;
    for (int i = 0; i <= 100; i++) {
        const float core_px = (float)i * 0.1f;
        const float h = energy_halo_px(core_px);
        if (h < ENERGY_HALO_MIN_PX || h < core_px * ENERGY_HALO_K - 1e-4f) halo_ok = 0;
    }
    CHECK(halo_ok, "the halo is never narrower than its minimum or 2.5 core");
    CHECK(energy_clamp_px(energy_px(0.028f, FOCAL_PX, 1.0f / 15.0f), ENERGY_CORE_MIN_PX) == ENERGY_CORE_MIN_PX, "a plasma bolt core at 15 wu takes the minimum");

    /* end-on: the projected axis under 0.5 px is end-on (round glows, never a stick) */
    CHECK(energy_end_on(0.0f, 0.0f) && energy_end_on(0.49f, 0.0f) && !energy_end_on(0.5f, 0.0f), "the end-on threshold is 0.5 px");
    CHECK(!energy_end_on(3.0f, 4.0f) && energy_end_on(0.1f, -0.2f), "the axis length is the projected length, either direction");

    /* the gates and the cost: halo, tip and contrail while more than 400 are left; core while more than 12; a shot is 8 (core + halo), 12 with the tip */
    CHECK(energy_shot_cost(1, 1, 0) == 8 && energy_shot_cost(1, 1, 1) == 12 && energy_shot_cost(1, 0, 0) == 4 && energy_shot_cost(0, 0, 0) == 0,
          "a shot costs 8 vertices (core + halo), 12 with the tip");
    CHECK(energy_halo_wanted(400) == 0 && energy_halo_wanted(401) == 1, "the halo gate: more than 400");
    CHECK(energy_core_wanted(12) == 0 && energy_core_wanted(13) == 1, "the core gate: more than 12");
    CHECK(energy_shot_cost(1, 1, 1) + ENERGY_TRAIL_VERTS == 24 && (energy_shot_cost(1, 1, 1) + ENERGY_TRAIL_VERTS) * 64 == 1536,
          "a full flying needle is 24 vertices (core, halo, tip, contrail), 64 of them 1536");

    drops_t d;
    uint32_t left;
    /* roomy frame: 64 flying shots from 1800 left. The gates hold the halo, tip and contrail while the list is above 400: shots 1 to 58 keep all of theirs,
     * shot 59 keeps only its halo, shots 60 to 64 draw their cores only (5 of each drop): 380 left */
    d = (drops_t){ 0, 0, 0, 0 };
    left = 1800;
    for (int n = 0; n < 64; n++) left = energy_shot_sim(left, 0, 1, &d);
    CHECK(left == 380 && d.halo == 5 && d.tip == 6 && d.trail == 18 && d.core == 0, "roomy: %u left, drops core %u halo %u tip %u trail %u", (unsigned)left,
          (unsigned)d.core, (unsigned)d.halo, (unsigned)d.tip, (unsigned)d.trail);
    /* crowded frame, flying: 450 left. Shots 1 and 2 keep their halo, tip and three contrail quads (450 -> 426 -> 402); shot 3 starts at 402, its core spends 4
     * and nothing else is above the 400 gate, so the halo, tip and trail drop for it and for the 61 after it (cores only) */
    d = (drops_t){ 0, 0, 0, 0 };
    left = 450;
    for (int n = 0; n < 64; n++) left = energy_shot_sim(left, 0, 1, &d);
    CHECK(left == 154 && d.halo == 62 && d.tip == 62 && d.trail == 186 && d.core == 0, "crowded flying: %u left, drops core %u halo %u tip %u trail %u",
          (unsigned)left, (unsigned)d.core, (unsigned)d.halo, (unsigned)d.tip, (unsigned)d.trail);
    /* a stuck needle (not flying) has no contrail: 64 of them from 450 keep 162 (the halo and tip drop after shot 4) */
    d = (drops_t){ 0, 0, 0, 0 };
    left = 450;
    for (int n = 0; n < 64; n++) left = energy_shot_sim(left, 0, 0, &d);
    CHECK(left == 162 && d.halo == 60 && d.tip == 60 && d.trail == 0 && d.core == 0, "crowded stuck: %u left, drops core %u halo %u tip %u", (unsigned)left,
          (unsigned)d.core, (unsigned)d.halo, (unsigned)d.tip);
    /* an end-on shot has no tip (its core and halo sit at the middle of the axis) */
    d = (drops_t){ 0, 0, 0, 0 };
    left = energy_shot_sim(1800, 1, 0, &d);
    CHECK(left == 1800 - 8, "end-on shot is 8 vertices (%u left)", (unsigned)left);
    /* at the core's gate nothing is drawn */
    d = (drops_t){ 0, 0, 0, 0 };
    left = energy_shot_sim(12, 0, 1, &d);
    CHECK(left == 12 && d.core == 1, "at 12 left the core drops");

    /* the contrail: CE's 0.040 -> 0.008 full width, tapered by age over the 18 ticks (0.6 s) the drawn trail spans = 2.4 wu at 4 wu/s */
    CHECK(fabsf(energy_trail_width_wu(0.0f) - 0.040f) < 1e-6f && fabsf(energy_trail_width_wu((float)ENERGY_TRAIL_SPAN_TICKS) - 0.008f) < 1e-6f,
          "the contrail tapers from 0.040 to 0.008 wu (%f %f)", energy_trail_width_wu(0.0f), energy_trail_width_wu((float)ENERGY_TRAIL_SPAN_TICKS));
    CHECK(fabsf(energy_trail_width_wu(6.0f) - 0.0293333f) < 1e-5f && fabsf(energy_trail_width_wu(12.0f) - 0.0186667f) < 1e-5f, "linear by age (%f %f)",
          energy_trail_width_wu(6.0f), energy_trail_width_wu(12.0f));
    CHECK(fabsf(energy_trail_width_wu(0.0f) * 0.5f - 0.02f) < 1e-7f, "the half width at the head is 0.02 wu (CE halves the width)");
    CHECK(ENERGY_TRAIL_SPAN_TICKS == 18 && ENERGY_TRAIL_SPAN_TICKS == ENERGY_TRAIL_TICKS * ENERGY_TRAIL_SEGS, "the trail spans 18 ticks: 3 steps of 6");
    CHECK(fabsf((float)ENERGY_TRAIL_SPAN_TICKS / TICKS_PER_SECOND * WORLD_SPEED_WU_S - 2.4f) < 1e-4f, "0.6 s of trail at 4 wu/s is 2.4 wu");
    trail_sampling();
    CHECK(energy_trail_due(6, 0) && !energy_trail_due(5, 0), "a history point is due every 6 ticks");
    CHECK(energy_trail_due(3, 0xfffffffdu), "the tick counter may wrap");
    CHECK(ENERGY_TRAIL_TAIL_WU < ENERGY_TRAIL_HEAD_WU && ENERGY_TRAIL_DIM > 0.0f && ENERGY_TRAIL_DIM < 1.0f, "the tail is thinner and the trail dimmer than the shot");

    printf(failures ? "FAILED (%d)\n" : "energy_glow_test: ok\n", failures);
    return failures != 0;
}
