/* The chrome picture of the cheap metal reflection (src/matcap.h). */
#include "matcap.h"

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define MATCAP_RIM 0.36f   /* the disc's edge and outside: one colour, so a uv chord across the singular rim stays flat */

void matcap_direction(float x, float y, float r[3]) {
    float rho2 = shz_vec2_magnitude_sqr(shz_vec2_init(x, y));
    float s = rho2 < 1.0f ? shz_sqrtf(1.0f - rho2) : 0.0f;   /* the ball's normal (x, y, -s) faces the camera; the view ray is +z */
    r[0] = 2.0f * s * x;
    r[1] = 2.0f * s * y;
    r[2] = 2.0f * rho2 - 1.0f;
}

/* A chrome: the sky brightest at the horizon and deeper overhead, the ground darkest just under the horizon and lighter below (the hard step is
 * the chrome look), a thin bright line on the horizon, a hot spot up and left on the camera side, a weaker kicker low and right behind. Grey:
 * the shader's tint colours it. */
float matcap_shade(const float r[3]) {
    static const float hot[3] = { -0.3517f, 0.5527f, -0.7556f }, kick[3] = { 0.6998f, -0.1500f, -0.6998f };   /* unit */
    shz_vec3_t v = shz_vec3_init(r[0], r[1], r[2]);
    float y = r[1];
    float g = y >= 0.0f ? 0.78f - 0.30f * y : 0.16f - 0.24f * y;
    float line = shz_expf(-(y * y) * (1.0f / (0.045f * 0.045f)));
    g += (y >= 0.0f ? 0.30f : 0.12f) * line;
    float h = shz_vec3_dot(v, shz_vec3_init(hot[0], hot[1], hot[2]));
    if (h > 0.0f)
        g += 0.55f * shz_powf(h, 40.0f);
    float kk = shz_vec3_dot(v, shz_vec3_init(kick[0], kick[1], kick[2]));
    if (kk > 0.0f)
        g += 0.12f * shz_powf(kk, 6.0f);
    return shz_saturatef(g);
}

void matcap_texture(uint16_t *out, unsigned side) {
    float inv_half = 2.0f * shz_invf((float)side);
    for (unsigned j = 0; j < side; j++)
        for (unsigned i = 0; i < side; i++) {
            float x = ((float)i + 0.5f) * inv_half - 1.0f, y = 1.0f - ((float)j + 0.5f) * inv_half;
            float rho = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(x, y))), g = MATCAP_RIM;
            if (rho < 1.0f) {
                float r[3];
                matcap_direction(x, y, r);
                g = shz_lerpf(matcap_shade(r), MATCAP_RIM, shz_smoothstepf_safe(rho, 0.80f, 0.92f));
            }
            unsigned rb = (unsigned)(g * 31.0f + 0.5f), g6 = (unsigned)(g * 63.0f + 0.5f);
            out[j * side + i] = (uint16_t)(rb << 11 | g6 << 5 | rb);
        }
}
