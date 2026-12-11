/* JET GLOW: the maths of src/jet_glow.h. SH4ZAM first (sh4der_core.h's helpers: sh4der_sincos_, sh4der_norm3_, sh4der_cross_, sh4der_sat_, sh4der_lerp_),
 * one pow per glow (never per vertex). The look numbers are parity's (docs/archive/graphics/JET_GLOW.md section 3). */
#include "jet_glow.h"

#include <math.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>   /* shz_fabsf (SH4ZAM sweep b1) */
#include "sh4der_core.h"
#include "finite_f32.h"
#include "dce_mem.h"

#define JET_GLOW_TIP 0.61f          /* the far ring's radius as a fraction of the nozzle's (parity: 0.57-0.65, jet 0.57, hover 0.65) */
#define JET_GLOW_STREAK_LINES 6     /* the faint streak: this many lines round the plume (her tuner, off by default) */
#define JET_GLOW_SHIMMER_K 9.0f     /* the XF_ENGINE shimmer rate (level.c: fx_time * 9) */
#define JET_GLOW_SHIMMER_X 2.3f     /* and its phase along the plume (level.c: (x + y + z) * 2.3) */
#define JET_GLOW_TAU 6.2831853f

/* The edge colour: low-saturation lavender-blue (parity: lavender body saturation 0.19-0.26, hue 219-230; 0.2-0.25 at the edge). The core: near white
 * with a pink tint (parity: rgb 0.58-0.71 / 0.53-0.66 / 0.55-0.69, saturation 0.07-0.09). */
static const float jet_edge[3] = { 0.42f, 0.48f, 0.62f };
static const float jet_core[3] = { 1.00f, 0.90f, 0.95f };

/* A NaN or an infinity fills with the default value (shz_clampf would give a bound). By the bits (finite_f32.h): the game builds with -ffinite-math-only, under which `v == v` folds to 1. */
static __attribute__((noinline)) float range_or(float v, float def, float lo, float hi) {
    if (!finite_f32(v)) return def;
    return shz_clampf(v, lo, hi);
}

void jet_glow_defaults(jet_glow_tune_t *t) {
    t->opacity = 0.85f;         /* Gouache 2026-11-08, variant E: 0.6 with the other cuts erased the plume */
    t->key_gain = 1.0f;
    t->key_gamma = 1.0f;
    t->tint[0] = t->tint[1] = t->tint[2] = 1.0f;
    t->length = 1.0f;
    t->softness = 0.5f;         /* Gouache 2026-11-08, variant E: middle ring 0.5^0.5 = 0.71 ('s was 0.67); 2.3 gave 0.20 and the plume vanished */
    t->core = 0.6f;
    t->streak = 0.0f;           /* OFF by default: 2026-10-30 */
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

/* 0.5^softness, the middle ring's level: libm powf (shz_powf is off by up to 29 of 255 steps here, F-SH4ZAM-SWEEP), once per knob change (one tuner for every glow) */
static float mid_pow(float softness) {
    static float last_s = -1.0f, last_p;
    if (softness != last_s) { last_s = softness; last_p = powf(0.5f, softness); }
    return last_p;
}

int jet_glow_build(const jet_glow_tune_t *t, const float origin[3], const float axis[3], float length, float radius, float level, float tick,
                   const float eye[3], jet_glow_vtx_t out[JET_GLOW_VERTS]) {
    float u[3], v[3], level_k, kg, len, r0;
    jet_glow_tune_t tn = *t;   /* the caller's tune may be unclamped (a NaN): build reads the clamped copy */
    t = &tn;
    jet_glow_clamp(&tn);
    if (!t->on || !(level > 0.0f) || !(length > 0.0f) || !(radius > 0.0f)) return 0;   /* NaN fails each test: no glow */
    level_k = shz_clampf(level * t->key_gain, 0.0f, 4.0f);
    /* one pow per glow, not per vertex; libm powf, not shz_powf (exact only at gamma 1, up to 29 of 255 brightness steps off over the tuner's 0.5..3:
     * visible, F-SH4ZAM-SWEEP); the default gamma 1 skips it */
    kg = shz_clampf(level_k, 0.0f, 1.0f);
    if (t->key_gamma != 1.0f) kg = powf(kg, t->key_gamma);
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
    const float mid_fall = mid_pow(t->softness);
    for (int r = 0; r < JET_GLOW_RINGS; r++) {
        const float ax = (float)r / (float)(JET_GLOW_RINGS - 1);       /* 0 at the nozzle, 0.5, 1 at the far end */
        const float ring_r = r0 * sh4der_lerp_(1.0f, JET_GLOW_TIP, ax);   /* the straight cone: the middle ring on the line between the other two */
        const float fall = r == 0 ? 1.0f : r == JET_GLOW_RINGS - 1 ? 0.0f : mid_fall;   /* (1 - ax)^softness: 1, 0.5^softness, 0 */
        const float dim = r == 0 ? JET_GLOW_DISC : 1.0f;   /* the disc level: on the alpha only (the ramp's colour x alpha is about k^3, so a factor in k would compound) */
        for (int s = 0; s < JET_GLOW_SIDES; s++) {
            const float ang = JET_GLOW_TAU * (float)s / (float)JET_GLOW_SIDES;
            float sn, cs, p[3], k, shimmer, streak, mix, rgb[3], facing = 1.0f;
            sh4der_sincos_(ang, &sn, &cs);
            const shz_vec3_t nrm = shz_vec3_add(shz_vec3_scale(shz_vec3_init(u[0], u[1], u[2]), cs), shz_vec3_scale(shz_vec3_init(v[0], v[1], v[2]), sn));   /* the ring normal (unit: u, v orthonormal) */
            const shz_vec3_t pv = shz_vec3_add(shz_vec3_add(shz_vec3_init(origin[0], origin[1], origin[2]), shz_vec3_scale(shz_vec3_init(axis[0], axis[1], axis[2]), len * ax)),
                                               shz_vec3_scale(nrm, ring_r));
            p[0] = pv.x; p[1] = pv.y; p[2] = pv.z;
            if (eye) {   /* the facing fade: |cos| of the ring normal and the view ray */
                const shz_vec3_t ray = shz_vec3_sub(shz_vec3_init(eye[0], eye[1], eye[2]), pv);
                const float d2 = shz_vec3_dot(ray, ray);
                facing = d2 > 1.0e-12f ? shz_fabsf(shz_vec3_dot(nrm, ray)) * shz_inv_sqrtf(d2) : 0.0f;
            }
            /* XF_ENGINE's shimmer: a per-vertex sine along the plume (level.c xform_chunk), the phase from the position */
            float sh_s, sh_c;
            sh4der_sincos_(shimmer_clock + (p[0] + p[1] + p[2]) * JET_GLOW_SHIMMER_X, &sh_s, &sh_c);
            shimmer = 0.86f + 0.14f * sh_s;
            sh4der_sincos_(ang * (float)JET_GLOW_STREAK_LINES, &sh_s, &sh_c);
            streak = 1.0f + t->streak * 0.5f * sh_c;   /* a faint line round the plume; 1 (no change) when the tuner is 0 */
            k = shz_clampf(kg * fall * shimmer * streak, 0.0f, 1.0f);
            mix = k * k;
            for (int c = 0; c < 3; c++)
                rgb[c] = sh4der_lerp_(edge_c[c], core_c[c], mix) * k * t->tint[c];
            jet_glow_vtx_t *o = &out[r * JET_GLOW_SIDES + s];
            dce_memcpy(o->xyz, p, sizeof p);
            o->argb = pack_argb(t->opacity * k * dim * facing, rgb);   /* the disc and the facing fade scale the alpha alone: linear in the sum */
        }
    }
    return JET_GLOW_VERTS;
}

static shz_vec3_t vtx_at(const uint8_t *vb, uint32_t i) {
    float p[3];
    dce_memcpy(p, vb + i * 24u, sizeof p);
    return shz_vec3_init(p[0], p[1], p[2]);
}

int jet_glow_part_nozzles(const uint8_t *vb, uint32_t count, const float (*marks)[3], unsigned marks_n, uint8_t fade_src, jet_nozzle_t *out, unsigned room) {
    uint8_t node[JET_GLOW_PART_NODES];
    unsigned nodes = 0;
    if (!vb || !count || !marks || !marks_n) return -1;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t nd = vb[i * 24u + 20u];
        unsigned k = 0;
        while (k < nodes && node[k] != nd) k++;
        if (k == nodes) {
            if (nodes == JET_GLOW_PART_NODES) return -1;
            node[nodes++] = nd;
        }
    }
    if (nodes > room) return -2;
    for (unsigned k = 0; k < nodes; k++) {
        shz_vec3_t lo = shz_vec3_init(1e20f, 1e20f, 1e20f), hi = shz_vec3_init(-1e20f, -1e20f, -1e20f);
        unsigned n = 0;
        for (uint32_t i = 0; i < count; i++) {
            if (vb[i * 24u + 20u] != node[k]) continue;
            const shz_vec3_t p = vtx_at(vb, i);
            lo = shz_vec3_minv(lo, p);
            hi = shz_vec3_maxv(hi, p);
            n++;
        }
        if (n < 4) return -1;
        const shz_vec3_t ext = shz_vec3_sub(hi, lo);
        int ax = 0;   /* the longest side of the pod's box: the end quarters are cut along it */
        for (int c = 1; c < 3; c++) if (ext.e[c] > ext.e[ax]) ax = c;
        if (!(ext.e[ax] > 1.0e-6f)) return -1;
        const float inv_len = shz_invf(ext.e[ax]);
        shz_vec3_t sum[2] = { shz_vec3_init(0.0f, 0.0f, 0.0f), shz_vec3_init(0.0f, 0.0f, 0.0f) };
        unsigned cnt[2] = { 0, 0 };
        for (uint32_t i = 0; i < count; i++) {   /* the two end quarters: their centres */
            if (vb[i * 24u + 20u] != node[k]) continue;
            const shz_vec3_t p = vtx_at(vb, i);
            const float t = (p.e[ax] - lo.e[ax]) * inv_len;
            const int e = t < 0.25f ? 0 : t > 0.75f ? 1 : -1;
            if (e < 0) continue;
            sum[e] = shz_vec3_add(sum[e], p);
            cnt[e]++;
        }
        if (!cnt[0] || !cnt[1]) return -1;
        const shz_vec3_t c[2] = { shz_vec3_scale(sum[0], shz_invf((float)cnt[0])), shz_vec3_scale(sum[1], shz_invf((float)cnt[1])) };
        float rr[2] = { 0.0f, 0.0f };
        for (uint32_t i = 0; i < count; i++) {   /* their mean radius about the box axis */
            if (vb[i * 24u + 20u] != node[k]) continue;
            const shz_vec3_t p = vtx_at(vb, i);
            const float t = (p.e[ax] - lo.e[ax]) * inv_len;
            const int e = t < 0.25f ? 0 : t > 0.75f ? 1 : -1;
            if (e < 0) continue;
            shz_vec3_t d = shz_vec3_sub(p, c[e]);
            d.e[ax] = 0.0f;
            rr[e] += shz_sqrtf(shz_vec3_magnitude_sqr(d));   /* not shz_vec3_magnitude: tests/test_zero_vector.py */
        }
        rr[0] *= shz_invf((float)cnt[0]);
        rr[1] *= shz_invf((float)cnt[1]);
        const int nz = rr[0] >= rr[1] ? 0 : 1;   /* the larger end is the nozzle (DATA: the marker sits there on all 8 Pelican pods; the marker test below holds it) */
        const shz_vec3_t line = shz_vec3_sub(c[1 - nz], c[nz]);
        const float l2 = shz_vec3_magnitude_sqr(line);
        if (!(l2 > 1.0e-12f)) return -1;
        int hit = 0;
        for (unsigned j = 0; j < marks_n && !hit; j++) {
            const shz_vec3_t d = shz_vec3_sub(shz_vec3_init(marks[j][0], marks[j][1], marks[j][2]), c[nz]);
            hit = shz_vec3_magnitude_sqr(d) <= JET_GLOW_MARKER_NEAR * JET_GLOW_MARKER_NEAR;
        }
        if (!hit) return -1;
        const float l = shz_sqrtf(l2);
        const shz_vec3_t a = shz_vec3_scale(line, shz_invf(l));
        jet_nozzle_t *j = &out[k];
        dce_memcpy(j->origin, c[nz].e, sizeof j->origin);
        dce_memcpy(j->axis, a.e, sizeof j->axis);
        j->length = l;
        j->radius = rr[nz];
        j->node = node[k];
        j->fade_src = fade_src;
    }
    return (int)nodes;
}

float jet_glow_radius_cap(float radius, float px_per_wu, float max_px) {
    if (!(radius > 0.0f) || !(px_per_wu > 0.0f) || !(max_px > 0.0f)) return radius;
    const float cap = max_px / px_per_wu;
    return radius < cap ? radius : cap;
}
