/* OCEAN GALLERY water: the maths of src/ocean_water.h (F-OCEAN-GALLERY). SH4ZAM first through sh4der_core.h's helpers (sh4der_fma_, sh4der_sat_, sh4der_lerp_, sh4der_dot3_,
 * sh4der_norm3_, sh4der_sincos_ = shz_sincosf, shz_expf in sh4der_water.h); where a line is hand maths it says why, as the demo's file does. Alignment: every array here is a float or
 * uint32 array on its natural alignment; the vertex output is the caller's aligned buffer. The same file builds for the host test (tests/ocean_water_test.c, SH4DER_CORE_NO_SH4ZAM). */
#include <math.h>
#include <string.h>

#include "ocean_water.h"
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_water.h"

/* The demo's waves (demo/ocean_scene.h of SH4DER-PVR b10): four swells that move the geometry, three ripples that bend the normals only. */
static const sh4der_water_wave_t ocean_waves[] = {
    {0.28f, 0.96f, 0.130f, 15.0f, 4.84f, 0.2f, 0},
    {-0.60f, 0.80f, 0.075f, 9.0f, 3.75f, 1.7f, 0},
    {0.80f, 0.60f, 0.038f, 5.4f, 2.90f, 4.0f, 0},
    {-0.96f, 0.28f, 0.020f, 3.2f, 2.23f, 2.2f, 0},
    {0.28f, 0.96f, 0.0070f, 0.78f, 1.10f, 0.8f, 1},
    {-0.60f, 0.80f, 0.0038f, 0.43f, 0.82f, 3.2f, 1},
    {0.80f, 0.60f, 0.0017f, 0.25f, 0.62f, 5.3f, 1}
};
#define OCEAN_BODY_GAIN 6.0f   /* the demo's sunset body colour x this: a sunlit sea is not the dusk's near black (Gouache and Cortana tune it) */
static float ocean_eye_m;
static inline float ocean_inv_sqrt(float x) { return shz_inv_sqrtf(x); }   /* x > 0; SH4ZAM's scalar inline on the host test too */

void ocean_sky_zanzibar(ocean_sky_t *sky) {
    /* sun: sky light 0 of the hosted bloodgulch sky, yaw 10 deg (about +x toward +y), pitch 40 deg: (cos p cos y, cos p sin y, sin p) */
    sky->sun[0] = 0.75440652f; sky->sun[1] = 0.13302222f; sky->sun[2] = 0.64278761f;
    sky->sun_rgb[0] = 1.0f; sky->sun_rgb[1] = 0.97f; sky->sun_rgb[2] = 0.88f;
    sky->zenith[0] = 0.20f; sky->zenith[1] = 0.21f; sky->zenith[2] = 0.63f;
    sky->mid[0] = 0.40f; sky->mid[1] = 0.46f; sky->mid[2] = 0.76f;
    sky->horizon[0] = 1.00f; sky->horizon[1] = 0.902f; sky->horizon[2] = 0.769f;   /* the outdoor fog color */
    sky->sea_z = -3.0f;
}

/* Sky colour for a direction in the demo's frame (x, up, z): the horizon colour to the mid band to the zenith by altitude, then the sun's halo and disc (chord distance, as the demo). */
static void ocean_sky_rgb(const ocean_sky_t *sky, const float d[3], const float sd[3], float col[3]) {
    const float altitude = sh4der_sat_(d[1]);
    const float middle = sh4dow_smooth01(altitude * (1.0f / 0.17f));                          /* hand: one constant scale */
    const float upper = sh4dow_smooth01(sh4der_fma_(altitude, 1.0f / 0.40f, -0.17f / 0.40f));
    const float distance2 = sh4der_len3_(d[0] - sd[0], d[1] - sd[1], d[2] - sd[2]);
    const float halo = sh4der_water_exp(-distance2 * 32.5f) * sh4dow_smooth01(altitude * 40.0f);   /* hand: constant scales */
    const float disc = 1.0f - sh4dow_smooth01(sh4der_fma_(distance2, 1.0f / 0.00018f, -0.00022f / 0.00018f));
    unsigned c;
    for (c = 0; c < 3; ++c) {
        float v = sh4der_lerp_(sh4der_lerp_(sky->horizon[c], sky->mid[c], middle), sky->zenith[c], upper);
        v = sh4der_fma_(0.30f * sky->sun_rgb[c], halo, v);
        col[c] = sh4der_lerp_(v, sky->sun_rgb[c], disc);
    }
}

void ocean_sky_sample(const ocean_sky_t *sky, const float dir[3], float rgb[3]) {
    const float d[3] = {dir[0], dir[2], dir[1]}, sd[3] = {sky->sun[0], sky->sun[2], sky->sun[1]};   /* Halo (x, y, z up) to the demo's (x, up, z) */
    ocean_sky_rgb(sky, d, sd, rgb);
}

/* Upper-hemisphere paraboloid, the demo's mapping: below the horizon the lookup uses the horizon row. */
static void ocean_env_uv(const float r[3], float *u, float *v) {
    const float inv = sh4der_recip_pos_(1.0f + (r[1] > 0 ? r[1] : 0.0f));
    *u = sh4der_sat_(sh4der_fma_(0.499f * r[0], inv, 0.5f));
    *v = sh4der_sat_(sh4der_fma_(0.499f * r[2], inv, 0.5f));
}

void ocean_env_bake(uint16_t *out, const ocean_sky_t *sky) {
    static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};   /* 4 x 4 ordered dither */
    const float sd[3] = {sky->sun[0], sky->sun[2], sky->sun[1]};   /* Halo (x, y, z up) to the demo's frame (x, up, z) */
    unsigned x, y;
    for (y = 0; y < OCEAN_ENV; ++y) for (x = 0; x < OCEAN_ENV; ++x) {
        const float px = sh4der_fma_((float)x, 2.0f / OCEAN_ENV, 1.0f / OCEAN_ENV - 1.0f), pz = sh4der_fma_((float)y, 2.0f / OCEAN_ENV, 1.0f / OCEAN_ENV - 1.0f);
        const float t = ((float)bayer[(y & 3u) * 4u + (x & 3u)] + 0.5f) * (1.0f / 16.0f);
        const float r2 = sh4der_len2_(px, pz), inv = sh4der_recip_pos_(1.0f + r2);
        const float d[3] = {2.0f * px * inv, (1.0f - r2) * inv, 2.0f * pz * inv};   /* hand: scalar products of the paraboloid map */
        float rgb[3];
        ocean_sky_rgb(sky, d, sd, rgb);
        out[y * OCEAN_ENV + x] = (uint16_t)(((unsigned)sh4der_fma_(sh4der_sat_(rgb[0]), 31.0f, t) << 11) | ((unsigned)sh4der_fma_(sh4der_sat_(rgb[1]), 63.0f, t) << 5) |
                                            (unsigned)sh4der_fma_(sh4der_sat_(rgb[2]), 31.0f, t));
    }
}

static uint32_t ocean_rgb(float r, float g, float b) {
    return 0xff000000u | ((uint32_t)sh4der_fma_(sh4der_sat_(r), 255.0f, 0.5f) << 16) | ((uint32_t)sh4der_fma_(sh4der_sat_(g), 255.0f, 0.5f) << 8) | (uint32_t)sh4der_fma_(sh4der_sat_(b), 255.0f, 0.5f);
}

float ocean_water_eye_m(void) { return ocean_eye_m; }

/* The row distance (metres from the eye, along the horizontal) of row z of OCEAN_ROWS: the demo's three segment law, scaled with the eye height e and given the rows a 1,000 triangle mesh
 * needs near: 12 rows depth uniform from n0 = 0.25 e (the screen's bottom edge still meets water looking 76 degrees down) to b = 4.8 e, 5 rows log spaced to 10 b, 3 rows to 233 b (the
 * horizon: 16.8 km at e = 15 m, fogged out long before). The demo's 96-row law is the same shape at e = 2.5 m (3.2 / 12 / 120 / 2,796 m). */
static float ocean_row(float e, unsigned z) {
    const float n0 = 0.25f * e, b = 4.8f * e;
    if (z <= 12) return sh4der_div_(n0, sh4der_fma_((float)z, -(1.0f - n0 / b) / 12.0f, 1.0f));
    if (z <= 17) return b * sh4der_water_exp((float)(z - 12) * (2.302585093f / 5.0f));
    return 10.0f * b * sh4der_water_exp((float)(z - 17) * (3.14988295f / 3.0f));
}

unsigned ocean_water_build(const ocean_sky_t *sky, const ocean_view_t *view, ocean_vertex_t *out) {
    const float e = (view->eye[2] - sky->sea_z) * OCEAN_WU_M;
    float rows[OCEAN_ROWS + 1], sp, cp;
    const float sd[3] = {sky->sun[0], sky->sun[2], sky->sun[1]};
    const float ex = view->eye[0] * OCEAN_WU_M, ey = view->eye[1] * OCEAN_WU_M;
    const float rx = view->right[0], ry = view->right[1], fx = -ry, fy = rx;
    static sh4der_sss_t sss;
    static int sss_ready;
    sh4der_water_wave_t waves[7];
    const float scale = e * (1.0f / 2.5f), slow = ocean_inv_sqrt(scale);   /* the demo's scene at eye height e: lengths and heights x scale, the deep-water speed / sqrt(scale) */
    unsigned x, z;
    ocean_eye_m = e;
    if (!(e > 0.5f)) return 0;
    if (!sss_ready) {   /* the demo's transmission: gain 0.25, absorption red first; the tint is the sun's */
        const float absorb[3] = {0.50f, 0.13f, 0.07f};
        sh4der_sss_init(&sss, sky->sun_rgb, absorb, 0.25f, 0.0f, 0.0f);
        sss_ready = 1;
    }
    for (x = 0; x < 7; ++x) {
        waves[x] = ocean_waves[x];
        waves[x].amplitude *= scale; waves[x].wavelength *= scale; waves[x].speed *= slow;
    }
    sh4der_sincos_(view->pitch_down, &sp, &cp);
    for (z = 0; z <= OCEAN_ROWS; ++z) rows[z] = ocean_row(e, z);
    for (z = 0; z <= OCEAN_ROWS; ++z) {
        const float f = rows[z];
        const float row_step = z < OCEAN_ROWS ? rows[z + 1] - f : f - rows[z - 1];
        float depth = sh4der_fma_(f, cp, e * sp);   /* camera depth of a water point f out: what the screen's width is measured at */
        float half;
        float col_step;
        if (depth < 0.25f * f) depth = 0.25f * f;
        half = view->tan_half_fov_x * 1.12f * depth;   /* the frame's width there, 12 % over */
        col_step = 2.0f * half * (1.0f / OCEAN_COLS);
        for (x = 0; x <= OCEAN_COLS; ++x) {
            const float side = sh4der_fma_((float)x * (2.0f / OCEAN_COLS), half, -half);
            const float px = sh4der_fma_(side, rx, sh4der_fma_(f, fx, ex)), py = sh4der_fma_(side, ry, sh4der_fma_(f, fy, ey));   /* metres, world */
            const float step = row_step > col_step ? row_step : col_step;
            const sh4der_water_surface_t surf = sh4der_water_sample(waves, 7, px, py, view->time, step, 1.0f, 1.0f);
            float n[3], vw[3], r[3], trans[3], rgb[3];
            float ndv, fresnel, crest, light, base;
            ocean_vertex_t *o = &out[z * (OCEAN_COLS + 1) + x];
            sh4der_water_normal(surf, n);
            vw[0] = ex - px; vw[1] = e - surf.height; vw[2] = ey - py; sh4der_norm3_(vw);
            ndv = sh4der_sat_(sh4der_dot3_(n, vw)); fresnel = sh4der_water_fresnel(ndv);
            sh4der_water_reflect(n, vw, r); ocean_env_uv(r, &o->u, &o->v);
            crest = sh4der_sat_(sh4der_fma_(surf.height * (1.0f / scale), 3.4f, 0.34f));
            sh4der_water_crest_sss(&sss, vw, sd, n, crest, 0.4f, 4.4f, 1.0f - fresnel, 1.0f, trans);   /* no shadow: visibility 1 (SH4DOW is off) */
            light = sh4der_sat_(sh4der_dot3_(n, sd));
            base = 1.0f - fresnel;
            { const float lobe = 0.8f * sh4der_water_exp(sh4der_fma_(sh4der_sat_(sh4der_dot3_(r, sd)), 80.0f, -80.0f));   /* hand: constant scales; the sun's glitter, a broad lobe (a 1,000 triangle quad is metres wide) */
              trans[0] = sh4der_fma_(lobe, sky->sun_rgb[0], trans[0]); trans[1] = sh4der_fma_(lobe, sky->sun_rgb[1], trans[1]); trans[2] = sh4der_fma_(lobe, sky->sun_rgb[2], trans[2]); }
            rgb[0] = sh4der_fma_(base, OCEAN_BODY_GAIN * sh4der_fma_(0.020f, light, 0.014f), trans[0]);
            rgb[1] = sh4der_fma_(base, OCEAN_BODY_GAIN * sh4der_fma_(0.032f, light, 0.039f), trans[1]);
            rgb[2] = sh4der_fma_(base, OCEAN_BODY_GAIN * sh4der_fma_(0.024f, light, 0.051f), trans[2]);
            o->x = px * (1.0f / OCEAN_WU_M); o->y = py * (1.0f / OCEAN_WU_M); o->z = sh4der_fma_(surf.height, 1.0f / OCEAN_WU_M, sky->sea_z);
            o->argb = ocean_rgb(fresnel, fresnel, fresnel);               /* the texture's weight: the sky, by Fresnel */
            o->oargb = ocean_rgb(rgb[0], rgb[1], rgb[2]) & 0x00ffffffu;   /* the body and the transmission, added after the texture */
        }
    }
    return OCEAN_VERTS;
}
