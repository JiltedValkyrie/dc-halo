/* The biped aiming screen (Halo: DCE DEPARTURE for FIREFIGHT; the overlay itself is OpenCE's). Portable, host tested by tests/aim_screen_test.c.
 *
 * OpenCE units.c unit_preprocess_node_orientations (:11481-11556): an armed biped (not a vehicle seat, no overlay action running, states other than hard ping .. resurrect, units.c
 * unit_animation_aiming_screen :9990) gets the weapon class' aiming screen laid over its pose: aiming_still on the idle, turn, airborne and landing states, aiming_moving on the move and slide
 * states (unit_animation_state_get_aiming_screen_index :10051-10090; class animation slots 25 / 26). aiming_screen_apply (models/model_animations.c:1756-1866) picks the cell of the
 * (negative + positive yaw frames + 1) x (negative + positive pitch frames + 1) grid from the aiming vector in the unit's own frame: units.c:11556-11571 inverse transforms unit.aiming_vector by
 * the object's forward / left / up matrix and euler_angles2d_from_vector3d (math/real_math.c:2474: yaw = atan2(j, i), pitch = atan2(k, sqrt(i*i + j*j)); yaw positive to the LEFT, pitch positive
 * UP). The class' animation_aiming_screen_bounds (model_animation_definitions.h:115) are the frame counts and radians per frame; negative = right yaw / down pitch. Without it the arms keep the
 * base clip: the rifle stays at the hip. The four-frame blend itself is anim.c anim_orient_overlay_grid (9c AIM, shared with the vehicle turrets). */
#ifndef DCE_AIM_SCREEN_H
#define DCE_AIM_SCREEN_H

#include <stdint.h>
#include "anim.h"
#include <sh4zam/shz_sh4zam.h>

typedef struct { int16_t frame[4]; float yaw_fraction, pitch_fraction; } aimscr_cell_t;

/* model_animations.c:1810-1825: frame = angle / delta (the delta of the side the angle is on), (short) truncation, a negative fraction moves to the cell before, clamped to the outer cells. */
static inline void aimscr_axis(float angle, float neg_delta, float pos_delta, int neg, int pos, int *index, float *fraction) {
    const float delta = angle < 0.0f ? neg_delta : pos_delta;
    const float frame = delta == 0.0f ? 0.0f : angle * shz_invf(delta);
    int i = (int)frame;
    float f = frame - (float)i;
    if (f < 0.0f) { f += 1.0f; i--; }
    if (i >= pos) { i = pos - 1; f = 1.0f; }
    if (i < -neg) { i = -neg; f = 0.0f; }
    *index = i + neg;
    *fraction = f;
}

/* The cell of the grid at (yaw, pitch) relative to the body (radians, yaw left positive, pitch up positive): the four frames (yaw + pitch * width, +1 yaw, +1 pitch, both) and the two fractions,
 * aiming_screen_apply :1849-1856. 0: outside the grid (nothing is applied). */
static inline int aimscr_cell(const anim_aim_t *a, float yaw, float pitch, aimscr_cell_t *out) {
    const int width = a->yaw_neg + a->yaw_pos + 1, height = a->pitch_neg + a->pitch_pos + 1;
    int yi, pi;
    float yf, pf;
    aimscr_axis(yaw, a->yaw_neg_delta, a->yaw_pos_delta, a->yaw_neg, a->yaw_pos, &yi, &yf);
    aimscr_axis(pitch, a->pitch_neg_delta, a->pitch_pos_delta, a->pitch_neg, a->pitch_pos, &pi, &pf);
    if (pi < 0 || pi >= height || yi < 0 || yi >= width) return 0;
    const int ny = yi + 1 == width ? yi : yi + 1, np = pi + 1 == height ? pi : pi + 1;
    out->frame[0] = (int16_t)(yi + pi * width);
    out->frame[1] = (int16_t)(ny + pi * width);
    out->frame[2] = (int16_t)(yi + np * width);
    out->frame[3] = (int16_t)(ny + np * width);
    out->yaw_fraction = yf;
    out->pitch_fraction = pf;
    return 1;
}

/* The aiming vector (world, any length but not zero) in the body's frame: forward (cos yaw, sin yaw, 0), left (-sin yaw, cos yaw, 0), up (0, 0, 1) (the matrix of units.c:11556-11563:
 * left = up x forward). SH4ZAM atan2 and sqrt (sqrt is safe at zero). A zero vector gives 0, 0. */
static inline void aimscr_angles(float body_yaw, const float aim[3], float *yaw, float *pitch) {
    const shz_sincos_t sc = shz_sincosf(body_yaw);
    const float fwd = aim[0] * sc.cos + aim[1] * sc.sin, left = -aim[0] * sc.sin + aim[1] * sc.cos;
    const float flat = shz_vec2_magnitude(shz_vec2_init(fwd, left));
    if (flat < 1e-6f && aim[2] * aim[2] < 1e-12f) { *yaw = *pitch = 0.0f; return; }
    *yaw = flat < 1e-6f ? 0.0f : shz_atan2f(left, fwd);
    *pitch = shz_atan2f(aim[2], flat);
}

#endif
