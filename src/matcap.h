/* The cheap metal reflection (WALL REFLECTIONS BASIC / MEDIUM, VEHICLE REFLECTIONS BASIC on the ridden vehicle, the enemy armour at ARMOUR
 * REFLECTIONS MEDIUM / FULL): one shared chrome picture indexed by the VIEW space reflection, so it slides as the camera turns and moves (the N64
 * style matcap). Portable (no KOS / PVR), host tested by tests/matcap_test.c (tests/test_depth_cues.py).
 *
 * Which surfaces reflect, and how strongly, is OpenCE's: a shader_environment with a reflection cube map and a perpendicular or parallel brightness
 * above 0 (rasterizer_xbox_environment.c:2802-2804 _rasterizer_environment_reflection_draw), a shader_model with a reflection cube map and a
 * reflection fraction above 0 (rasterizer_xbox_models.c:2046, the fraction :1748-1761), the shader's tints and Fresnel lerp (env_reflect.h) and
 * the model's multipurpose RED mask (the vertex pad byte). Dreamcast departure (CPU, VRAM): OpenCE looks the WORLD reflection up in the shader's
 * cube map per pixel; here the picture is one engine-made 64 x 64 grey chrome image (8 KB VRAM for every surface) looked up per vertex by the
 * view space reflection (the OpenGL sphere map: a flat wall still gets a gradient), tinted by the shader's colours times its own reflection map's
 * colour (env_probe.h: the mean, or at MEDIUM the map in the reflected world direction). The PVR has one texture per polygon, so it is a second,
 * additive pass (level.c draw_world_reflections, draw_matcap_part). FULL keeps OpenCE's real reflection pass. */
#ifndef DCE_MATCAP_H
#define DCE_MATCAP_H

#include <stdint.h>

#include "env_reflect.h"

#define MATCAP_SIDE 64
#define MATCAP_GAIN 2.0f              /* the vertex colour x this: the picture's mean is about 0.5, OpenCE's brightness 0.3-1 still shows */
#define MATCAP_POLE_START 0.995f      /* walls: R.z / |R| toward the sphere map's singular rim (grazing) fades from full at 0.965 (START - 1 / SLOPE) to nothing at 0.995 */
#define MATCAP_POLE_SLOPE (1.0f / 0.03f)
#define MATCAP_BUDGET_BASIC 3000      /* transformed world vertices per frame: WALL REFLECTIONS BASIC (Balanced) */
#define MATCAP_BUDGET_MEDIUM 6000     /* MEDIUM, as the FULL pass */

/* The picture: RGB565 grey, side x side, row major (non twiddled); row 0 is the view's up, column 0 its left. */
void matcap_texture(uint16_t *out, unsigned side);

/* The view space reflection (unit) a point (x, y) of the picture's disc (-1..1, y up) shows: a mirror ball seen straight on. */
void matcap_direction(float x, float y, float r[3]);

/* The picture's brightness (0..1) for a unit view space reflection r. */
float matcap_shade(const float r[3]);

typedef struct { float u, v, r, g, b, wu, wv, len; } matcap_vertex_t;

/* One vertex. n: unit normal, p: the vertex, both in VIEW space (x right, y up, z forward; the eye at the origin, so E = -p). R = p reflected
 * about n (|R| = |p|); u = 0.5 + R.x k, v = 0.5 - R.y k, k = 0.5 / sqrt(2 L (L - R.z)): R straight back at the camera is the centre. Colour:
 * env_vertex's tints and Fresnel (OpenCE's), the mask byte, and a fade over the rim (s->pole_start / pole_slope; pole_start 2 turns it off).
 * world: the view's right, up and forward in WORLD space, or NULL; when given, wu / wv are R's world sphere map uv (env_vertex's) for the
 * MEDIUM colour lookup (env_probe_sample). len = |p|. */
static inline matcap_vertex_t matcap_vertex(shz_vec3_t n, shz_vec3_t p, const shz_vec3_t world[3], const env_shade_t *s, uint32_t mask) {
    matcap_vertex_t out;
    float e2 = shz_vec3_dot(p, p);
    float inv = shz_inv_sqrtf(e2);
    float len = e2 * inv;
    float cosine = -shz_vec3_dot(n, p) * inv;
    shz_vec3_t r = shz_vec3_reflect(p, n);
    float d = 2.0f * len * (len - r.z);
    if (d < 1e-12f)
        d = 1e-12f;
    float k = 0.5f * shz_inv_sqrtf(d);
    out.u = shz_saturatef(0.5f + r.x * k);
    out.v = shz_saturatef(0.5f - r.y * k);
    float pole = shz_saturatef((s->pole_start - r.z * inv) * s->pole_slope);
    float weight = shz_saturatef(s->para[3] + cosine * s->delta[3]) * pole * (float)mask * (1.0f / 255.0f) * s->mask_scale;
    out.r = shz_saturatef(s->para[0] + cosine * s->delta[0]) * weight;
    out.g = shz_saturatef(s->para[1] + cosine * s->delta[1]) * weight;
    out.b = shz_saturatef(s->para[2] + cosine * s->delta[2]) * weight;
    out.wu = out.wv = 0.5f;
    if (world) {
        shz_vec3_t w = shz_vec3_add(shz_vec3_add(shz_vec3_scale(world[0], r.x), shz_vec3_scale(world[1], r.y)), shz_vec3_scale(world[2], r.z));
        float dw = 2.0f * len * (len + w.z);
        if (dw < 1e-12f)
            dw = 1e-12f;
        float kw = 0.5f * shz_inv_sqrtf(dw);
        out.wu = shz_saturatef(0.5f + w.x * kw);
        out.wv = shz_saturatef(0.5f + w.y * kw);
    }
    out.len = len;
    return out;
}

/* Glass below FULL (docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Glass"): matcap_vertex's chrome uv and rim fade (pole_start / pole_slope) alone; the colour is
 * glass_colour's (env_reflect.h). n, p in VIEW space as matcap_vertex. -> the rim fade; *len = |p|. */
static inline float matcap_glass_uv(shz_vec3_t n, shz_vec3_t p, float pole_start, float pole_slope, float *u, float *v, float *len) {
    float e2 = shz_vec3_dot(p, p);
    float inv = shz_inv_sqrtf(e2);
    float l = e2 * inv;
    shz_vec3_t r = shz_vec3_reflect(p, n);
    float d = 2.0f * l * (l - r.z);
    if (d < 1e-12f)
        d = 1e-12f;
    float k = 0.5f * shz_inv_sqrtf(d);
    *u = shz_saturatef(0.5f + r.x * k);
    *v = shz_saturatef(0.5f - r.y * k);
    *len = l;
    return shz_saturatef((pole_start - r.z * inv) * pole_slope);
}

/* The title ring's sheen (F-RING-SHEEN, src/scene.c): matcap_vertex's uv with n turned to the eye, -> the facing fade, smoothstep of cos over .05 .. .25 (kills the rim). n, p in VIEW space. */
static inline float matcap_sheen(shz_vec3_t n, shz_vec3_t p, float *u, float *v) {
    float e2 = shz_vec3_dot(p, p);
    float inv = shz_inv_sqrtf(e2);
    float l = e2 * inv;
    float d = shz_vec3_dot(n, p);
    if (d > 0.0f) {
        n = shz_vec3_neg(n);
        d = -d;
    }
    shz_vec3_t r = shz_vec3_reflect(p, n);
    float s = 2.0f * l * (l - r.z);
    if (s < 1e-12f)
        s = 1e-12f;
    float k = 0.5f * shz_inv_sqrtf(s);
    *u = 0.5f + r.x * k;
    *v = 0.5f - r.y * k;
    float w = shz_saturatef((-d * inv - 0.05f) * 5.0f);
    return shz_smoothstepf(w, 0.0f, 1.0f);
}

#endif
