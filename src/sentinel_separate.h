/* #387 (hardware report: sentinels inside each other): the campaign's and FIREFIGHT's sentinels keep apart from each other. OpenCE: the sentinel biped is flying + pill centered + spherical
 * with `passes_through_bipeds` NOT set (units/biped_definitions.h:25-37; the d40 / c10 / c20 / c40 `characters\sentinel\sentinel` biped flags 28), so bipeds.c:1150-1155 collides it with every
 * biped (`_collision_test_for_bipeds_living_flags`) through the same collision_move_pill as a walker; the monitor (flags 60) passes through. 74 pairs of the shipped maps' sentinel starting
 * locations lie closer than two radii (c20 11, c40 57 in e59_b, d40 6; tools/assets scenario read, docs memo_387): OpenCE's physics pushes them apart on the first ticks, the port never did.
 * Portable and host tested (tests/sentinel_separate_test.c): level.c firefight_separate sums these pushes over the sentinel pairs and sweeps each sentinel's move with coll_trace. The push is
 * the walkers' own rule (level.c FF_SEP_STEP: half the overlap a pair, at most SENSEP_STEP a frame) in 3D, the sentinel being a sphere. */
#ifndef DCE_SENTINEL_SEPARATE_H
#define DCE_SENTINEL_SEPARATE_H

#include <math.h>
#include "sh4zam/shz_sh4zam.h"

#define SENSEP_STEP 0.05f   /* level.c FF_SEP_STEP */
#define SENSEP_SLOP 0.01f   /* an overlap this small is left (the halving push only approaches contact: no endless shuffle, no sweep for a hair) */
#ifndef SENSEP_SWEEPS
#define SENSEP_SWEEPS 8u    /* sentinel sweeps (coll_trace) a frame at most */
#endif

/* 1 and the push of `a` (b takes the opposite) when the two spheres overlap; `salt` makes the direction of two bodies on one spot repeatable. */
static inline int sensep_pair(const float a[3], float ra, const float b[3], float rb, unsigned salt, float out[3]) {
    const shz_vec3_t d = shz_vec3_init(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    const float reach = ra + rb, d2 = shz_vec3_magnitude_sqr(d);
    if (d2 >= (reach - SENSEP_SLOP) * (reach - SENSEP_SLOP)) return 0;
    shz_vec3_t dir;
    if (d2 > 1.0e-6f) dir = shz_vec3_scale(d, shz_inv_sqrtf(d2));
    else { const shz_sincos_t sc = shz_sincosf((float)salt * 0.9f); dir = shz_vec3_init(sc.cos, sc.sin, 0.0f); }   /* one spot: a repeatable direction, in the plane */
    float push = (reach - (d2 > 1.0e-6f ? shz_sqrtf(d2) : 0.0f)) * 0.5f;
    push = shz_fminf(push, SENSEP_STEP);
    out[0] = dir.x * push; out[1] = dir.y * push; out[2] = dir.z * push;
    return 1;
}

/* the summed push of one body, at most SENSEP_STEP long */
static inline void sensep_cap(float v[3]) {
    const float l2 = shz_vec3_magnitude_sqr(shz_vec3_init(v[0], v[1], v[2]));
    if (l2 > SENSEP_STEP * SENSEP_STEP) { const float k = SENSEP_STEP * shz_inv_sqrtf(l2); v[0] *= k; v[1] *= k; v[2] *= k; }
}

#endif
