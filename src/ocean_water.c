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

void ocean_params_default(ocean_params_t *p) {
    p->tris = OCEAN_TRIS;
    p->reflect = 2.0f;            /* 200 %: at a 15 m eye the Fresnel weight of the water in front is 0.03..0.3; twice that shows the sky over the body colour */
    p->fresnel_power = 5.0f;      /* Schlick's (sh4der_water_fresnel) */
    p->env_mix = 1.0f;
    p->source = OCEAN_SRC_SKY;
    p->body_gain = 3.0f;          /* the demo's sunset body colour x this (b8 had 6: a teal that drowned the reflection) */
    p->glint_width = 80.0f;
    p->glint_strength = 0.8f;
    p->swell = 1.0f;
    p->ripple = 1.0f;
    p->transmission = 1.0f;
}

void ocean_grid_size(unsigned tris, unsigned *cols, unsigned *rows) {
    const unsigned t = tris < OCEAN_TRIS_MIN ? OCEAN_TRIS_MIN : tris > OCEAN_TRIS_MAX ? OCEAN_TRIS_MAX : tris;
    unsigned r = (unsigned)sh4der_fma_(shz_sqrtf((float)t * (1.0f / 2.5f)), 1.0f, 0.5f), c;   /* t = 2 c r with c = 1.25 r */
    r = r < 2u ? 2u : r > OCEAN_MAX_ROWS ? OCEAN_MAX_ROWS : r;
    c = (t + r) / (2u * r);   /* round(t / 2r) */
    *rows = r;
    *cols = c < 2u ? 2u : c > OCEAN_MAX_COLS ? OCEAN_MAX_COLS : c;
}

/* The row distance (metres from the eye, along the horizontal) of row z of `rows`: the demo's three segment law, scaled with the eye height e and given the rows a 1,000 triangle mesh
 * needs near: at 20 rows, 12 rows depth uniform from n0 = 0.25 e (the screen's bottom edge still meets water looking 76 degrees down) to b = 4.8 e, 5 rows log spaced to 10 b, 3 rows to
 * 233 b (the horizon: 16.8 km at e = 15 m, fogged out long before); another row count keeps the shares (3 / 5, 1 / 4, the rest). The demo's 96-row law is the same shape at e = 2.5 m. */
static float ocean_row(float e, unsigned z, unsigned rows) {
    const unsigned n1 = (3u * rows + 2u) / 5u, n2 = rows / 4u, n3 = rows - n1 - n2;
    const float n0 = 0.25f * e, b = 4.8f * e;
    if (z <= n1) return sh4der_div_(n0, sh4der_fma_((float)z, -(1.0f - n0 / b) / (float)n1, 1.0f));
    if (z <= n1 + n2) return b * sh4der_water_exp(sh4der_div_((float)(z - n1) * 2.302585093f, (float)n2));
    return 10.0f * b * sh4der_water_exp(sh4der_div_((float)(z - n1 - n2) * 3.14988295f, (float)(n3 ? n3 : 1u)));
}

unsigned ocean_water_build(const ocean_sky_t *sky, const ocean_view_t *view, ocean_vertex_t *out) {
    ocean_params_t p;
    unsigned cols, rows;
    ocean_params_default(&p);
    return ocean_water_build_p(sky, view, &p, out, &cols, &rows);
}

unsigned ocean_water_build_p(const ocean_sky_t *sky, const ocean_view_t *view, const ocean_params_t *p, ocean_vertex_t *out, unsigned *cols_out, unsigned *rows_out) {
    const float e = (view->eye[2] - sky->sea_z) * OCEAN_WU_M;
    float rows_m[OCEAN_MAX_ROWS + 1], sp, cp;
    const float sd[3] = {sky->sun[0], sky->sun[2], sky->sun[1]};
    const float ex = view->eye[0] * OCEAN_WU_M, ey = view->eye[1] * OCEAN_WU_M;
    const float rx = view->right[0], ry = view->right[1], fx = -ry, fy = rx;
    static sh4der_sss_t sss;
    static int sss_ready;
    sh4der_water_wave_t waves[7];
    const float scale = e * (1.0f / 2.5f), slow = ocean_inv_sqrt(scale);   /* the demo's scene at eye height e: lengths and heights x scale, the deep-water speed / sqrt(scale) */
    const int src = p->source;
    const float mirror = src == OCEAN_SRC_SKY || src == OCEAN_SRC_HORIZON ? 1.0f : 0.0f;   /* the sun and off sources mirror nothing */
    const float sky_share = src == OCEAN_SRC_SKY ? sh4der_sat_(p->env_mix) : 0.0f;
    const float glint = src == OCEAN_SRC_OFF ? 0.0f : p->glint_strength;
    unsigned x, z, cols, rows;
    ocean_eye_m = e;
    ocean_grid_size(p->tris, &cols, &rows);
    *cols_out = cols; *rows_out = rows;
    if (!(e > 0.5f)) return 0;
    if (!sss_ready) {   /* the demo's transmission: gain 0.25, absorption red first; the tint is the sun's */
        const float absorb[3] = {0.50f, 0.13f, 0.07f};
        sh4der_sss_init(&sss, sky->sun_rgb, absorb, 0.25f, 0.0f, 0.0f);
        sss_ready = 1;
    }
    for (x = 0; x < 7; ++x) {
        waves[x] = ocean_waves[x];
        waves[x].amplitude *= scale * (waves[x].ripple ? p->ripple : p->swell); waves[x].wavelength *= scale; waves[x].speed *= slow;
    }
    sh4der_sincos_(view->pitch_down, &sp, &cp);
    for (z = 0; z <= rows; ++z) rows_m[z] = ocean_row(e, z, rows);
    for (z = 0; z <= rows; ++z) {
        const float f = rows_m[z];
        const float row_step = z < rows ? rows_m[z + 1] - f : f - rows_m[z - 1];
        float depth = sh4der_fma_(f, cp, e * sp);   /* camera depth of a water point f out: what the screen's width is measured at */
        float half;
        float col_step;
        if (depth < 0.25f * f) depth = 0.25f * f;
        half = view->tan_half_fov_x * 1.12f * depth;   /* the frame's width there, 12 % over */
        col_step = 2.0f * half * shz_invf((float)cols);
        for (x = 0; x <= cols; ++x) {
            const float side = sh4der_fma_((float)x * 2.0f * shz_invf((float)cols), half, -half);
            const float px = sh4der_fma_(side, rx, sh4der_fma_(f, fx, ex)), py = sh4der_fma_(side, ry, sh4der_fma_(f, fy, ey));   /* metres, world */
            const float step = row_step > col_step ? row_step : col_step;
            const sh4der_water_surface_t surf = sh4der_water_sample(waves, 7, px, py, view->time, step, 1.0f, 1.0f);
            float n[3], vw[3], r[3], trans[3], rgb[3];
            float ndv, fresnel, weight, crest, light, base, flat, lobe;
            ocean_vertex_t *o = &out[z * (cols + 1) + x];
            sh4der_water_normal(surf, n);
            vw[0] = ex - px; vw[1] = e - surf.height; vw[2] = ey - py; sh4der_norm3_(vw);
            ndv = sh4der_sat_(sh4der_dot3_(n, vw));
            fresnel = sh4der_fma_(0.9796f, shz_powf(1.0f - ndv, p->fresnel_power), 0.0204f);   /* Schlick's form with the exponent free (5 = sh4der_water_fresnel) */
            weight = sh4der_sat_(fresnel * p->reflect) * mirror;   /* the reflection's share, a full mirror at most */
            sh4der_water_reflect(n, vw, r); ocean_env_uv(r, &o->u, &o->v);
            crest = sh4der_sat_(sh4der_fma_(surf.height * (1.0f / scale), 3.4f, 0.34f));
            sh4der_water_crest_sss(&sss, vw, sd, n, crest, 0.4f, 4.4f, 1.0f - fresnel, 1.0f, trans);   /* no shadow: visibility 1 (SH4DOW is off) */
            light = sh4der_sat_(sh4der_dot3_(n, sd));
            base = (1.0f - weight) * p->body_gain;
            flat = weight * (1.0f - sky_share);   /* the flat horizon colour's part of the reflection, added (the texture carries the sky picture's part) */
            lobe = glint * sh4der_water_exp(sh4der_fma_(sh4der_sat_(sh4der_dot3_(r, sd)), p->glint_width, -p->glint_width));   /* the sun's glitter, a broad lobe (a 1,000 triangle quad is metres wide) */
            for (unsigned c = 0; c < 3; ++c) trans[c] = sh4der_fma_(lobe, sky->sun_rgb[c], sh4der_fma_(flat, sky->horizon[c], trans[c] * p->transmission));
            rgb[0] = sh4der_fma_(base, sh4der_fma_(0.020f, light, 0.014f), trans[0]);
            rgb[1] = sh4der_fma_(base, sh4der_fma_(0.032f, light, 0.039f), trans[1]);
            rgb[2] = sh4der_fma_(base, sh4der_fma_(0.024f, light, 0.051f), trans[2]);
            o->x = px * (1.0f / OCEAN_WU_M); o->y = py * (1.0f / OCEAN_WU_M); o->z = sh4der_fma_(surf.height, 1.0f / OCEAN_WU_M, sky->sea_z);
            {   const float g = weight * sky_share;   /* the texture's weight: the sky picture, by Fresnel x strength x the env share */
                o->argb = ocean_rgb(g, g, g); }
            o->oargb = ocean_rgb(rgb[0], rgb[1], rgb[2]) & 0x00ffffffu;   /* the body, the flat reflection, the transmission and the glint, added after the texture */
        }
    }
    return (cols + 1) * (rows + 1);
}
