/* A Halo 2 arena's kill boxes: rows of its mpgame file (export_netgame_h2.kill_rows).
 * A box sits in its own frame: a point is inside when its coordinates along forward, left and
 * up are all between 0 and the extent. Each body is tested against one box a tick, at its
 * centre. Halo 2 decomp: unknown_11c380.cpp function_11c470, unknown_1eb8a0.cpp 661-684. */
#ifndef MP_KILL_H
#define MP_KILL_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

/* The body's centre over its feet: the Spartan render model's node 0 (pelvis) in its bind pose. */
#define MP_KILL_CENTRE_Z 0.3944f

typedef struct {
    float origin[3];
    float forward[3];
    float left[3];
    float up[3];
    float extent[3];
} mp_kill_box_t;
_Static_assert(sizeof(mp_kill_box_t) == 60, "mpgame.bin kill row (export_netgame.py KILL)");

static inline float mp_kill_along(const float axis[3], shz_vec3_t d) {
    return shz_vec3_dot(d, shz_vec3_init(axis[0], axis[1], axis[2]));
}

/* Whether point p is inside box k: open at every face, as Halo 2 tests it. */
static inline int mp_kill_box_holds(const mp_kill_box_t *k, const float p[3]) {
    const shz_vec3_t o = shz_vec3_init(k->origin[0], k->origin[1], k->origin[2]);
    const shz_vec3_t d = shz_vec3_sub(shz_vec3_init(p[0], p[1], p[2]), o);
    const float x = mp_kill_along(k->forward, d);
    const float y = mp_kill_along(k->left, d);
    const float z = mp_kill_along(k->up, d);
    const int above = x > 0.0f && y > 0.0f && z > 0.0f;
    return above && x < k->extent[0] && y < k->extent[1] && z < k->extent[2];
}

/* The box body `index` is tested against at `tick`: (tick + index) mod count. */
static inline unsigned mp_kill_box_due(uint32_t tick, unsigned index, unsigned count) {
    return (unsigned)((tick + index) % count);
}

#endif
