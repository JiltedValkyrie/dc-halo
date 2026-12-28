/* Halo PC water, waterfall, stream, and ice shader helpers built on ocean_water.h.
 * Pure SH4ZAM / KOSMOS Maths (no KOS or PVR calls), host testable and SH-4 aligned.
 * Sky, sea-level, scroll, and ice parameters come directly from PC retail v7 map tags
 * audited by tools/assets/pc_water_audit.py. */
#ifndef PC_WATER_H
#define PC_WATER_H

#include <stdint.h>

#include "ocean_water.h"

/* Death Island: sky\clear afternoon (yaw 50 deg, pitch 35 deg), outdoor water fog plane
 * and [swat] levels\b30\shaders\water / distant water at z = 1.666040 wu.
 * Effective sea_z = 1.666040 - 0.09 = 1.576040 wu: above underwater bed (<= 1.5624 wu)
 * and cleanly below 100% of shoreline surf waves (1.5830..1.7394 wu). */
#define PC_WATER_DEATHISLAND_SEA_Z 1.666040f
#define PC_WATER_DEATHISLAND_SEA_OFF -0.09f
#define PC_WATER_DI_WAVES_Z_MIN 1.5830f
#define PC_WATER_DI_WAVES_Z_MAX 1.7394f
#define PC_WATER_DI_UNDERWATER_Z_MAX 1.5624f
#define PC_WATER_DI_HORIZON_LIFT 4.0f
#define PC_WATER_DI_CALM_STRENGTH 0.08f
#define PC_WATER_DI_ENV_EL_SIN_MIN 0.06f
#define PC_WATER_DEATHISLAND_SUN_AZ_DEG 50
#define PC_WATER_DEATHISLAND_SUN_EL_DEG 35
#define PC_WATER_DI_SHORE_MIN_X -99.1388f
#define PC_WATER_DI_SHORE_MIN_Y -76.2466f
#define PC_WATER_DI_SHORE_MAX_X 79.2761f
#define PC_WATER_DI_SHORE_MAX_Y 95.9163f

/* Gephyrophobia: 104/105 retail clusters use sky[0] gephyrophobia_skynight + planar fog
 * plane 0 (z = -20.4493 wu, non-water) glowing icy-blue abyss (RGB 0.549, 0.753, 0.910,
 * opaque_dist 20 wu, opaque_depth 25 wu). Unreferenced sky[1..3] dusk ocean constants
 * retained below for reference / compatibility. */
#define PC_WATER_GEPHY_SEA_Z -52.9750f
#define PC_WATER_GEPHY_FOG_PLANE_Z -20.4493f
#define PC_WATER_GEPHY_FOG_R 0.549020f
#define PC_WATER_GEPHY_FOG_G 0.752941f
#define PC_WATER_GEPHY_FOG_B 0.909804f
#define PC_WATER_GEPHY_FOG_MAX_DENSITY 1.0f
#define PC_WATER_GEPHY_FOG_OPAQUE_DIST 20.0f
#define PC_WATER_GEPHY_FOG_OPAQUE_DEPTH 25.0f
#define PC_WATER_GEPHY_WATER_INNER_Z -88.3569f
#define PC_WATER_GEPHY_WATER_MID_Z -68.3569f
#define PC_WATER_GEPHY_SUN_AZ_DEG 222
#define PC_WATER_GEPHY_SUN_EL_DEG 26

/* Timberland: [scex] timberland_waterfall (mask + layers period -4.0 & -8.0, v scale 2.0,
 * v offset 0.5) and [schi] timberland_stream (waterfall_color period -6.0, v scale 4.0). */
#define PC_WATER_TIMB_WF_PERIOD_A -4.0f
#define PC_WATER_TIMB_WF_PERIOD_B -8.0f
#define PC_WATER_TIMB_WF_INV_PERIOD_A -0.25f
#define PC_WATER_TIMB_WF_INV_PERIOD_B -0.125f
#define PC_WATER_TIMB_WF_SCALE_U 1.0f
#define PC_WATER_TIMB_WF_SCALE_V 2.0f
#define PC_WATER_TIMB_WF_OFFSET_V 0.5f
#define PC_WATER_TIMB_WF_Z_MIN -15.3059f
#define PC_WATER_TIMB_WF_Z_MAX -9.6611f
#define PC_WATER_TIMB_STREAM_PERIOD -6.0f
#define PC_WATER_TIMB_STREAM_INV_PERIOD -0.16666667f
#define PC_WATER_TIMB_STREAM_SCALE_U 1.0f
#define PC_WATER_TIMB_STREAM_SCALE_V 4.0f

/* Ice Fields: physical air-to-ice Schlick F0 (IOR 1.309) and specular lobe exponent. */
#define PC_ICE_FRESNEL_F0 0.0179f
#define PC_ICE_SPEC_EXPONENT 48.0f

/* One scrolling texture layer (UV repeats/s evaluated into wrapped offsets in [0, 1)). */
typedef struct pc_flow_layer {
    float du;
    float dv;
    float scale_u;
    float scale_v;
    float offset_u;
    float offset_v;
} pc_flow_layer_t;

/* Per-frame Timberland waterfall state: fast (-4.0 s) and slow (-8.0 s) cascading layers
 * plus foam shimmer gain and mist phase. */
typedef struct pc_waterfall_frame {
    pc_flow_layer_t layer_a;
    pc_flow_layer_t layer_b;
    float foam_gain;
    float mist_phase;
} pc_waterfall_frame_t;

/* Per-frame Timberland stream state (-6.0 s cascade over timberland_stream_bed). */
typedef struct pc_stream_frame {
    pc_flow_layer_t layer;
    float ripple_gain;
} pc_stream_frame_t;

/* Ice Fields [senv] ice surface presets matching the three PC retail ice shaders. */
typedef enum pc_ice_surface {
    PC_ICE_GROUND = 0,
    PC_ICE_PATCHES = 1,
    PC_ICE_CAVES = 2,
    PC_ICE_SURFACE_COUNT = 3
} pc_ice_surface_t;

/* Reflection, specular, and detail parameters extracted from an Ice Fields [senv] tag. */
typedef struct pc_ice_params {
    float perp_color[3];
    float para_color[3];
    float perp_brightness;
    float para_brightness;
    float spec_brightness;
    float detail_scale;
    float bump_scale;
} pc_ice_params_t;

/* Evaluated Fresnel and specular sheen for one ice vertex (oargb: 0x00RRGGBB offset). */
typedef struct pc_ice_sheen {
    float fresnel;
    float specular;
    float rgb[3];
    uint32_t oargb;
} pc_ice_sheen_t;

/* Populate Death Island clear-afternoon ocean sky (sun, bands, fog horizon, sea_z). */
void ocean_sky_deathisland(ocean_sky_t *sky);

/* Apply Death Island ocean parameters (clean shore calm, horizon lift, zero lift_cm,
 * sea_off = -0.09 wu so shoreline waves surf cleanly above the dynamic ocean sheet). */
void pc_deathisland_ocean_params(ocean_params_t *p, float *sea_off, int *lift_cm);

/* Filter Death Island sky parts for paraboloid RTT env render: returns 1 if any vertex
 * rises above PC_WATER_DI_ENV_EL_SIN_MIN, 0 to skip horizon-clamped water/fog bands. */
int pc_deathisland_env_part_keep(const float *verts, unsigned stride_floats, unsigned count);

/* Populate Gephyrophobia dusk ocean sky (sun, bands, dusk fog horizon, water dusk sea_z). */
void ocean_sky_gephyrophobia(ocean_sky_t *sky);

/* Evaluate Timberland's dual-layer waterfall scroll and foam shimmer at time_s (seconds). */
void pc_timberland_waterfall_eval(float time_s, pc_waterfall_frame_t *out);

/* Evaluate Timberland's stream scroll and surface shimmer at time_s (seconds). */
void pc_timberland_stream_eval(float time_s, pc_stream_frame_t *out);

/* Apply one scrolling flow layer transform to base mesh UVs. */
void pc_flow_scroll_uv(const pc_flow_layer_t *layer,
                       float base_u,
                       float base_v,
                       float *out_u,
                       float *out_v);

/* Evaluate UV scroll offset for pre-scaled DCBS FLOW_ROW Timberland waterfall vertices
 * (layer_idx 0: -4.0 s fast sheet; nonzero: -8.0 s slow sheet + 0.5 retail V phase). */
void pc_waterfall_baked_uv_offset(const pc_waterfall_frame_t *wf,
                                  int layer_idx,
                                  float *out_du,
                                  float *out_dv);

/* Modulate baked DCBS FLOW_ROW waterfall vertex ARGB with foam shimmer and bottom splash
 * highlight without double-scaling pre-scaled UVs. */
void pc_waterfall_baked_tint(const pc_waterfall_frame_t *wf,
                             int layer_idx,
                             const float pos[3],
                             uint32_t baked_argb,
                             float brightness,
                             float out_rgb[3],
                             uint32_t *out_argb);

/* Evaluate UV scroll offset for pre-scaled DCBS FLOW_ROW Timberland stream vertices. */
void pc_stream_baked_uv_offset(const pc_stream_frame_t *st, float *out_du, float *out_dv);

/* Modulate baked DCBS FLOW_ROW stream vertex ARGB with subtle spatial ripple shimmer
 * (layer_idx 0: translucent alpine-teal body; nonzero: subtle additive surface sparkle). */
void pc_stream_baked_tint(const pc_stream_frame_t *st,
                          const float pos[3],
                          uint32_t baked_argb,
                          float brightness,
                          float out_rgb[3],
                          uint32_t *out_argb);
void pc_stream_baked_tint_layer(const pc_stream_frame_t *st,
                                int layer_idx,
                                const float pos[3],
                                uint32_t baked_argb,
                                float brightness,
                                float out_rgb[3],
                                uint32_t *out_argb);

/* Evaluate scrolled UV and foam-shimmered ARGB for one Timberland waterfall vertex.
 * layer_idx: 0 for stage 1 (-4.0 s), nonzero for stage 2 (-8.0 s). */
void pc_waterfall_vertex_scroll(const pc_waterfall_frame_t *wf,
                                int layer_idx,
                                const float pos[3],
                                float base_u,
                                float base_v,
                                float mask_alpha,
                                float *out_u,
                                float *out_v,
                                uint32_t *out_argb);

/* Evaluate scrolled UV and gently shimmered ARGB for one Timberland stream vertex.
 * base_rgb: 0x00RRGGBB baked vertex tint from timberland_stream mask. */
void pc_stream_vertex_scroll(const pc_stream_frame_t *st,
                             const float pos[3],
                             float base_u,
                             float base_v,
                             float mask_alpha,
                             uint32_t base_rgb,
                             float *out_u,
                             float *out_v,
                             uint32_t *out_argb);

/* Load exact PC tag parameters for one Ice Fields [senv] ice surface preset. */
void pc_ice_params_get(pc_ice_surface_t surface, pc_ice_params_t *out);

/* Unit vector toward the Ice Fields sun (sky_icefields light 0: yaw -22 deg, pitch 35 deg). */
void pc_ice_sun_dir(float sun_dir[3]);

/* Compute Fresnel reflection tint and Blinn-Phong sun specular sheen for an ice surface.
 * normal, view_dir (surface to eye), and light_dir (surface to sun) need not be unit. */
void pc_ice_fresnel_sheen(const pc_ice_params_t *params,
                          const float normal[3],
                          const float view_dir[3],
                          const float light_dir[3],
                          pc_ice_sheen_t *out);

/* Compute additive sun-specular + grazing Fresnel ice glint RGB for integration into
 * level.c's existing world reflection pass (zero extra pass or VRAM). */
void pc_ice_spec_glint(const pc_ice_params_t *params,
                       const float normal[3],
                       const float view_dir[3],
                       const float sun_dir[3],
                       float scale,
                       float *out_r,
                       float *out_g,
                       float *out_b);

#endif
