/* Crowd swarm step (her perf order 2026-11-15 via Lead, campaign only; Halo: DCE DEPARTURE for performance: OpenCE walks every biped through collision_move_pill, bipeds.c
 * biped_update_physics :2371 -> :2633). With many Flood popcorn forms awake, level.c moves an infection / carrier form with point rays instead of the mover: one ray along the walk at
 * step height (a lip under it is stepped by the ground ray), a slide along the face it hits, then one ray down for the floor. Portable (no KOS), host tested by
 * tests/test_swarm_move.py. The run-over (the hull's push and the pop) never comes here. */
#ifndef SWARM_MOVE_H
#define SWARM_MOVE_H

#include <sh4zam/shz_sh4zam.h>
#include "finite_f32.h"

#define SWARM_LIFT 0.25f     /* wu over the feet: the walk ray's height (a lower lip is stepped) */
#define SWARM_DROP 0.5f      /* wu under the feet the floor ray looks: deeper, the full mover takes the step (a fall) */
#define SWARM_FLOOR_K 0.5f   /* n.z of a floor; steeper is a wall to the floor ray and the full mover takes the step */

/* One ray: 1 and the hit's fraction and normal (facing the ray) when it hits. */
typedef int (*swarm_ray_fn)(void *ctx, const float a[3], const float b[3], float *fraction, float normal[3]);

/* The horizontal walk of `len` along unit `dir` from `from`, the body `radius` short of a face along the walk (a face met at an angle lets the body in by up to
 * radius x (1 - cos), 0.06 wu at 45 deg for a 0.2 wu form). Returns the share walked. */
static __attribute__((noinline)) float swarm_ray_walk(const float from[3], shz_vec2_t dir, float len, float radius, swarm_ray_fn ray, void *ctx, float normal[3]) {
    const float a[3] = { from[0], from[1], from[2] + SWARM_LIFT }, b[3] = { a[0] + dir.x * (len + radius), a[1] + dir.y * (len + radius), a[2] };
    float f = 1.0f;
    if (!ray(ctx, a, b, &f, normal)) return len;
    const float free_len = f * (len + radius) - radius;
    return free_len > 0.0f ? (free_len < len ? free_len : len) : 0.0f;
}

/* pos = feet, moved in place by the walk delta (xy; delta[2] is ignored, the floor sets z). Returns 0 walked free, 1 blocked (slid or stopped), -1 no floor within SWARM_DROP or the
 * floor is steeper than SWARM_FLOOR_K: pos is unchanged and the caller walks the step through the full mover. */
static inline int swarm_step(float pos[3], const float delta[3], float radius, swarm_ray_fn ray, void *ctx) {
    const float len = shz_vec2_magnitude(shz_vec2_init(delta[0], delta[1]));
    if (!finite_f32(len) || len <= 1.0e-5f) return 0;   /* a NaN or an infinity: no move (bit test: -ffast-math folds a NaN compare) */
    const shz_vec2_t dir = shz_vec2_scale(shz_vec2_init(delta[0], delta[1]), shz_invf(len));
    float n[3] = { 0, 0, 1 }, p[3] = { pos[0], pos[1], pos[2] };
    int blocked = 0;
    float walked = swarm_ray_walk(p, dir, len, radius, ray, ctx, n);
    p[0] += dir.x * walked; p[1] += dir.y * walked;
    if (walked < len) {   /* slide the rest along the face (its horizontal part), once */
        blocked = 1;
        shz_vec2_t hn = shz_vec2_init(n[0], n[1]);
        const float hl = shz_vec2_magnitude(hn);
        if (hl > 1.0e-4f) {
            hn = shz_vec2_scale(hn, shz_invf(hl));
            shz_vec2_t s = shz_vec2_sub(dir, shz_vec2_scale(hn, shz_vec2_dot(dir, hn)));
            const float sl = shz_vec2_magnitude(s), rest = (len - walked) * sl;
            if (sl > 1.0e-3f && rest > 1.0e-4f) {
                s = shz_vec2_scale(s, shz_invf(sl));
                float n2[3];
                const float more = swarm_ray_walk(p, s, rest, radius, ray, ctx, n2);
                p[0] += s.x * more; p[1] += s.y * more;
            }
        }
    }
    const float up[3] = { p[0], p[1], pos[2] + SWARM_LIFT }, down[3] = { p[0], p[1], pos[2] - SWARM_DROP };
    float f = 1.0f, fn[3] = { 0, 0, 1 };
    if (!ray(ctx, up, down, &f, fn) || fn[2] < SWARM_FLOOR_K) return -1;
    pos[0] = p[0]; pos[1] = p[1]; pos[2] = up[2] + (down[2] - up[2]) * f;
    return blocked;
}

#endif
