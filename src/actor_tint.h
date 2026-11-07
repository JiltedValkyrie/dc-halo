/* The colour of a tinted additive shader on an actor (weapons.bin v8 wpn_tint_t; docs/archive/feature/ENEMY_BEHAVIOUR.md "Jackal shield colour, P2"). Portable,
 * host tested by tests/actor_tint_test.c (tests/test_actor_tint.py).
 *
 * OpenCE, CONFIRMED:
 *   - objects/objects.c:5456-5507 object_compute_function_values: the unit function (here "one" scaled by its input) -> transition_function_evaluate
 *     (math/periodic_functions.c:287-334 over the :356-400 tables: linear, x^0.5, x^0.25, x^2, x^4, (sin(x pi - pi/2) + 1) / 2) -> x `scale by` ->
 *     the bounds: scale to fit, or clip (an output at or under lower + _real_epsilon is the lower bound) and, for clip and normalize, (out - lower) / range.
 *   - rasterizer/xbox/rasterizer_xbox_transparent_geometry.c:2328-2384: constant colour 0 = lerp(lower, upper, f), its rgb x the change colour [source - 1].
 *   - shader_transparent_generic_preprocessor.c:560: constant colour 1 = the stage's color1. The exporter keeps a stage only when its combiner is
 *     A = 1 - constant alpha 0, B = constant colour 0, C = constant alpha 0, D = constant colour 1, sum: (1 - c0.a) x c0.rgb + c0.a x c1.rgb.
 * Dreamcast: the result is the part's flat vertex colour (the additive pass over its map, as the port draws any additive part); the other stages
 * (the second noise map, the mask, the view-angle fade of vertex colour 1) are not modelled. The transition is evaluated exactly, not from OpenCE's
 * 256-entry byte table (a difference under 1/255). Math: SH4ZAM (shz_sqrtf, shz_cosf, shz_lerpf, shz_fabsf); the rgb <-> hsv conversions and the id hash
 * are hand-written (SH4ZAM has no equivalent). */
#ifndef HALO_ACTOR_TINT_H
#define HALO_ACTOR_TINT_H

#include <sh4zam/shz_sh4zam.h>
#include "weapon.h"

#define ACTOR_TINT_EPSILON 0.0001f   /* math/real_math.h:17 _real_epsilon */

static inline float actor_tint_transition(unsigned map, float x) {
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    switch (map) {
    case 1: return shz_sqrtf(x);                          /* early */
    case 2: return shz_sqrtf(shz_sqrtf(x));               /* very early */
    case 3: return x * x;                                 /* late */
    case 4: { const float q = x * x; return q * q; }      /* very late */
    case 5: return (1.0f - shz_cosf(x * 3.1415927f)) * 0.5f;   /* cosine: (sin(x pi - pi/2) + 1) / 2 */
    default: return x;                                    /* linear */
    }
}

/* The stage's function value f for this input (0..1: recent damage, or vitality as a fraction). */
static inline float actor_tint_function(const wpn_tint_t *t, float input) {
    if (t->input == WPN_TINT_IN_CONSTANT) return 1.0f;   /* the stage's own function, "one" */
    float out = actor_tint_transition(t->map, input);    /* periodic "one" x the input */
    if (t->fn_scale > 0.0f) out *= t->fn_scale;
    if (t->bounds == WPN_TINT_BOUNDS_FIT) return out * (t->fn_upper - t->fn_lower) + t->fn_lower;
    if (t->fn_lower + ACTOR_TINT_EPSILON >= out) out = t->fn_lower;
    if (out > t->fn_upper) out = t->fn_upper;
    if (t->bounds == WPN_TINT_BOUNDS_NORMALIZE) {
        const float range = t->fn_upper - t->fn_lower;
        out = range > 0.0f ? (out - t->fn_lower) / range : 0.0f;
    }
    return out;
}

/* rgb (0..1) of the tinted part: change_color is the variant's rgb888 of the row's source. */
static inline void actor_tint_colour(const wpn_tint_t *t, const uint8_t change_color[3], float input, float rgb[3]) {
    const float f = actor_tint_function(t, input);
    const float a = shz_lerpf(t->lower[0], t->upper[0], f);
    for (int c = 0; c < 3; c++) {
        const float c0 = shz_lerpf(t->lower[1 + c], t->upper[1 + c], f) * (float)change_color[c] * (1.0f / 255.0f);
        const float v = shz_lerpf(c0, t->color1[1 + c], a);
        rgb[c] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
}

/* ---- Change colours (weapons.bin v9 palettes; docs/archive/feature/ENEMY_BEHAVIOUR.md "Change colours, step 1") ----
 * OpenCE, CONFIRMED: objects.c:3121-3175 object_choose_random_change_colors walks the unit's permutations and takes the first whose weight is at
 * least the object's weight value, then interpolates between its bounds (rgb_colors_interpolate with the HSV bit, bitmap_utilities.c:2683-2749 over
 * :2456-2600's conversions); actors.c:2415-2437 replaces a colour the actv sets with an HSV point between the actv's bounds. Dreamcast: both random
 * values come from the actor's persistent id (objects.c hashes the spawn position, actors.c draws the global random seed), so an actor, its
 * checkpoint copy and its body keep one colour. */
static inline void actor_rgb_to_hsv(const float c[3], float hsv[3]) {
    const float v = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
    const float mn = c[0] < c[1] ? (c[0] < c[2] ? c[0] : c[2]) : (c[1] < c[2] ? c[1] : c[2]);
    const float d = v - mn;
    hsv[2] = v;
    hsv[1] = v == 0.0f ? 0.0f : d / v;
    if (hsv[1] == 0.0f) { hsv[0] = 0.0f; return; }
    float h = c[0] == v ? (c[1] - c[2]) / d : c[1] == v ? (c[2] - c[0]) / d + 2.0f : (c[0] - c[1]) / d + 4.0f;
    h *= 1.0f / 6.0f;
    hsv[0] = h < 0.0f ? h + 1.0f : h;
}

static inline void actor_hsv_to_rgb(const float hsv[3], float c[3]) {
    const float s = hsv[1], v = hsv[2];
    if (s == 0.0f) { c[0] = c[1] = c[2] = v; return; }
    float h = hsv[0] * 6.0f;
    int sector = (int)h;
    if ((float)sector > h) sector--;
    h -= (float)sector;
    const float p = (1.0f - s) * v, q = (1.0f - h * s) * v, t = (1.0f - (1.0f - h) * s) * v;
    switch (sector) {
    case 0: c[0] = v; c[1] = t; c[2] = p; break;
    case 1: c[0] = q; c[1] = v; c[2] = p; break;
    case 2: c[0] = p; c[1] = v; c[2] = t; break;
    case 3: c[0] = p; c[1] = q; c[2] = v; break;
    case 4: c[0] = t; c[1] = p; c[2] = v; break;
    default: c[0] = v; c[1] = p; c[2] = q; break;
    }
}

/* rgb_colors_interpolate with the HSV bit (the hue takes the short way round). */
static inline void actor_hsv_lerp(const uint8_t lower[3], const uint8_t upper[3], float f, float out[3]) {
    float lo[3], hi[3], a[3], b[3];
    for (int k = 0; k < 3; k++) { lo[k] = (float)lower[k] * (1.0f / 255.0f); hi[k] = (float)upper[k] * (1.0f / 255.0f); }
    actor_rgb_to_hsv(lo, a);
    actor_rgb_to_hsv(hi, b);
    if (shz_fabsf(a[0] - b[0]) > 0.5f) { if (a[0] < b[0]) a[0] += 1.0f; else b[0] += 1.0f; }
    float h[3] = { shz_lerpf(a[0], b[0], f), shz_lerpf(a[1], b[1], f), shz_lerpf(a[2], b[2], f) };
    if (h[0] > 1.0f) h[0] -= 1.0f;
    actor_hsv_to_rgb(h, out);
    for (int k = 0; k < 3; k++) out[k] = out[k] < 0.0f ? 0.0f : out[k] > 1.0f ? 1.0f : out[k];
}

/* Two values in [0, 1) from the actor's id and the change colour index (a 32 bit mix, not OpenCE's position hash). */
static inline float actor_hash01(uint32_t x) {
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

/* Which of the rows (count of them) the object picks: the first permutation whose weight is at least its weight value. */
static inline unsigned actor_change_row(const wpn_palette_t *rows, unsigned count, uint32_t id, unsigned index) {
    const float weight = actor_hash01(id * 2654435761u + index * 0x9E3779B9u);
    unsigned k = 0;
    while (k + 1 < count && weight * 65535.0f > (float)rows[k].weight) k++;
    return k;
}

/* The object's change colour from its palette rows (count of them, first at rows): white without rows (objects.c:1277). */
static inline void actor_change_colour(const wpn_palette_t *rows, unsigned count, uint32_t id, unsigned index, float rgb[3]) {
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    if (!rows || !count) return;
    const unsigned k = actor_change_row(rows, count, id, index);
    actor_hsv_lerp(rows[k].lower, rows[k].upper, actor_hash01((id ^ 0x5BD1E995u) + index * 0x632BE5ABu), rgb);
}

#endif
