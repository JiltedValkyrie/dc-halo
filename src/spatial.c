#include <sh4zam/shz_sh4zam.h>
#include "spatial.h"
#include "dce_mem.h"

#define PAN_SCALE 0.75f   /* port/linux/src/dsound_sdl.c spatialize: pan *= 0.75 */

/* out of line: sh-elf-gcc ices on long chains of shz_vec3 temporaries in one function */
float __attribute__((noinline)) spatial_gains(const float eye[3], const float forward[3], const float right[3], const float point[3], float minimum, float *fade, int *pan) {
    shz_vec3_t rel = shz_vec3_sub(shz_vec3_init(point[0], point[1], point[2]), shz_vec3_init(eye[0], eye[1], eye[2]));
    float d2 = shz_vec3_dot(rel, rel);
    float d = d2 > 1e-12f ? d2 * shz_inv_sqrtf(d2) : 0.0f;
    *fade = d > minimum ? minimum * shz_invf(d) : 1.0f;
    float side = shz_vec3_dot(rel, shz_vec3_init(right[0], right[1], right[2]));
    float ahead = shz_vec3_dot(rel, shz_vec3_init(forward[0], forward[1], forward[2]));
    float h2 = shz_vec2_magnitude_sqr(shz_vec2_init(side, ahead));
    float pn = h2 > 1e-8f ? side * shz_inv_sqrtf(h2) : 0.0f;
    if (d < minimum) pn *= d * shz_invf(minimum);
    pn *= PAN_SCALE;
    int v = 128 + (int)(pn * 127.0f + (pn >= 0 ? 0.5f : -0.5f));
    *pan = v < 0 ? 0 : v > 255 ? 255 : v;
    return d;
}
