/* OCEAN GALLERY water: the maths of src/ocean_water.h (F-OCEAN-GALLERY). SH4ZAM first through sh4der_core.h's helpers (sh4der_fma_, sh4der_sat_, sh4der_lerp_, sh4der_dot3_,
 * sh4der_norm3_, sh4der_sincos_ = shz_sincosf, shz_expf in sh4der_water.h); where a line is hand maths it says why, as the demo's file does. Alignment: every array here is a float or
 * uint32 array on its natural alignment; the vertex output is the caller's aligned buffer. The same file builds for the host test (tests/ocean_water_test.c, SH4DER_CORE_NO_SH4ZAM). */
#include <math.h>
#include <string.h>

#include "ocean_water.h"
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_water.h"
#include "dce_mem.h"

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
/* SH4 (b9 / b10 open-sea gap, #443): an unsigned <-> float conversion makes GCC switch the FPU to double precision (FPSCR.PR) for a few instructions, and it does not know SH4ZAM's
 * inline FSRRA needs single precision: in ocean_row's far segments the reciprocal of the row count ran inside that window (sts fpscr / fsrra / lds fpscr in the object), where FSRRA is
 * undefined on the console, so every row past the first segment was misplaced. Every count in this file goes through a SIGNED int (FLOAT / FTRC, no mode switch); the object has no
 * FPSCR access left (checked with objdump). */
static inline float ocean_uf(unsigned u) { return (float)(int)u; }
static inline unsigned ocean_fu(float f) { return (unsigned)(int)f; }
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

void ocean_sky_a30(ocean_sky_t *sky) {
    /* a30_a's sea (the Silent Cartographer's beach): sky light 0 of skydusk0 (src/sun_glow.c suns[]: yaw -2.4086 rad = -138 deg, pitch 0.4538 rad = 26 deg, colour 0.87 0.86 0.82, power 1.1):
     * (cos p cos y, cos p sin y, sin p); the horizon is the cluster's outdoor fog colour (docs/archive/campaign/CAMPAIGN_PRESENTATION.md: a30 skydusk (0.37, 0.40, 0.55)); the zenith and mid bands
     * are STATED APPROXIMATIONS of the dusk dome (the dome is rendered into the reflection by the PVR; these colours only seed the fallback bake). Sea level 57.81 wu = the flat shore layer's
     * z (material 120, tag 3151, the bake's two flat translucent chunks near the start); the SEA LEVEL row tunes it. */
    sky->sun[0] = -0.66792f; sky->sun[1] = -0.60135f; sky->sun[2] = 0.43837f;
    sky->sun_rgb[0] = 0.957f; sky->sun_rgb[1] = 0.946f; sky->sun_rgb[2] = 0.902f;
    sky->zenith[0] = 0.10f; sky->zenith[1] = 0.13f; sky->zenith[2] = 0.33f;
    sky->mid[0] = 0.24f; sky->mid[1] = 0.27f; sky->mid[2] = 0.46f;
    sky->horizon[0] = 0.37f; sky->horizon[1] = 0.40f; sky->horizon[2] = 0.55f;
    sky->sea_z = 26.0f;   /* Cortana's pick (2026-11-19 measure of the .dcb: the lowest dry floor is 28.3 wu in a30_a, 35 in a30_b; 26.0 floods 3.3 % of a30_a's floor, none of a30_b's; 57.81 flooded 26 %); the SEA LEVEL row still tunes it */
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

void ocean_env_bake_side(uint16_t *out, const ocean_sky_t *sky, unsigned side) {
    static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};   /* 4 x 4 ordered dither */
    const float sd[3] = {sky->sun[0], sky->sun[2], sky->sun[1]};   /* Halo (x, y, z up) to the demo's frame (x, up, z) */
    unsigned x, y;
    const float step = 2.0f * shz_invf(ocean_uf(side)), half = 1.0f * shz_invf(ocean_uf(side)) - 1.0f;
    for (y = 0; y < side; ++y) for (x = 0; x < side; ++x) {
        const float px = sh4der_fma_(ocean_uf(x), step, half), pz = sh4der_fma_(ocean_uf(y), step, half);
        const float t = ((float)bayer[(y & 3u) * 4u + (x & 3u)] + 0.5f) * (1.0f / 16.0f);
        const float r2 = sh4der_len2_(px, pz), inv = sh4der_recip_pos_(1.0f + r2);
        const float d[3] = {2.0f * px * inv, (1.0f - r2) * inv, 2.0f * pz * inv};   /* hand: scalar products of the paraboloid map */
        float rgb[3];
        ocean_sky_rgb(sky, d, sd, rgb);
        out[y * side + x] = (uint16_t)((ocean_fu(sh4der_fma_(sh4der_sat_(rgb[0]), 31.0f, t)) << 11) | (ocean_fu(sh4der_fma_(sh4der_sat_(rgb[1]), 63.0f, t)) << 5) |
                                            ocean_fu(sh4der_fma_(sh4der_sat_(rgb[2]), 31.0f, t)));
    }
}

void ocean_env_bake(uint16_t *out, const ocean_sky_t *sky) { ocean_env_bake_side(out, sky, OCEAN_ENV); }

static uint32_t ocean_rgb(float r, float g, float b) {
    return 0xff000000u | (ocean_fu(sh4der_fma_(sh4der_sat_(r), 255.0f, 0.5f)) << 16) | (ocean_fu(sh4der_fma_(sh4der_sat_(g), 255.0f, 0.5f)) << 8) | ocean_fu(sh4der_fma_(sh4der_sat_(b), 255.0f, 0.5f));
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
    p->wave_scale = 2.0f;         /* the demo's scene at a 5 m eye: what b9 drew on the beach, now the same at every height */
    p->horizon_lift = 3.0f;
    p->calm_width = 18.0f;
    p->calm_strength = 0.1f;
    p->near_wave = 1.0f;
    p->offshore_wave = 1.5f;
    p->ripple_speed = 1.0f;
    p->wave_dir = 270.0f;         /* the map sets both from its shore field (level.c og_prepare): swells in toward the layer, ripples out */
    p->ripple_dir = 90.0f;
    p->mesh_width = 1.12f;
    p->shore = NULL;
    p->flat = 0;
}

int ocean_shore_begin(ocean_shore_t *s, uint8_t *buf, const float lo[2], const float hi[2]) {
    const float inv = 1.0f / OCEAN_SHORE_CELL;
    float w, h;
    if (!(hi[0] >= lo[0] && hi[1] >= lo[1])) return 0;
    w = (hi[0] - lo[0] + 2.0f * OCEAN_SHORE_MARGIN) * inv; h = (hi[1] - lo[1] + 2.0f * OCEAN_SHORE_MARGIN) * inv;
    s->w = w >= ocean_uf(OCEAN_SHORE_MAX_SIDE) ? OCEAN_SHORE_MAX_SIDE : ocean_fu(w) + 1u;
    s->h = h >= ocean_uf(OCEAN_SHORE_MAX_SIDE) ? OCEAN_SHORE_MAX_SIDE : ocean_fu(h) + 1u;
    s->x0 = sh4der_fma_(ocean_uf(s->w), -0.5f * OCEAN_SHORE_CELL, 0.5f * (lo[0] + hi[0]));   /* centred on the box: a box wider than the cap loses its two ends alike */
    s->y0 = sh4der_fma_(ocean_uf(s->h), -0.5f * OCEAN_SHORE_CELL, 0.5f * (lo[1] + hi[1]));
    s->m = buf;
    s->offshore_deg = 90.0f;
    dce_memset(buf, 255, s->w * s->h);
    return 1;
}

static float ocean_edge(const float a[2], const float b[2], float x, float y) { return sh4der_fma_(b[0] - a[0], y - a[1], -(b[1] - a[1]) * (x - a[0])); }   /* hand: 2D cross, no SH4ZAM op */

void ocean_shore_mark(ocean_shore_t *s, const float a[2], const float b[2], const float c[2]) {
    const float inv = 1.0f / OCEAN_SHORE_CELL;
    const float area = ocean_edge(a, b, c[0], c[1]);
    float lx = a[0], hx = a[0], ly = a[1], hy = a[1];
    int x0, x1, y0, y1, x, y;
    if (area == 0.0f) return;
    lx = b[0] < lx ? b[0] : lx; lx = c[0] < lx ? c[0] : lx; hx = b[0] > hx ? b[0] : hx; hx = c[0] > hx ? c[0] : hx;
    ly = b[1] < ly ? b[1] : ly; ly = c[1] < ly ? c[1] : ly; hy = b[1] > hy ? b[1] : hy; hy = c[1] > hy ? c[1] : hy;
    x0 = (int)shz_floorf((lx - s->x0) * inv); x1 = (int)shz_floorf((hx - s->x0) * inv);
    y0 = (int)shz_floorf((ly - s->y0) * inv); y1 = (int)shz_floorf((hy - s->y0) * inv);
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 >= (int)s->w ? (int)s->w - 1 : x1; y1 = y1 >= (int)s->h ? (int)s->h - 1 : y1;
    for (y = y0; y <= y1; ++y) for (x = x0; x <= x1; ++x) {
        const float px = sh4der_fma_((float)x + 0.5f, OCEAN_SHORE_CELL, s->x0), py = sh4der_fma_((float)y + 0.5f, OCEAN_SHORE_CELL, s->y0);
        const float e0 = ocean_edge(a, b, px, py) * area, e1 = ocean_edge(b, c, px, py) * area, e2 = ocean_edge(c, a, px, py) * area;   /* the sign of the winding folded in */
        if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) s->m[(unsigned)y * s->w + (unsigned)x] = 0;
    }
    {   /* a thin triangle no cell centre falls in: its corners' cells */
        const float *v[3] = {a, b, c};
        for (x = 0; x < 3; ++x) {
            const int cx = (int)shz_floorf((v[x][0] - s->x0) * inv), cy = (int)shz_floorf((v[x][1] - s->y0) * inv);
            if (cx >= 0 && cy >= 0 && cx < (int)s->w && cy < (int)s->h) s->m[(unsigned)cy * s->w + (unsigned)cx] = 0;
        }
    }
}

static void ocean_chamfer(uint8_t *m, unsigned i, unsigned j, unsigned step) {   /* m[i] = min(m[i], m[j] + step), saturating at 255 */
    const unsigned d = (unsigned)m[j] + step;
    if (d < m[i]) m[i] = (uint8_t)d;
}

void ocean_shore_finish(ocean_shore_t *s) {
    const unsigned w = s->w, h = s->h;
    const unsigned straight = (unsigned)(OCEAN_SHORE_CELL * OCEAN_WU_M + 0.5f), diagonal = (unsigned)(OCEAN_SHORE_CELL * OCEAN_WU_M * 1.41421356f + 0.5f);
    float gx = 0.0f, gy = 0.0f;
    unsigned x, y;
    for (y = 0; y < h; ++y) for (x = 0; x < w; ++x) {   /* forward: left, up-left, up, up-right */
        const unsigned i = y * w + x;
        if (x) ocean_chamfer(s->m, i, i - 1u, straight);
        if (y) {
            ocean_chamfer(s->m, i, i - w, straight);
            if (x) ocean_chamfer(s->m, i, i - w - 1u, diagonal);
            if (x + 1u < w) ocean_chamfer(s->m, i, i - w + 1u, diagonal);
        }
    }
    for (y = h; y-- > 0;) for (x = w; x-- > 0;) {   /* backward: right, down-right, down, down-left */
        const unsigned i = y * w + x;
        if (x + 1u < w) ocean_chamfer(s->m, i, i + 1u, straight);
        if (y + 1u < h) {
            ocean_chamfer(s->m, i, i + w, straight);
            if (x + 1u < w) ocean_chamfer(s->m, i, i + w + 1u, diagonal);
            if (x) ocean_chamfer(s->m, i, i + w - 1u, diagonal);
        }
    }
    for (y = 1; y + 1u < h; ++y) for (x = 1; x + 1u < w; ++x) {   /* the offshore direction: the field's mean slope over the cells off the layer and inside 255 m */
        const unsigned i = y * w + x;
        if (!s->m[i] || s->m[i] == 255u) continue;
        gx += (float)((int)s->m[i + 1u] - (int)s->m[i - 1u]);
        gy += (float)((int)s->m[i + w] - (int)s->m[i - w]);
    }
    if (gx != 0.0f || gy != 0.0f) {
        float deg = shz_atan2f(gy, gx) * (180.0f / SHZ_F_PI);
        s->offshore_deg = deg < 0.0f ? deg + 360.0f : deg;
    }
}

float ocean_shore_m(const ocean_shore_t *s, float x, float y) {
    const float inv = 1.0f / OCEAN_SHORE_CELL;
    float fx, fy, ax, ay;
    int ix, iy;
    unsigned x0, x1, y0, y1;
    if (!s || !s->m) return 255.0f;
    fx = sh4der_fma_(x - s->x0, inv, -0.5f); fy = sh4der_fma_(y - s->y0, inv, -0.5f);
    if (!(fx > -1.0f && fy > -1.0f && fx < ocean_uf(s->w) && fy < ocean_uf(s->h))) return 255.0f;
    ax = sh4der_frac_(fx); ay = sh4der_frac_(fy);
    ix = (int)(fx - ax); iy = (int)(fy - ay);
    x0 = ix < 0 ? 0u : (unsigned)ix; y0 = iy < 0 ? 0u : (unsigned)iy;
    x1 = ix + 1 >= (int)s->w ? s->w - 1u : (unsigned)(ix + 1); y1 = iy + 1 >= (int)s->h ? s->h - 1u : (unsigned)(iy + 1);
    return sh4der_lerp_(sh4der_lerp_((float)s->m[y0 * s->w + x0], (float)s->m[y0 * s->w + x1], ax), sh4der_lerp_((float)s->m[y1 * s->w + x0], (float)s->m[y1 * s->w + x1], ax), ay);
}

static float ocean_smooth(float a, float b, float x) {   /* 0 at a, 1 at b, smooth */
    const float t = sh4der_sat_(sh4der_div_(x - a, b - a > 1e-3f ? b - a : 1e-3f));
    return t * t * sh4der_fma_(-2.0f, t, 3.0f);   /* hand: smoothstep's cubic, no SH4ZAM op on a free interval */
}

float ocean_shore_gain(const ocean_params_t *p, float m) {
    const float w = p->calm_width > 0.5f ? p->calm_width : 0.5f;
    const float calm = sh4der_lerp_(p->calm_strength, 1.0f, ocean_smooth(0.0f, w, m));
    return calm * sh4der_lerp_(p->near_wave, p->offshore_wave, ocean_smooth(w, 4.0f * w, m));
}

/* Turn the swells (ripple 0) or the ripples (1) of `w` so their mean direction is `deg` (Halo axes); each keeps its angle to the mean. */
static void ocean_turn(sh4der_water_wave_t *w, unsigned n, int ripple, float deg) {
    float mx = 0.0f, mz = 0.0f, s, c, ms, mc, rs, rc;
    unsigned i;
    for (i = 0; i < n; ++i) if (w[i].ripple == ripple) { mx += w[i].dx; mz += w[i].dz; }
    if (mx == 0.0f && mz == 0.0f) return;
    sh4der_sincos_(deg * (3.14159265f / 180.0f), &s, &c);
    {   const float inv = ocean_inv_sqrt(sh4der_len2_(mx, mz)); ms = mz * inv; mc = mx * inv; }
    rs = s * mc - c * ms; rc = sh4der_fma_(c, mc, s * ms);   /* hand: the angle difference (deg - mean) by its sine / cosine */
    for (i = 0; i < n; ++i) if (w[i].ripple == ripple) {
        const float dx = w[i].dx, dz = w[i].dz;
        w[i].dx = dx * rc - dz * rs; w[i].dz = sh4der_fma_(dx, rs, dz * rc);
    }
}

void ocean_grid_size(unsigned tris, unsigned *cols, unsigned *rows) {
    const unsigned t = tris < OCEAN_TRIS_MIN ? OCEAN_TRIS_MIN : tris > OCEAN_TRIS_MAX ? OCEAN_TRIS_MAX : tris;
    unsigned r = ocean_fu(sh4der_fma_(shz_sqrtf(ocean_uf(t) * (1.0f / 2.5f)), 1.0f, 0.5f)), c;   /* t = 2 c r with c = 1.25 r */
    r = r < 2u ? 2u : r > OCEAN_MAX_ROWS ? OCEAN_MAX_ROWS : r;
    c = (t + r) / (2u * r);   /* round(t / 2r) */
    *rows = r;
    *cols = c < 2u ? 2u : c > OCEAN_MAX_COLS ? OCEAN_MAX_COLS : c;
}

/* The row distance (metres from the eye, along the horizontal) of row z of `rows`: the demo's three segment law, scaled with the eye height e and given the rows a 1,000 triangle mesh
 * needs near: at 20 rows, 12 rows depth uniform from n0 = 0.25 e (the screen's bottom edge still meets water looking 76 degrees down) to b = 4.8 e, 5 rows log spaced to 10 b, 3 rows to
 * 233 b (the horizon: 16.8 km at e = 15 m, fogged out long before); another row count keeps the shares (3 / 5, 1 / 4, the rest). The demo's 96-row law is the same shape at e = 2.5 m. */
#define OCEAN_FAR_M 25000.0f   /* the farthest row, metres (8,200 wu): the level's camera depth cut is 10,000 wu, and the demo's far row at a 126 m eye (233 x 4.8 x e = 141 km) was past it: strips skipped, a cut-off sea (a30 b11 'rows 18/20') */
static float ocean_row_raw(float e, unsigned z, unsigned rows);
static float ocean_row(float e, unsigned z, unsigned rows) {
    const float f = ocean_row_raw(e, z, rows);
    return f < OCEAN_FAR_M ? f : OCEAN_FAR_M;
}
static float ocean_row_raw(float e, unsigned z, unsigned rows) {
    const unsigned n1 = (3u * rows + 2u) / 5u, n2 = rows / 4u, n3 = rows - n1 - n2;
    const float n0 = 0.25f * e, b = 4.8f * e;
    if (z <= n1) return sh4der_div_(n0, sh4der_fma_(ocean_uf(z), -(1.0f - n0 / b) / ocean_uf(n1), 1.0f));
    if (z <= n1 + n2) return b * sh4der_water_exp(sh4der_div_(ocean_uf(z - n1) * 2.302585093f, ocean_uf(n2)));
    return 10.0f * b * sh4der_water_exp(sh4der_div_(ocean_uf(z - n1 - n2) * 3.14988295f, ocean_uf(n3 ? n3 : 1u)));
}

unsigned ocean_water_build(const ocean_sky_t *sky, const ocean_view_t *view, ocean_vertex_t *out) {
    ocean_params_t p;
    unsigned cols, rows;
    ocean_params_default(&p);
    return ocean_water_build_p(sky, view, &p, out, &cols, &rows);
}

float ocean_water_height(const ocean_sky_t *sky, const ocean_params_t *p, float x_wu, float y_wu, float time) {
    sh4der_water_wave_t waves[7];
    const float scale = p->wave_scale > 0.05f ? p->wave_scale : 0.05f, slow = ocean_inv_sqrt(scale);
    const float xm = x_wu * OCEAN_WU_M, ym = y_wu * OCEAN_WU_M;
    const float gain = ocean_shore_gain(p, ocean_shore_m(p->shore, x_wu, y_wu));
    unsigned i;
    if (p->flat) return sky->sea_z;   /* #515: the flat sheet the mesh draws */
    for (i = 0; i < 7; ++i) {   /* the same wave setup as ocean_water_build_p: the splash lands on the surface the mesh draws */
        waves[i] = ocean_waves[i];
        waves[i].amplitude *= scale; waves[i].wavelength *= scale; waves[i].speed *= slow * (waves[i].ripple ? p->ripple_speed : 1.0f);
    }
    ocean_turn(waves, 7, 0, p->wave_dir);
    ocean_turn(waves, 7, 1, p->ripple_dir);
    return sh4der_fma_(sh4der_water_sample(waves, 7, xm, ym, time, 0.0f, p->swell * gain, p->ripple * gain).height, 1.0f / OCEAN_WU_M, sky->sea_z);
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
    const float scale = p->wave_scale > 0.05f ? p->wave_scale : 0.05f, slow = ocean_inv_sqrt(scale);   /* the demo's scene x WAVE SCALE: lengths and heights x scale, the deep-water speed / sqrt(scale);
                                                                                                     the waves are a field of the world point and the time only (the eye moves the grid, not the waves) */
    float lift_s, lift_c;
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
    if (!p->flat) {   /* #515 flat: no wave set at all */
        for (x = 0; x < 7; ++x) {
            waves[x] = ocean_waves[x];
            waves[x].amplitude *= scale; waves[x].wavelength *= scale; waves[x].speed *= slow * (waves[x].ripple ? p->ripple_speed : 1.0f);
        }
        ocean_turn(waves, 7, 0, p->wave_dir);
        ocean_turn(waves, 7, 1, p->ripple_dir);
    }
    sh4der_sincos_(p->horizon_lift * (3.14159265f / 180.0f), &lift_s, &lift_c);
    sh4der_sincos_(view->pitch_down, &sp, &cp);
    for (z = 0; z <= rows; ++z) rows_m[z] = ocean_row(e, z, rows);
    for (z = 0; z <= rows; ++z) {
        const float f = rows_m[z];
        const float row_step = z < rows ? rows_m[z + 1] - f : f - rows_m[z - 1];
        float depth = sh4der_fma_(f, cp, e * sp);   /* camera depth of a water point f out: what the screen's width is measured at */
        float half;
        float col_step;
        if (depth < 0.25f * f) depth = 0.25f * f;
        half = view->tan_half_fov_x * p->mesh_width * depth;   /* the frame's width there, mesh_width x (1.12: 12 % over) */
        col_step = 2.0f * half * shz_invf(ocean_uf(cols));
        for (x = 0; x <= cols; ++x) {
            const float side = sh4der_fma_(ocean_uf(x) * 2.0f * shz_invf(ocean_uf(cols)), half, -half);
            const float px = sh4der_fma_(side, rx, sh4der_fma_(f, fx, ex)), py = sh4der_fma_(side, ry, sh4der_fma_(f, fy, ey));   /* metres, world */
            const float step = row_step > col_step ? row_step : col_step;
            const float gain = p->flat ? 0.0f : ocean_shore_gain(p, ocean_shore_m(p->shore, px * (1.0f / OCEAN_WU_M), py * (1.0f / OCEAN_WU_M)));   /* the field takes wu, gives metres; no field: 255 m, the open sea */
            const sh4der_water_surface_t flat0 = {0.0f, 0.0f, 0.0f};
            const sh4der_water_surface_t surf = p->flat ? flat0 : sh4der_water_sample(waves, 7, px, py, view->time, step, p->swell * gain, p->ripple * gain);   /* #515 flat: no wave sum, no shore lookup */
            float n[3], vw[3], r[3], trans[3], rgb[3];
            float ndv, fresnel, weight, crest, light, base, flat, lobe;
            ocean_vertex_t *o = &out[z * (cols + 1) + x];
            if (p->flat) { n[0] = 0.0f; n[1] = 1.0f; n[2] = 0.0f; } else sh4der_water_normal(surf, n);
            vw[0] = ex - px; vw[1] = e - surf.height; vw[2] = ey - py; sh4der_norm3_(vw);
            ndv = sh4der_sat_(sh4der_dot3_(n, vw));
            fresnel = sh4der_fma_(0.9796f, shz_powf(1.0f - ndv, p->fresnel_power), 0.0204f);   /* Schlick's form with the exponent free (5 = sh4der_water_fresnel) */
            weight = sh4der_sat_(fresnel * p->reflect) * mirror;   /* the reflection's share, a full mirror at most */
            sh4der_water_reflect(n, vw, r);
            if (r[1] < lift_s) {   /* HORIZON LIFT: the look-up direction no lower than the lift (the dome's band under the horizon is land, not sky) */
                const float k = lift_c * ocean_inv_sqrt(sh4der_fma_(r[0], r[0], r[2] * r[2]) + 1e-12f);
                const float rl[3] = {r[0] * k, lift_s, r[2] * k};
                ocean_env_uv(rl, &o->u, &o->v);
            } else ocean_env_uv(r, &o->u, &o->v);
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
