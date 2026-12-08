/* Host test for src/jet_glow.h (docs/archive/graphics/JET_GLOW.md): the procedural additive plume of the Pelican engines.
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Ithird_party/SH4DER-PVR/include tests/jet_glow_test.c src/jet_glow.c -lm
 * Checks the signed-off look's structure: the nozzle is the larger end, the far end fades (0.57-0.65 radius, alpha to 0), the streak is off by default,
 * the tuners reach the vertices (opacity, tint, key gain / gamma, on / off), the vertex count stays inside the cap graphics budgets, the shimmer holds still at
 * speed 0 and the on-screen radius cap works; 3 rings with the middle ring on (1 - ax)^softness, the disc level, the facing fade, the wrapped strip order. Prints "jet_glow_test: ok". */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "jet_glow.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t alpha_of(uint32_t argb) { return argb >> 24; }
static uint32_t red_of(uint32_t argb) { return (argb >> 16) & 0xffu; }

#define FAR_RING (2 * JET_GLOW_SIDES)   /* the first vertex of the far ring (ring 2) */
#define MID_RING JET_GLOW_SIDES          /* the first vertex of the middle ring */

static void unit_z(float axis[3]) { axis[0] = 0.0f; axis[1] = 0.0f; axis[2] = 1.0f; }

int main(void) {
    jet_glow_tune_t t, d;
    jet_glow_vtx_t v[JET_GLOW_VERTS], w[JET_GLOW_VERTS];
    const float origin[3] = { 1.0f, 2.0f, 3.0f };
    float axis[3];
    unit_z(axis);

    jet_glow_defaults(&t);
    CHECK(t.on == 1, "a glow is on by default");
    CHECK(t.streak == 0.0f, "the streak is OFF by default (her ruling 2026-10-30)");
    CHECK(jet_glow_clamp(&t) == 1, "the defaults are inside their ranges (clamp changes nothing)");

    int n = jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v);
    CHECK(n == JET_GLOW_VERTS, "a full glow builds %d vertices, got %d", JET_GLOW_VERTS, n);
    CHECK(JET_GLOW_VERTS <= JET_GLOW_MAX_VERTS, "the vertex count fits the budget cap");

    /* the nozzle ring sits at the origin's plane, the far ring a full length out */
    CHECK(fabsf(v[0].xyz[2] - origin[2]) < 1e-5f, "nozzle ring at the origin plane");
    CHECK(fabsf(v[FAR_RING].xyz[2] - (origin[2] + 1.0f)) < 1e-4f, "far ring at origin + length");

    /* the far ring: radius 0.61 of the nozzle's, alpha faded out */
    float near_r = sqrtf((v[0].xyz[0] - origin[0]) * (v[0].xyz[0] - origin[0]) + (v[0].xyz[1] - origin[1]) * (v[0].xyz[1] - origin[1]));
    float far_r = sqrtf((v[FAR_RING].xyz[0] - origin[0]) * (v[FAR_RING].xyz[0] - origin[0]) +
                        (v[FAR_RING].xyz[1] - origin[1]) * (v[FAR_RING].xyz[1] - origin[1]));
    CHECK(fabsf(near_r - 0.1f) < 1e-4f, "nozzle radius is the given radius (got %f)", near_r);
    CHECK(fabsf(far_r / near_r - 0.61f) < 1e-3f, "far ring is 0.61 of the nozzle radius (got %f)", far_r / near_r);
    CHECK(alpha_of(v[FAR_RING].argb) == 0, "far end fades to zero alpha (got %u)", (unsigned)alpha_of(v[FAR_RING].argb));
    CHECK(alpha_of(v[0].argb) > 0, "nozzle is lit");
    CHECK(alpha_of(v[0].argb) > alpha_of(v[FAR_RING].argb), "the nozzle is brighter than the far end");
    CHECK(red_of(v[0].argb) > 0, "the nozzle colour has red");

    /* the core is the bright part of the nozzle ring: its channels all carry the level (none is zero at full level) */
    CHECK(((v[0].argb >> 8) & 0xffu) > 0 && (v[0].argb & 0xffu) > 0, "the nozzle core has all three channels lit");

    /* off / no level / bad radius build nothing */
    t.on = 0;
    CHECK(jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v) == 0, "a glow switched off builds nothing");
    jet_glow_defaults(&t);
    CHECK(jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 0.0f, 0.0f, NULL, v) == 0, "zero level builds nothing");
    CHECK(jet_glow_build(&t, origin, axis, 1.0f, 0.0f, 1.0f, 0.0f, NULL, v) == 0, "zero radius builds nothing");

    /* the tuners reach the vertices */
    jet_glow_defaults(&t);
    t.opacity = 0.4f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    CHECK(alpha_of(w[0].argb) < alpha_of(v[0].argb), "opacity lowers the nozzle alpha");

    jet_glow_defaults(&t);
    t.tint[0] = t.tint[1] = t.tint[2] = 0.0f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    CHECK((w[0].argb & 0x00ffffffu) == 0, "a zero tint kills the colour, leaves the alpha");

    jet_glow_defaults(&t);
    t.key_gain = 0.25f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    CHECK(alpha_of(w[0].argb) < alpha_of(v[0].argb), "a crushed key gain lowers the glow");

    jet_glow_defaults(&t);
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 0.5f, 0.0f, NULL, v);
    t.key_gamma = 3.0f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 0.5f, 0.0f, NULL, w);
    CHECK(alpha_of(w[0].argb) < alpha_of(v[0].argb), "a gamma above 1 crushes the mids (alpha %u vs %u)", (unsigned)alpha_of(w[0].argb), (unsigned)alpha_of(v[0].argb));

    /* length and size reach the vertices: a double size doubles the nozzle radius, a double length doubles the far ring's distance */
    jet_glow_defaults(&t);
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v);
    t.size = 2.0f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    near_r = sqrtf((w[0].xyz[0] - origin[0]) * (w[0].xyz[0] - origin[0]) + (w[0].xyz[1] - origin[1]) * (w[0].xyz[1] - origin[1]));
    CHECK(fabsf(near_r - 0.2f) < 1e-4f, "size 2 doubles the nozzle radius (got %f)", near_r);
    jet_glow_defaults(&t);
    t.length = 2.0f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    CHECK(fabsf(w[FAR_RING].xyz[2] - (origin[2] + 2.0f)) < 1e-4f, "length 2 doubles the far ring's distance");

    /* a NaN level or radius builds nothing, and never packs a NaN colour */
    jet_glow_defaults(&t);
    CHECK(jet_glow_build(&t, origin, axis, 1.0f, 0.1f, NAN, 0.0f, NULL, w) == 0, "a NaN level builds nothing");
    CHECK(jet_glow_build(&t, origin, axis, 1.0f, NAN, 1.0f, 0.0f, NULL, w) == 0, "a NaN radius builds nothing");

    /* the streak is a real tuner: on, it changes the rings; off (the default) it does not */
    jet_glow_defaults(&t);
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v);
    t.streak = 1.0f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    int changed = 0;
    for (int i = 0; i < JET_GLOW_VERTS; i++) if (w[i].argb != v[i].argb) changed = 1;
    CHECK(changed, "the streak tuner changes the vertices");

    /* 3 rings (her pick 2026-11-08, the plume fix): the middle ring's level is 0.5^softness (one libm powf per knob change), lower for a higher softness
     * (the fade starts nearer the nozzle); the far ring is dark for every softness; the middle ring sits on the straight cone */
    CHECK(JET_GLOW_RINGS == 3, "three rings: the nozzle (ax 0), the middle (ax 0.5), the far ring (ax 1)");
    CHECK(JET_GLOW_SUBMIT_VERTS == 52 && JET_GLOW_SUBMIT_VERTS <= JET_GLOW_MAX_VERTS, "two wrapped strips of 26: 52 sent, inside the 60 cap");
    jet_glow_defaults(&t);
    t.speed = 0.0f;   /* no shimmer: the levels are the curve's */
    unsigned last_mid = 256;
    for (float s = 0.5f; s <= 4.0f; s += 0.25f) {
        t.softness = s;
        jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
        const unsigned a_mid = alpha_of(w[MID_RING].argb);
        CHECK(a_mid < last_mid || a_mid == 0, "softness %g lowers the middle ring (%u, was %u)", (double)s, a_mid, last_mid);
        last_mid = a_mid;
        for (int i = FAR_RING; i < JET_GLOW_VERTS; i++) CHECK(w[i].argb == 0, "softness %g: far ring vertex %d is dark (0x%08x)", (double)s, i, (unsigned)w[i].argb);
    }
    t.softness = 2.3f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, w);
    {
        const float lvl0 = (float)alpha_of(w[0].argb) / (255.0f * t.opacity), lvl1 = (float)alpha_of(w[MID_RING].argb) / (255.0f * t.opacity);
        CHECK(lvl0 > JET_GLOW_DISC * 0.72f - 0.02f && lvl0 < JET_GLOW_DISC + 0.02f, "the nozzle ring is at the disc level 0.75 x the shimmer 0.72..1 (got %f)", (double)lvl0);
        CHECK(lvl1 < lvl0 * 0.5f, "softness 2.3: the middle ring is under half the nozzle's (%f vs %f): no solid white run", (double)lvl1, (double)lvl0);
        const float mid_r = sqrtf((w[MID_RING].xyz[0] - origin[0]) * (w[MID_RING].xyz[0] - origin[0]) + (w[MID_RING].xyz[1] - origin[1]) * (w[MID_RING].xyz[1] - origin[1]));
        CHECK(fabsf(mid_r - 0.1f * 0.805f) < 1e-4f && fabsf(w[MID_RING].xyz[2] - (origin[2] + 0.5f)) < 1e-4f, "the middle ring: half way, radius 0.805 of the nozzle's (got %f)", (double)mid_r);
    }

    /* the facing fade: seen end on, the whole plume fades; seen side on, the wall facing the eye stays, the silhouette goes */
    {
        jet_glow_defaults(&t);
        t.speed = 0.0f;
        const float end_on[3] = { origin[0], origin[1], origin[2] + 30.0f }, side_on[3] = { origin[0] + 30.0f, origin[1], origin[2] + 0.5f };
        jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v);
        jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, end_on, w);
        unsigned most = 0;
        for (int i = 0; i < JET_GLOW_VERTS; i++) if (alpha_of(w[i].argb) > most) most = alpha_of(w[i].argb);
        CHECK(most <= 2, "end on, every vertex fades to near nothing (brightest alpha %u)", most);
        jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, side_on, w);
        int facing = -1, edge = -1;   /* the nozzle-ring vertex whose normal points at the eye (+x), and one on the silhouette (+-y) */
        for (int i = 0; i < JET_GLOW_SIDES; i++) {
            const float nx = w[i].xyz[0] - origin[0], ny = w[i].xyz[1] - origin[1];
            if (nx > 0.099f) facing = i;
            if (fabsf(nx) < 1e-3f && ny > 0.0f) edge = i;
        }
        CHECK(facing >= 0 && edge >= 0, "the ring has a vertex facing +x and one on the silhouette");
        if (facing >= 0 && edge >= 0) {
            CHECK(alpha_of(w[facing].argb) + 3 >= alpha_of(v[facing].argb), "side on, the wall facing the eye keeps its level (%u vs %u)", alpha_of(w[facing].argb), alpha_of(v[facing].argb));
            CHECK(alpha_of(w[edge].argb) <= 2, "side on, the silhouette fades out (alpha %u): no hard paper edge", alpha_of(w[edge].argb));
        }
    }

    /* the strip order: band b zigzags ring b, ring b + 1 round the plume and closes on its first pair */
    for (unsigned b = 0; b + 1 < JET_GLOW_RINGS; b++) {
        CHECK(jet_glow_strip_index(b, 0) == b * JET_GLOW_SIDES && jet_glow_strip_index(b, 1) == (b + 1) * JET_GLOW_SIDES, "band %u starts on side 0 of its two rings", b);
        CHECK(jet_glow_strip_index(b, JET_GLOW_STRIP_VERTS - 2) == jet_glow_strip_index(b, 0) && jet_glow_strip_index(b, JET_GLOW_STRIP_VERTS - 1) == jet_glow_strip_index(b, 1), "band %u closes on its first pair", b);
        for (unsigned q = 0; q < JET_GLOW_STRIP_VERTS; q++) CHECK(jet_glow_strip_index(b, q) < JET_GLOW_VERTS, "band %u position %u inside the built vertices", b, q);
    }

    /* speed 0 holds the shimmer still: a different clock, the same colours */
    jet_glow_defaults(&t);
    t.speed = 0.0f;
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v);
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 7.3f, NULL, w);
    changed = 0;
    for (int i = 0; i < JET_GLOW_VERTS; i++) if (w[i].argb != v[i].argb) changed = 1;
    CHECK(!changed, "speed 0 holds the shimmer still");

    /* the shimmer moves at speed 1 */
    jet_glow_defaults(&t);
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.0f, NULL, v);
    jet_glow_build(&t, origin, axis, 1.0f, 0.1f, 1.0f, 0.4f, NULL, w);
    changed = 0;
    for (int i = 0; i < JET_GLOW_VERTS; i++) if (w[i].argb != v[i].argb) changed = 1;
    CHECK(changed, "the shimmer moves with the clock at speed 1");

    /* NaN in a tuner takes the default, never poisons the vertices */
    jet_glow_defaults(&t);
    t.opacity = NAN;
    CHECK(jet_glow_clamp(&t) == 0, "a NaN tuner is replaced, so clamp reports a change");
    jet_glow_defaults(&d);
    CHECK(t.opacity == d.opacity, "NaN opacity becomes the default");

    /* the gallery's knobs (gallery_ui.h GH_JG_ON .. GH_JG_SIZE) map onto the tune in order, and clamp */
    {
        /* on, opacity, core, size, length, softness, tint r g b, key gain, key gamma, streak, speed */
        const float k[JET_GLOW_KNOBS] = { 1.0f, 0.5f, 0.25f, 0.5f, 2.0f, 2.5f, 0.9f, 0.8f, 0.7f, 2.0f, 1.5f, 0.5f, 3.0f };
        jet_glow_from_knobs(&t, k);
        CHECK(t.on == 1 && t.opacity == 0.5f && t.core == 0.25f && t.size == 0.5f && t.length == 2.0f && t.softness == 2.5f, "knobs 0..5 map on / opacity / core / size / length / softness");
        CHECK(t.tint[0] == 0.9f && t.tint[1] == 0.8f && t.tint[2] == 0.7f, "knobs 6..8 map the tint");
        CHECK(t.key_gain == 2.0f && t.key_gamma == 1.5f && t.streak == 0.5f && t.speed == 3.0f, "knobs 9..12 map key gain / gamma / streak / shimmer");
        const float off[JET_GLOW_KNOBS] = { 0.0f, 0.85f, 0.6f, 1.0f, 1.0f, 1.6f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f };
        jet_glow_from_knobs(&t, off);
        CHECK(t.on == 0, "knob 0 at 0 turns the glow off");
        const float wild[JET_GLOW_KNOBS] = { 1.0f, 9.0f, 1.0f, 99.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
        jet_glow_from_knobs(&t, wild);
        CHECK(t.opacity == 1.0f && t.size == 4.0f && t.key_gain == 0.25f, "knobs out of range are clamped");
    }

    /* the on-screen cap */
    CHECK(fabsf(jet_glow_radius_cap(1.0f, 100.0f, 160.0f) - 1.0f) < 1e-6f, "a small glow keeps its radius");
    CHECK(fabsf(jet_glow_radius_cap(10.0f, 100.0f, 160.0f) - 1.6f) < 1e-5f, "a big glow is capped at 160 px");
    CHECK(fabsf(jet_glow_radius_cap(10.0f, 0.0f, 160.0f) - 10.0f) < 1e-6f, "no projection scale: unchanged");

    if (failures) {
        printf("jet_glow_test: %d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("jet_glow_test: ok (%d checks)\n", checks);
    return 0;
}
