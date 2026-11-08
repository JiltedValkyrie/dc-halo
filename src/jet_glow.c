/* JET GLOW: the maths of src/jet_glow.h. SH4ZAM first (sh4der_core.h's helpers: sh4der_sincos_, sh4der_norm3_, sh4der_cross_, sh4der_sat_, sh4der_lerp_),
 * one pow per glow (never per vertex). The look numbers are parity's (docs/archive/graphics/JET_GLOW.md section 3). */
#include "jet_glow.h"

#include <math.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>   /* shz_fabsf (SH4ZAM sweep b1) */
#include "sh4der_core.h"

#define JET_GLOW_TIP 0.61f          /* the far ring's radius as a fraction of the nozzle's (parity: 0.57-0.65, jet 0.57, hover 0.65) */
#define JET_GLOW_STREAK_LINES 6     /* the faint streak: this many lines round the plume (her tuner, off by default) */
#define JET_GLOW_SHIMMER_K 9.0f     /* the XF_ENGINE shimmer rate (level.c: fx_time * 9) */
#define JET_GLOW_SHIMMER_X 2.3f     /* and its phase along the plume (level.c: (x + y + z) * 2.3) */
#define JET_GLOW_TAU 6.2831853f

/* The edge colour: low-saturation lavender-blue (parity: lavender body saturation 0.19-0.26, hue 219-230; 0.2-0.25 at the edge). The core: near white
 * with a pink tint (parity: rgb 0.58-0.71 / 0.53-0.66 / 0.55-0.69, saturation 0.07-0.09). */
static const float jet_edge[3] = { 0.42f, 0.48f, 0.62f };
static const float jet_core[3] = { 1.00f, 0.90f, 0.95f };

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* NaN fails every comparison, so a NaN fills with the default value. */
static float range_or(float v, float def, float lo, float hi) {
    if (!(v == v)) return def;
    return clampf(v, lo, hi);
}

void jet_glow_defaults(jet_glow_tune_t *t) {
    t->opacity = 0.85f;
    t->key_gain = 1.0f;
    t->key_gamma = 1.0f;
    t->tint[0] = t->tint[1] = t->tint[2] = 1.0f;
    t->length = 1.0f;
    t->softness = 1.6f;
    t->core = 0.6f;
    t->streak = 0.0f;           /* OFF by default: her ruling 2026-10-30 */
    t->speed = 1.0f;
    t->size = 1.0f;
    t->on = 1;
}

void jet_glow_from_knobs(jet_glow_tune_t *t, const float k[JET_GLOW_KNOBS]) {
    t->on = k[0] > 0.5f;
    t->opacity = k[1];
    t->core = k[2];
    t->size = k[3];
    t->length = k[4];
    t->softness = k[5];
    t->tint[0] = k[6];
    t->tint[1] = k[7];
    t->tint[2] = k[8];
    t->key_gain = k[9];
    t->key_gamma = k[10];
    t->streak = k[11];
    t->speed = k[12];
    jet_glow_clamp(t);
}

int jet_glow_clamp(jet_glow_tune_t *t) {
    jet_glow_tune_t d, before;
    int same;
    jet_glow_defaults(&d);
    before = *t;
    t->opacity = range_or(t->opacity, d.opacity, 0.0f, 1.0f);
    t->key_gain = range_or(t->key_gain, d.key_gain, 0.25f, 4.0f);
    t->key_gamma = range_or(t->key_gamma, d.key_gamma, 0.5f, 3.0f);
    for (int k = 0; k < 3; k++) t->tint[k] = range_or(t->tint[k], 1.0f, 0.0f, 2.0f);
    t->length = range_or(t->length, d.length, 0.25f, 4.0f);
    t->softness = range_or(t->softness, d.softness, 0.5f, 4.0f);
    t->core = range_or(t->core, d.core, 0.0f, 1.0f);
    t->streak = range_or(t->streak, d.streak, 0.0f, 1.0f);
    t->speed = range_or(t->speed, d.speed, 0.0f, 4.0f);
    t->size = range_or(t->size, d.size, 0.25f, 4.0f);
    t->on = t->on ? 1 : 0;
    same = memcmp(&before, t, sizeof *t) == 0;
    return same;
}

/* Two unit vectors u, v perpendicular to axis (unit). A stable pick: cross with whichever world axis is least aligned. */
static void perp_basis(const float axis[3], float u[3], float v[3]) {
    const float ref[3] = { shz_fabsf(axis[0]) < 0.9f ? 1.0f : 0.0f, shz_fabsf(axis[0]) < 0.9f ? 0.0f : 1.0f, 0.0f };
    sh4der_cross_(axis, ref, u);
    sh4der_norm3_(u);
    sh4der_cross_(axis, u, v);
}

/* NaN reaches here only through a NaN level or position: it packs as 0 (a float to uint32 cast of NaN is undefined). */
static uint32_t pack_argb(float a, const float rgb[3]) {
    uint32_t ai = (uint32_t)(range_or(a, 0.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t r = (uint32_t)(range_or(rgb[0], 0.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t g = (uint32_t)(range_or(rgb[1], 0.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t b = (uint32_t)(range_or(rgb[2], 0.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
    return ai << 24 | r << 16 | g << 8 | b;
}

int jet_glow_build(const jet_glow_tune_t *t, const float origin[3], const float axis[3], float length, float radius, float level, float tick,
                   jet_glow_vtx_t out[JET_GLOW_VERTS]) {
    float u[3], v[3], level_k, kg, len, r0;
    jet_glow_tune_t tn = *t;   /* the caller's tune may be unclamped (a NaN): build reads the clamped copy */
    t = &tn;
    jet_glow_clamp(&tn);
    if (!t->on || !(level > 0.0f) || !(length > 0.0f) || !(radius > 0.0f)) return 0;   /* NaN fails each test: no glow */
    level_k = clampf(level * t->key_gain, 0.0f, 4.0f);
    kg = powf(clampf(level_k, 0.0f, 1.0f), t->key_gamma);   /* one pow per glow, not per vertex */
    len = length * t->length;
    r0 = radius * t->size;
    const float shimmer_clock = sh4der_frac_(tick * t->speed * JET_GLOW_SHIMMER_K / JET_GLOW_TAU) * JET_GLOW_TAU;   /* wrapped: the SH4 sin/cos table overflows past ~2e5 rad */
    perp_basis(axis, u, v);
    /* the colour at full level: edge mixed toward the core by the core tuner, then tinted */
    float core_c[3], edge_c[3];
    for (int k = 0; k < 3; k++) {
        edge_c[k] = jet_edge[k];
        core_c[k] = sh4der_lerp_(jet_edge[k], jet_core[k], t->core);
    }
    for (int r = 0; r < JET_GLOW_RINGS; r++) {
        const float ax = r == 0 ? 0.0f : 1.0f;                       /* 0 at the nozzle, 1 at the far end */
        const float ring_r = r0 * (r == 0 ? 1.0f : JET_GLOW_TIP);
        const float fall = r == 0 ? 1.0f : 0.0f;   /* the far end fades out: 1 - ax^softness, and ax is 1 on the far ring, so 0 for every softness (C99 pow(1, y) = 1) */
        for (int s = 0; s < JET_GLOW_SIDES; s++) {
            const float ang = JET_GLOW_TAU * (float)s / (float)JET_GLOW_SIDES;
            float sn, cs, p[3], k, shimmer, streak, mix, rgb[3];
            sh4der_sincos_(ang, &sn, &cs);
            for (int c = 0; c < 3; c++)
                p[c] = origin[c] + axis[c] * (len * ax) + (u[c] * cs + v[c] * sn) * ring_r;
            /* XF_ENGINE's shimmer: a per-vertex sine along the plume (level.c xform_chunk), the phase from the position */
            float sh_s, sh_c;
            sh4der_sincos_(shimmer_clock + (p[0] + p[1] + p[2]) * JET_GLOW_SHIMMER_X, &sh_s, &sh_c);
            shimmer = 0.86f + 0.14f * sh_s;
            sh4der_sincos_(ang * (float)JET_GLOW_STREAK_LINES, &sh_s, &sh_c);
            streak = 1.0f + t->streak * 0.5f * sh_c;   /* a faint line round the plume; 1 (no change) when the tuner is 0 */
            k = clampf(kg * fall * shimmer * streak, 0.0f, 1.0f);
            mix = k * k;
            for (int c = 0; c < 3; c++)
                rgb[c] = (edge_c[c] + (core_c[c] - edge_c[c]) * mix) * k * t->tint[c];
            jet_glow_vtx_t *o = &out[r * JET_GLOW_SIDES + s];
            memcpy(o->xyz, p, sizeof p);
            o->argb = pack_argb(t->opacity * k, rgb);
        }
    }
    return JET_GLOW_VERTS;
}

float jet_glow_radius_cap(float radius, float px_per_wu, float max_px) {
    if (!(radius > 0.0f) || !(px_per_wu > 0.0f) || !(max_px > 0.0f)) return radius;
    const float cap = max_px / px_per_wu;
    return radius < cap ? radius : cap;
}
