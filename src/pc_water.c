/* Halo PC water, waterfall, stream, and ice shader math (src/pc_water.h).
 * SH4ZAM + KOSMOS Maths throughout; signed int float casts avoid SH-4 FPSCR double-precision
 * transitions. Natural 4-byte alignment on every vector and output struct. */
#include "pc_water.h"

#include <ksma_exp.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define PC_WATER_TAU (2.0f * SHZ_F_PI)
#define PC_WATER_INV_255 (1.0f / 255.0f)
#define PC_WATER_WF_INV_HEIGHT (1.0f / (PC_WATER_TIMB_WF_Z_MAX - PC_WATER_TIMB_WF_Z_MIN))

/* Mean RGB of PC Ice Fields reflection cube (cube map forerunner interiors, 64x64 r5g6b5). */
static const float pc_ice_cube_mean[3] = {
    0.1386f,
    0.1516f,
    0.1436f
};

/* Signed-int conversion avoids FPSCR.PR mode switches on SH-4 (same rule as ocean_water.c). */
static inline unsigned pc_water_fu(float f) {
    return (unsigned)(int)f;
}

static inline float pc_water_uf(unsigned u) {
    return (float)(int)u;
}

static uint32_t pc_water_pack_argb(float a, float r, float g, float b) {
    const unsigned ca = pc_water_fu(shz_fmaf(shz_saturatef(a), 255.0f, 0.5f));
    const unsigned cr = pc_water_fu(shz_fmaf(shz_saturatef(r), 255.0f, 0.5f));
    const unsigned cg = pc_water_fu(shz_fmaf(shz_saturatef(g), 255.0f, 0.5f));
    const unsigned cb = pc_water_fu(shz_fmaf(shz_saturatef(b), 255.0f, 0.5f));
    return (ca << 24) | (cr << 16) | (cg << 8) | cb;
}

static float pc_water_wrap_rad(float cycles) {
    return shz_fractf(cycles) * PC_WATER_TAU;
}

void ocean_sky_deathisland(ocean_sky_t *sky) {
    /* sky\clear afternoon light 0: yaw 50 deg (0.872665 rad), pitch 35 deg (0.610865 rad). */
    sky->sun[0] = 0.52654078f;
    sky->sun[1] = 0.62750687f;
    sky->sun[2] = 0.57357644f;
    /* Light 0 color (power 1.7); kept unclipped to preserve warm yellow-white tint. */
    sky->sun_rgb[0] = 0.9059f;
    sky->sun_rgb[1] = 0.8941f;
    sky->sun_rgb[2] = 0.7961f;
    /* Clean bright coastal afternoon sky blues (zenith/mid/horizon) matching b30 tropical water tone. */
    sky->zenith[0] = 0.04f;
    sky->zenith[1] = 0.14f;
    sky->zenith[2] = 0.58f;
    sky->mid[0] = 0.16f;
    sky->mid[1] = 0.34f;
    sky->mid[2] = 0.74f;
    sky->horizon[0] = 0.46f;
    sky->horizon[1] = 0.58f;
    sky->horizon[2] = 0.80f;
    sky->sea_z = PC_WATER_DEATHISLAND_SEA_Z;
}

void pc_deathisland_ocean_params(ocean_params_t *p, float *sea_off, int *lift_cm) {
    p->tris = 792;
    p->source = OCEAN_SRC_SKY;
    p->reflect = 0.95f;
    p->fresnel_power = 6.0f;
    p->env_mix = 0.80f;
    p->horizon_lift = PC_WATER_DI_HORIZON_LIFT;
    p->body_gain = 6.8f;
    p->glint_width = 95.0f;
    p->glint_strength = 1.10f;
    p->transmission = 1.85f;
    p->wave_scale = 2.2f;
    p->swell = 1.15f;
    p->ripple = 0.95f;
    p->ripple_speed = 0.8f;
    p->wave_dir = 278.0f;
    p->ripple_dir = 98.0f;
    p->calm_width = 18.0f;
    p->calm_strength = PC_WATER_DI_CALM_STRENGTH;
    p->near_wave = 1.0f;
    p->offshore_wave = 2.6f;
    if (sea_off) *sea_off = PC_WATER_DEATHISLAND_SEA_OFF;
    if (lift_cm) *lift_cm = 0;
}

int pc_deathisland_env_part_keep(const float *verts, unsigned stride_floats, unsigned count) {
    unsigned i;
    if (!verts || stride_floats < 3u || count == 0u) return 0;
    for (i = 0u; i < count; ++i) {
        const float *v = verts + i * stride_floats;
        const float m2 = shz_mag_sqr3f(v[0], v[1], v[2]);
        if (m2 > 1.0e-12f && v[2] * shz_inv_sqrtf_fsrra(m2) > PC_WATER_DI_ENV_EL_SIN_MIN)
            return 1;
    }
    return 0;
}

void ocean_sky_gephyrophobia(ocean_sky_t *sky) {
    /* sky\dusk\dusk light 0: yaw -138 deg (-2.408554 rad), pitch 26 deg (0.453786 rad). */
    sky->sun[0] = -0.66793414f;
    sky->sun[1] = -0.60141060f;
    sky->sun[2] = 0.43837115f;
    /* Light 0 color (0.8745, 0.8667, 0.8235) x power 1.1, matching ocean_sky_a30. */
    sky->sun_rgb[0] = 0.9620f;
    sky->sun_rgb[1] = 0.9533f;
    sky->sun_rgb[2] = 0.9059f;
    /* Dome zenith and mid bands from sky\dusk\bitmaps\sky dusk. */
    sky->zenith[0] = 0.1144f;
    sky->zenith[1] = 0.1732f;
    sky->zenith[2] = 0.2966f;
    sky->mid[0] = 0.1509f;
    sky->mid[1] = 0.2007f;
    sky->mid[2] = 0.3211f;
    /* sky\dusk\dusk outdoor fog color and [swat] water dusk mean z (-52.9750 wu). */
    sky->horizon[0] = 0.3725f;
    sky->horizon[1] = 0.4039f;
    sky->horizon[2] = 0.5529f;
    sky->sea_z = PC_WATER_GEPHY_SEA_Z;
}

void pc_timberland_waterfall_eval(float time_s, pc_waterfall_frame_t *out) {
    const float rad_fast = pc_water_wrap_rad(time_s * 0.625f);
    const float rad_slow = pc_water_wrap_rad(time_s * 0.275f);
    const shz_sincos_t sc_fast = shz_sincosf(rad_fast);
    const shz_sincos_t sc_slow = shz_sincosf(rad_slow);
    const float shimmer = shz_fmaf(0.08f, sc_fast.sin, shz_fmaf(0.04f, sc_slow.cos, 0.96f));

    out->layer_a.du = 0.0f;
    out->layer_a.dv = shz_fractf(time_s * PC_WATER_TIMB_WF_INV_PERIOD_A);
    out->layer_a.scale_u = PC_WATER_TIMB_WF_SCALE_U;
    out->layer_a.scale_v = PC_WATER_TIMB_WF_SCALE_V;
    out->layer_a.offset_u = 0.0f;
    out->layer_a.offset_v = PC_WATER_TIMB_WF_OFFSET_V;

    out->layer_b.du = 0.0f;
    out->layer_b.dv = shz_fractf(time_s * PC_WATER_TIMB_WF_INV_PERIOD_B);
    out->layer_b.scale_u = PC_WATER_TIMB_WF_SCALE_U;
    out->layer_b.scale_v = PC_WATER_TIMB_WF_SCALE_V;
    out->layer_b.offset_u = 0.0f;
    out->layer_b.offset_v = PC_WATER_TIMB_WF_OFFSET_V;

    out->foam_gain = shz_clampf(shimmer, 0.80f, 1.15f);
    out->mist_phase = rad_fast;
}

void pc_timberland_stream_eval(float time_s, pc_stream_frame_t *out) {
    const float rad = pc_water_wrap_rad(time_s * 0.35f);
    const shz_sincos_t sc = shz_sincosf(rad);

    out->layer.du = 0.0f;
    out->layer.dv = shz_fractf(time_s * PC_WATER_TIMB_STREAM_INV_PERIOD);
    out->layer.scale_u = PC_WATER_TIMB_STREAM_SCALE_U;
    out->layer.scale_v = PC_WATER_TIMB_STREAM_SCALE_V;
    out->layer.offset_u = 0.0f;
    out->layer.offset_v = 0.0f;
    out->ripple_gain = shz_fmaf(0.06f, sc.sin, 0.98f);
}

void pc_flow_scroll_uv(const pc_flow_layer_t *layer,
                       float base_u,
                       float base_v,
                       float *out_u,
                       float *out_v) {
    *out_u = shz_fmaf(base_u, layer->scale_u, layer->offset_u + layer->du);
    *out_v = shz_fmaf(base_v, layer->scale_v, layer->offset_v + layer->dv);
}

void pc_waterfall_baked_uv_offset(const pc_waterfall_frame_t *wf,
                                  int layer_idx,
                                  float *out_du,
                                  float *out_dv) {
    if (layer_idx) {
        *out_du = wf->layer_b.du;
        *out_dv = shz_fractf(wf->layer_b.dv + wf->layer_b.offset_v);
    } else {
        *out_du = wf->layer_a.du;
        *out_dv = wf->layer_a.dv;
    }
}

void pc_waterfall_baked_tint(const pc_waterfall_frame_t *wf,
                             int layer_idx,
                             const float pos[3],
                             uint32_t baked_argb,
                             float brightness,
                             float out_rgb[3],
                             uint32_t *out_argb) {
    const float bk = brightness * PC_WATER_INV_255;
    const float br = pc_water_uf((baked_argb >> 16) & 255u) * bk;
    const float bg = pc_water_uf((baked_argb >> 8) & 255u) * bk;
    const float bb = pc_water_uf(baked_argb & 255u) * bk;
    const float ba = pc_water_uf((baked_argb >> 24) & 255u) * PC_WATER_INV_255;
    const float h_norm = shz_saturatef((pos[2] - PC_WATER_TIMB_WF_Z_MIN) * PC_WATER_WF_INV_HEIGHT);
    const float splash_zone = 1.0f - h_norm;
    const float splash_sq = splash_zone * splash_zone;
    const float wave_in = shz_fmaf(pos[2], 0.37f, shz_fmaf(pos[0], 0.21f, wf->mist_phase));
    const shz_sincos_t sc = shz_sincosf(pc_water_wrap_rad(wave_in * (1.0f / PC_WATER_TAU)));
    float r, g, b, a;

    if (layer_idx) {
        /* Layer B (additive foam sheen): crisp bright white-cyan cascading streaks & frothy splash pool glow. */
        const float gain = shz_fmaf(0.42f, splash_sq, shz_fmaf(0.10f, sc.sin, 1.05f * wf->foam_gain));
        r = shz_saturatef(br * gain * 0.92f);
        g = shz_saturatef(bg * gain * 0.98f);
        b = shz_saturatef(bb * gain * 1.05f);
        a = shz_saturatef(ba * shz_fmaf(0.20f, splash_sq, 0.52f));
    } else {
        /* Layer A (alpha blend body): cool glacial blue-white rushing water with unclipped upper contrast & bright splash. */
        const float gain = shz_fmaf(0.26f, splash_sq, shz_fmaf(0.06f, sc.sin, 0.98f * wf->foam_gain));
        r = shz_saturatef(br * gain * 0.82f);
        g = shz_saturatef(bg * gain * 0.95f);
        b = shz_saturatef(bb * gain * 1.08f);
        a = shz_saturatef(ba * 0.80f);
    }

    if (out_rgb) {
        out_rgb[0] = r;
        out_rgb[1] = g;
        out_rgb[2] = b;
    }
    if (out_argb) *out_argb = pc_water_pack_argb(a, r, g, b);
}

void pc_stream_baked_uv_offset(const pc_stream_frame_t *st, float *out_du, float *out_dv) {
    *out_du = st->layer.du;
    *out_dv = st->layer.dv;
}

void pc_stream_baked_tint_layer(const pc_stream_frame_t *st,
                                int layer_idx,
                                const float pos[3],
                                uint32_t baked_argb,
                                float brightness,
                                float out_rgb[3],
                                uint32_t *out_argb) {
    const float bk = brightness * PC_WATER_INV_255;
    const float br = pc_water_uf((baked_argb >> 16) & 255u) * bk;
    const float bg = pc_water_uf((baked_argb >> 8) & 255u) * bk;
    const float bb = pc_water_uf(baked_argb & 255u) * bk;
    const float ba = pc_water_uf((baked_argb >> 24) & 255u) * PC_WATER_INV_255;
    const float spatial = shz_fmaf(pos[1], 0.08f, shz_fmaf(pos[0], 0.05f, st->layer.dv));
    const shz_sincos_t sc = shz_sincosf(pc_water_wrap_rad(spatial));
    float r, g, b, a;

    if (layer_idx) {
        /* Layer B (additive ripple sparkle): cool silver-cyan surface sheen along the current. */
        const float shimmer = shz_fmaf(0.18f, sc.sin, 0.85f * st->ripple_gain);
        r = shz_saturatef(br * shimmer * 0.82f);
        g = shz_saturatef(bg * shimmer * 0.96f);
        b = shz_saturatef(bb * shimmer * 1.12f);
        a = shz_saturatef(ba * shz_fmaf(0.08f, sc.cos, 0.32f));
    } else {
        /* Layer A (alpha blend body): clear alpine blue-teal creek tint letting the bed show softly through. */
        const float gain = shz_fmaf(0.06f, sc.cos, 1.12f * st->ripple_gain);
        r = shz_saturatef(br * gain * 0.72f);
        g = shz_saturatef(bg * gain * 0.94f);
        b = shz_saturatef(bb * gain * 1.06f);
        a = shz_saturatef(ba * 0.68f);
    }

    if (out_rgb) {
        out_rgb[0] = r;
        out_rgb[1] = g;
        out_rgb[2] = b;
    }
    if (out_argb) *out_argb = pc_water_pack_argb(a, r, g, b);
}

void pc_stream_baked_tint(const pc_stream_frame_t *st,
                          const float pos[3],
                          uint32_t baked_argb,
                          float brightness,
                          float out_rgb[3],
                          uint32_t *out_argb) {
    pc_stream_baked_tint_layer(st, 0, pos, baked_argb, brightness, out_rgb, out_argb);
}

void pc_waterfall_vertex_scroll(const pc_waterfall_frame_t *wf,
                                int layer_idx,
                                const float pos[3],
                                float base_u,
                                float base_v,
                                float mask_alpha,
                                float *out_u,
                                float *out_v,
                                uint32_t *out_argb) {
    const pc_flow_layer_t *ly = layer_idx ? &wf->layer_b : &wf->layer_a;
    const float h_norm = shz_saturatef((pos[2] - PC_WATER_TIMB_WF_Z_MIN) * PC_WATER_WF_INV_HEIGHT);
    const float splash_zone = 1.0f - h_norm;
    const float wave_in = shz_fmaf(pos[2], 0.37f, shz_fmaf(pos[0], 0.21f, wf->mist_phase));
    const shz_sincos_t sc = shz_sincosf(pc_water_wrap_rad(wave_in * (1.0f / PC_WATER_TAU)));
    const float pulse = shz_fmaf(0.10f, sc.sin, wf->foam_gain);
    const float layer_weight = layer_idx ? 0.78f : 1.0f;
    const float foam = shz_saturatef(shz_fmaf(0.22f, splash_zone, 0.78f) * pulse * layer_weight);
    const float r = shz_saturatef(foam * 0.95f);
    const float g = shz_saturatef(foam * 0.98f);
    const float b = shz_saturatef(foam);
    const float alpha = shz_saturatef(mask_alpha * layer_weight);

    pc_flow_scroll_uv(ly, base_u, base_v, out_u, out_v);
    *out_argb = pc_water_pack_argb(alpha, r, g, b);
}

void pc_stream_vertex_scroll(const pc_stream_frame_t *st,
                             const float pos[3],
                             float base_u,
                             float base_v,
                             float mask_alpha,
                             uint32_t base_rgb,
                             float *out_u,
                             float *out_v,
                             uint32_t *out_argb) {
    const float br = pc_water_uf((base_rgb >> 16) & 255u) * PC_WATER_INV_255;
    const float bg = pc_water_uf((base_rgb >> 8) & 255u) * PC_WATER_INV_255;
    const float bb = pc_water_uf(base_rgb & 255u) * PC_WATER_INV_255;
    const float spatial = shz_fmaf(pos[1], 0.08f, shz_fmaf(pos[0], 0.05f, st->layer.dv));
    const shz_sincos_t sc = shz_sincosf(pc_water_wrap_rad(spatial));
    const float gain = shz_fmaf(0.05f, sc.cos, st->ripple_gain);
    const float r = shz_saturatef(br * gain);
    const float g = shz_saturatef(bg * gain);
    const float b = shz_saturatef(bb * gain);

    pc_flow_scroll_uv(&st->layer, base_u, base_v, out_u, out_v);
    *out_argb = pc_water_pack_argb(shz_saturatef(mask_alpha), r, g, b);
}

void pc_ice_params_get(pc_ice_surface_t surface, pc_ice_params_t *out) {
    static const pc_ice_params_t presets[PC_ICE_SURFACE_COUNT] = {
        {
            { 0.6863f, 0.7843f, 0.7882f },
            { 1.0000f, 1.0000f, 1.0000f },
            0.50f,
            0.60f,
            0.40f,
            40.0f,
            75.0f
        },
        {
            { 0.8275f, 0.8196f, 0.7608f },
            { 0.6902f, 0.7333f, 0.7412f },
            0.30f,
            0.30f,
            0.20f,
            40.0f,
            75.0f
        },
        {
            { 0.8275f, 0.8196f, 0.7608f },
            { 0.6902f, 0.7333f, 0.7412f },
            0.50f,
            0.70f,
            0.40f,
            60.0f,
            200.0f
        }
    };
    const int idx = (surface >= 0 && surface < PC_ICE_SURFACE_COUNT) ? (int)surface : 0;
    dce_memcpy(out, &presets[idx], sizeof(*out));
}

void pc_ice_sun_dir(float sun_dir[3]) {
    /* sky\sky_icefields light 0: yaw -22 deg (-0.383972 rad), pitch 35 deg (0.610865 rad). */
    sun_dir[0] = 0.75950455f;
    sun_dir[1] = -0.30685975f;
    sun_dir[2] = 0.57357644f;
}

void pc_ice_fresnel_sheen(const pc_ice_params_t *params,
                          const float normal[3],
                          const float view_dir[3],
                          const float light_dir[3],
                          pc_ice_sheen_t *out) {
    const shz_vec3_t n = shz_vec3_normalize_safe(shz_vec3_init(normal[0], normal[1], normal[2]));
    const shz_vec3_t v = shz_vec3_normalize_safe(
        shz_vec3_init(view_dir[0], view_dir[1], view_dir[2]));
    const shz_vec3_t l = shz_vec3_normalize_safe(
        shz_vec3_init(light_dir[0], light_dir[1], light_dir[2]));
    const shz_vec3_t h = shz_vec3_normalize_safe(shz_vec3_add(v, l));
    const float ndotv = shz_saturatef(shz_vec3_dot(n, v));
    const float ndotl = shz_saturatef(shz_vec3_dot(n, l));
    const float ndoth = shz_saturatef(shz_vec3_dot(n, h));
    const float grazing = 1.0f - ndotv;
    const float fresnel_pow = shz_powif(grazing, 5);
    const float fresnel = shz_fmaf(1.0f - PC_ICE_FRESNEL_F0, fresnel_pow, PC_ICE_FRESNEL_F0);
    const float refl_b = shz_lerpf(params->perp_brightness, params->para_brightness, fresnel_pow);
    const float lobe = ksma_expf(
        shz_fmaf(ndoth, PC_ICE_SPEC_EXPONENT, -PC_ICE_SPEC_EXPONENT));
    const float lit_gate = shz_saturatef(ndotl * 4.0f);
    const float spec = params->spec_brightness * lobe * lit_gate;
    int c;

    for (c = 0; c < 3; ++c) {
        const float tint = shz_lerpf(params->perp_color[c], params->para_color[c], grazing);
        const float env_term = pc_ice_cube_mean[c] * tint * refl_b;
        const float spec_tint = shz_lerpf(tint, 1.0f, 0.5f);
        out->rgb[c] = shz_saturatef(shz_fmaf(spec, spec_tint, env_term));
    }
    out->fresnel = fresnel;
    out->specular = spec;
    out->oargb = pc_water_pack_argb(0.0f, out->rgb[0], out->rgb[1], out->rgb[2]) & 0x00ffffffu;
}

void pc_ice_spec_glint(const pc_ice_params_t *params,
                       const float normal[3],
                       const float view_dir[3],
                       const float sun_dir[3],
                       float scale,
                       float *out_r,
                       float *out_g,
                       float *out_b) {
    const shz_vec3_t n = shz_vec3_normalize_safe(shz_vec3_init(normal[0], normal[1], normal[2]));
    const shz_vec3_t v = shz_vec3_normalize_safe(
        shz_vec3_init(view_dir[0], view_dir[1], view_dir[2]));
    const shz_vec3_t l = shz_vec3_normalize_safe(
        shz_vec3_init(sun_dir[0], sun_dir[1], sun_dir[2]));
    const shz_vec3_t h = shz_vec3_normalize_safe(shz_vec3_add(v, l));
    const float ndotv = shz_saturatef(shz_vec3_dot(n, v));
    const float ndotl = shz_saturatef(shz_vec3_dot(n, l));
    const float ndoth = shz_saturatef(shz_vec3_dot(n, h));
    const float grazing = 1.0f - ndotv;
    const float fresnel_pow = shz_powif(grazing, 5);
    const float lobe = ksma_expf(
        shz_fmaf(ndoth, PC_ICE_SPEC_EXPONENT, -PC_ICE_SPEC_EXPONENT));
    const float lit_gate = shz_saturatef(ndotl * 4.0f);
    const float spec = params->spec_brightness * lobe * lit_gate;
    const float rim = 0.08f * fresnel_pow * params->para_brightness;
    const float tr = shz_lerpf(params->perp_color[0], params->para_color[0], grazing);
    const float tg = shz_lerpf(params->perp_color[1], params->para_color[1], grazing);
    const float tb = shz_lerpf(params->perp_color[2], params->para_color[2], grazing);

    *out_r = shz_fmaf(spec, shz_lerpf(tr, 1.0f, 0.5f), rim * tr) * scale;
    *out_g = shz_fmaf(spec, shz_lerpf(tg, 1.0f, 0.5f), rim * tg) * scale;
    *out_b = shz_fmaf(spec, shz_lerpf(tb, 1.0f, 0.5f), rim * tb) * scale;
}
