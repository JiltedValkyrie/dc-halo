/* The needler's needle, the CE shape on the Dreamcast (Halo: DCE port; level.c draw_projectiles, draw_energy_shot, draw_energy_trail, draw_plasma_floor; host tests
 * tests/needle_shape_test.c and tests/energy_glow_test.c, built and run by tests/test_needle_shape.py and tests/test_energy_glow.py, which also pin the level.c glue as source text).
 * OpenCE draws a needle as its model weapons\needler\projectile: 0.180 wu long (the model's X), 0.0136 x 0.0194 wu section, oriented along its velocity
 * (items/projectiles.c:1021-1034), additive with shader `needler luminous` (white vertex colour, the map's own magenta), plus its contrail (effects/contrails.c, render/render_contrails.c:185-231).
 * The projectile has NO light: the needler's pink lights belong to the weapon. A stuck needle stays at the hit point (items/projectiles.c:1820-1866, velocity zeroed at :1831-1832)
 * and detonates 0.75 s later.
 * Port (DCE): the needle is the shared energy shot (energy_glow.h), drawn along its own axis: NEEDLE_LEN_WU long back along the flight direction, the core at the CE
 * half width NEEDLE_HALF_WU (at least ENERGY_CORE_MIN_PX on screen: DEPARTURE, at 10 wu the 0.0136 wu section is 0.62 px across on the 640x480 frame, focal 457 px), with
 * the pink halo, the tip glow and the flying contrail. A stuck needle keeps its last flight direction, since its velocity is zeroed. The floor light is the shared
 * plasma floor path, pink (ENERGY_NEEDLER_RGB). Vertex cost (energy_glow.h): core 4 + halo 4 = 8 per needle, + tip 4 = 12, + contrail 12 while it flies = 24. */
#ifndef DCE_NEEDLE_SHAPE_H
#define DCE_NEEDLE_SHAPE_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "weapon.h"   /* WPN_RENDER_MODEL: the needle's render class (weapon.h projectile render classes) */

#define NEEDLE_LEN_WU 0.18f          /* the model's long axis (its bounds, X): the body runs head to tail this far */
#define NEEDLE_HALF_WU 0.0068f       /* half of the 0.0136 wu section (the model's Y): the core's width in wu, before the pixel minimum (energy_glow.h) */

/* a projectile is drawn as a needle when it is a model projectile that does not explode (the draw chain's needle branch and the plasma floor's candidates) */
static inline int needle_candidate(unsigned render_class, float area_cutoff) { return render_class == WPN_RENDER_MODEL && area_cutoff <= 0.0f; }

/* the flight direction of a needle, unit length. In flight: along the velocity (items/projectiles.c:1021-1034). Stuck (the velocity is zeroed, :1831-1832): the last
 * flight direction the draw saw (`last`, kept by level.c per slot with the projectile's serial), else world +X (the model's long axis; a needle that sticks before any draw). */
static inline void needle_pick_dir(const float vel[3], int attached, const float last[3], int have_last, float out[3]) {
    const shz_vec3_t v = shz_vec3_init(vel[0], vel[1], vel[2]);
    if (!attached && shz_vec3_magnitude_sqr(v) > 1.0e-8f) {
        const shz_vec3_t n = shz_vec3_normalize(v);
        out[0] = n.x; out[1] = n.y; out[2] = n.z;
        return;
    }
    if (have_last) { out[0] = last[0]; out[1] = last[1]; out[2] = last[2]; return; }
    out[0] = 1.0f; out[1] = 0.0f; out[2] = 0.0f;
}

/* the body's tail: NEEDLE_LEN_WU behind the head, against the flight direction `dir` (unit) */
static inline void needle_tail(const float head[3], const float dir[3], float tail[3]) {
    const shz_vec3_t t = shz_vec3_sub(shz_vec3_init(head[0], head[1], head[2]), shz_vec3_scale(shz_vec3_init(dir[0], dir[1], dir[2]), NEEDLE_LEN_WU));
    tail[0] = t.x; tail[1] = t.y; tail[2] = t.z;
}

#endif
