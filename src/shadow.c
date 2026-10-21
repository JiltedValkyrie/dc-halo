/* Object shadows (src/shadow.h for the OpenCE trace and the Dreamcast adaptation). */
#include "shadow.h"

#include <sh4zam/shz_sh4zam.h>

float shadow_intensity(float diameter_px, const float shadow_color[3], float camo) {
    float darkness = 1.0f - (shadow_color[0] * 0.299f + shadow_color[1] * 0.587f + shadow_color[2] * 0.114f);
    if (!(diameter_px > SHADOW_MIN_PIXELS) || !(darkness > SHADOW_MIN_DARKNESS))
        return 0.0f;
    float size = shz_saturatef((diameter_px - SHADOW_MIN_PIXELS) * 0.06666667f);
    float dark = shz_saturatef((darkness - SHADOW_MIN_DARKNESS) * 9.0909081f);
    return size * dark * (1.0f - shz_saturatef(camo));
}

uint32_t shadow_argb(const float shadow_color[3], float intensity) {
    uint32_t argb = 0xff000000u;
    float k = shz_saturatef(intensity);
    for (int c = 0; c < 3; c++) {
        float v = (1.0f - shz_saturatef(shadow_color[c])) * k;
        argb |= (uint32_t)(v * 255.0f + 0.5f) << (16 - 8 * c);
    }
    return argb;
}

void shadow_disc_texture(uint16_t *out, unsigned side) {
    float half = 0.5f * (float)side, inv_half = shz_invf(half);
    for (unsigned y = 0; y < side; y++)
        for (unsigned x = 0; x < side; x++) {
            float dx = ((float)x + 0.5f - half) * inv_half, dy = ((float)y + 0.5f - half) * inv_half;
            float r = shz_sqrtf(dx * dx + dy * dy);
            float v = 1.0f - shz_smoothstepf_safe(r, 0.2f, 1.0f);   /* a soft round blob feathered over most of its radius (the user's ruling 2026-10-21); a blurred silhouette (rasterizer_shadow_convolve) stands in */
            unsigned g6 = (unsigned)(v * 63.0f + 0.5f), rb = (unsigned)(v * 31.0f + 0.5f);
            out[y * side + x] = (uint16_t)(rb << 11 | g6 << 5 | rb);
        }
}

void shadow_box_texture(uint16_t *out, unsigned side) {
    float half = 0.5f * (float)side, inv_half = shz_invf(half);
    for (unsigned y = 0; y < side; y++)
        for (unsigned x = 0; x < side; x++) {
            float dx = ((float)x + 0.5f - half) * inv_half, dy = ((float)y + 0.5f - half) * inv_half;
            float d2 = dx * dx, e2 = dy * dy;
            float r = shz_sqrtf(shz_sqrtf(d2 * d2 + e2 * e2));   /* the superellipse norm (|dx|^4 + |dy|^4)^(1/4): a box with round corners */
            float v = 1.0f - shz_smoothstepf_safe(r, SHADOW_BOX_CORE, 1.0f);
            unsigned g6 = (unsigned)(v * 63.0f + 0.5f), rb = (unsigned)(v * 31.0f + 0.5f);
            out[y * side + x] = (uint16_t)(rb << 11 | g6 << 5 | rb);
        }
}

void shadow_ray(const shadow_caster_t *c, float end[3]) {
    for (int k = 0; k < 3; k++)
        end[k] = c->centre[k] + c->dir[k] * SHADOW_REACH * c->radius;
}

float shadow_quad(const shadow_caster_t *c, const float point[3], const float normal[3], float fraction, float quad[4][3]) {
    shz_vec3_t s = shz_vec3_init(c->dir[0], c->dir[1], c->dir[2]), n = shz_vec3_init(normal[0], normal[1], normal[2]);
    float facing = -shz_vec3_dot(s, n);   /* the normal faces the caster, the shadow vector travels into the surface */
    if (!(facing > SHADOW_MIN_FACING))
        return 0.0f;
    float along = fraction * SHADOW_REACH * c->radius;   /* distance from the centre to the hit, along the shadow vector */
    float fade = shz_saturatef((SHADOW_REACH * c->radius - along) / ((SHADOW_REACH - SHADOW_FULL) * c->radius));
    if (fade <= 0.0f)
        return 0.0f;
    shz_vec3_t p = shz_vec3_add(shz_vec3_init(point[0], point[1], point[2]), shz_vec3_scale(n, SHADOW_LIFT));
    shz_vec3_t ax = shz_vec3_init(c->axis_x[0], c->axis_x[1], c->axis_x[2]), ay = shz_vec3_init(c->axis_y[0], c->axis_y[1], c->axis_y[2]);
    shz_vec3_t centre = shz_vec3_init(c->centre[0], c->centre[1], c->centre[2]);
    float inv = shz_invf(facing);
    for (int k = 0; k < 4; k++) {   /* TL, TR, BL, BR: the footprint corner, then along s onto the lifted plane */
        float sx = (k & 1) ? 1.0f : -1.0f, sy = (k & 2) ? -1.0f : 1.0f;
        shz_vec3_t q = shz_vec3_add(centre, shz_vec3_add(shz_vec3_scale(ax, sx), shz_vec3_scale(ay, sy)));
        float t = shz_vec3_dot(shz_vec3_sub(q, p), n) * inv;   /* (q - p) . n / -(s . n) */
        shz_vec3_t r = shz_vec3_add(q, shz_vec3_scale(s, t));
        quad[k][0] = r.x; quad[k][1] = r.y; quad[k][2] = r.z;
    }
    return fade;
}
