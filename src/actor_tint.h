/* The colour of a tinted additive shader on an actor (weapons.bin v8 wpn_tint_t; docs/ENEMY_BEHAVIOUR.md "Jackal shield colour, P2"). Portable,
 * host tested by tests/actor_tint_test.c (tests/test_actor_tint.py).
 *
 * OpenCE, CONFIRMED:
 *   - objects/objects.c:5154-5289 object_compute_function_values: the unit function (here "one" scaled by its input) -> transition_function_evaluate
 *     (math/periodic_functions.c:283-330 over the :356-400 tables: linear, x^0.5, x^0.25, x^2, x^4, (sin(x pi - pi/2) + 1) / 2) -> x `scale by` ->
 *     the bounds: scale to fit, or clip (an output at or under lower + _real_epsilon is the lower bound) and, for clip and normalize, (out - lower) / range.
 *   - rasterizer/xbox/rasterizer_xbox_transparent_geometry.c:2328-2378: constant colour 0 = lerp(lower, upper, f), its rgb x the change colour [source - 1].
 *   - shader_transparent_generic_preprocessor.c:560: constant colour 1 = the stage's color1. The exporter keeps a stage only when its combiner is
 *     A = 1 - constant alpha 0, B = constant colour 0, C = constant alpha 0, D = constant colour 1, sum: (1 - c0.a) x c0.rgb + c0.a x c1.rgb.
 * Dreamcast: the result is the part's flat vertex colour (the additive pass over its map, as the port draws any additive part); the other stages
 * (the second noise map, the mask, the view-angle fade of vertex colour 1) are not modelled. The transition is evaluated exactly, not from OpenCE's
 * 256-entry byte table (a difference under 1/255). Math: SH4ZAM (shz_sqrtf, shz_cosf). */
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
    const float a = t->lower[0] + (t->upper[0] - t->lower[0]) * f;
    for (int c = 0; c < 3; c++) {
        const float c0 = (t->lower[1 + c] + (t->upper[1 + c] - t->lower[1 + c]) * f) * (float)change_color[c] * (1.0f / 255.0f);
        const float v = (1.0f - a) * c0 + a * t->color1[1 + c];
        rgb[c] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
}

#endif
