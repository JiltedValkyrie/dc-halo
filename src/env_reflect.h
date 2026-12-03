/* Chief visor reflection: the per vertex maths of OpenCE's shader_model cube map reflection, for the PowerVR (docs/archive/campaign/CAMPAIGN_PRESENTATION.md
 * "Chief visor reflection"). Portable (no KOS / PVR), host tested by tests/env_reflect_test.c against tools/assets/env_reflect.py (the numpy oracle);
 * level.c draw_part (env mode) uses it. The vector maths is SH4ZAM (shz_vec3_*, shz_inv_sqrtf); there is no SH4ZAM function for the sphere map
 * coordinates or the lerp of the two tints, so those few scalar lines are written out here.
 *
 * OpenCE (rasterizer/xbox/rasterizer_xbox_vertex_shaders_data.inc program 9 at table offset 0x0918, decoded with port/linux/src/nv2a_vsh.c):
 *     E  = camera - world position,   N = world normal
 *     R  = 2 (N.E) N - E                         -> oT3, the cube map lookup (world space, any length)
 *     cos = dot(N, E / |E|)
 *     oD1 = clamp(cos * (perpendicular - parallel) + parallel)     rgb AND alpha
 *   pixel shader (rasterizer_xbox_models.c set_environment_shader_pixel_shader): colour += cube(R) * oD1.rgb * (multipurpose.RED * oD1.alpha)
 *   rasterizer_xbox_models.c:1748-1800: perpendicular rgb = tint * lighting.reflection_tint.rgb, perpendicular alpha = reflection_fraction *
 *   brightness * lighting.reflection_tint.alpha (same for parallel); reflection_fraction = 1 when the cutoff distance is 0, else
 *   pin((camera_distance - cutoff) / (falloff - cutoff), 0, 1).
 *
 * Dreamcast: the cube map is baked into one sphere map of the WORLD direction (tools/assets/env_reflect.py), looked up with a per vertex uv:
 *     u = 0.5 + 0.5 x / sqrt(2 L (L + z)),  v = 0.5 + 0.5 y / sqrt(2 L (L + z)),  L = |R| (= |E| for a unit normal), pole -Z (straight down).
 * The reflection mask (multipurpose RED) comes per vertex (the model vertex pad byte), the lighting reflection tint is the OpenCE default
 * (default_object_lighting: alpha 0.5, rgb 1); both are labelled departures in the docs. */
#ifndef ENV_REFLECT_H
#define ENV_REFLECT_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#include "env_levels.h"

#define ENV_ENTRY_BYTES 56            /* DCMD env record row (convert_models.py / env_reflect.py ENV_ENTRY) */
#define ENV_FLAG_ELIGIBLE 1           /* flags bit 0 */
#define ENV_MAPPING_SPHERE_NEG_Z 1    /* mapping id: the sphere map above */
#define ENV_SPHERE_SIDE 128           /* the baked sphere map in bitmaps.pak (convert_bitmaps.py ENV_CUBES): 128 x 128 square (tools/assets/env_reflect.py SPHERE_SIDE), */
#define ENV_SPHERE_SIDE_MAX 256       /* RGB565, twiddled, with the mip chain of an upgrade build; an old pak holds 128 without one. The loader takes 128 or 256 */
#define ENV_SPHERE_FMT_565 1          /* (flags bit 0 twiddled, bit 1 VQ: a chrome record takes it, a glass record takes it since #189, a screen pane refuses it, bit 2 mips either way); anything else (the cube's 64 px first face of an older bitmaps.pak) is refused */
#define ENV_SPHERE_BAD_FLAGS 2
#define ENV_POLE_START 0.97f          /* the reflection fades to nothing at R.z/|R| = -ENV_POLE_START, reaches full at -ENV_POLE_START + 1 / ENV_POLE_SLOPE (the base visor mesh) */
#define ENV_POLE_SLOPE (1.0f / 0.17f)
#define ENV_POLE_START_TESS1 0.99f    /* the tessellated meshes have smaller triangles, so the uv of a pixel strays less and a narrower fade is enough: measured on the */
#define ENV_POLE_SLOPE_TESS1 (1.0f / 0.05f)   /* real visor, worst weighted uv error 0.027 (first tessellation) and 0.014 (second) against the acceptance 0.1 (base mesh 0.043) */
#define ENV_POLE_START_TESS2 0.995f
#define ENV_POLE_SLOPE_TESS2 (1.0f / 0.03f)
/* The model depth ladder. Every layer over an object's opaque pass (its base pass, depth GREATER, writing z) is a GEQUAL, no z write pass, nudged nearer in 1/w by a fixed factor so that
 * equal z survives the rasteriser's rounding (the base pass sends strips, a layer separate triangles or its own strips: the plane setup differs in the last bits). Layers that cover each other
 * need DIFFERENT rungs, else they tie and flicker: the Chief's armour carries all four, in this order. One rung is 3e-4, the margin the reflection pass has run with since the visor (2500 to
 * 5000 float32 ulps of 1/w, and a factor, so it holds at every distance: a rung is 0.0003 wu at 1 wu, 0.0015 wu at 5 wu, 0.003 wu at 10 wu). Not OpenCE (one multitexture pass, ZFUNC EQUAL).
 *   base                   1.0000   the opaque pass
 *   OBJECT_DETAIL_Z_BIAS   1.0003   level.c draw_regions detail branch -> emit (emit_z_scale): boulders, trunks, the Chief's armour
 *   ENV_Z_BIAS             1.0006   the reflection passes: env_vertices, ring_vertices, matcap_vertices, glass_vertices (xf_scr for unclipped triangles, emit_z_scale in draw_part for clipped ones)
 *   ENV_SHIELD_Z_BIAS      1.0009   the shield flare on the arms and models (shield_vertices, draw_shield_part)
 *   MODEL_DECAL_Z_BIAS     1.0009   a non-character model's translucent decal parts (level.c draw_regions -> draw_part part_z_scale): a50's small door lock and floor
 *                                   symbols sit 0.0012 / 0.0046 wu proud of the panel, which the detail rung (3e-4 x distance) overtakes from about 4 wu, so the
 *                                   detail multiply sorted over the symbols and flickered across them. Dreamcast departure: OpenCE draws the detail inside
 *                                   the base pass (one multitexture pass), so every overlay sits over it with no rung; the port draws detail and reflection as
 *                                   separate passes, so the rung is widened to translucent kinds 1, 2 and 5 (alpha, additive, multiply). Only kind 1 with the
 *                                   soso alpha blended decal flag matches OpenCE: D3DRS_ZBIAS = rasterizer_debug_options.zbias (8) for alpha_blended_decal
 *                                   (rasterizer_xbox_models.c ~1731-1795). Shares the shield rung (1.0009) only because characters are excluded (no
 *                                   !m->character model draws a shield flare).
 *   GALLERY_BUMP_Z_BIAS    1.0012   DREAMCAST MAGIC only: the Halo 2 Chief's per triangle bump layer (level.c gallery_bump_pass). It was drawn at the base pass's own depth, a tie
 *                                   (separate triangles against the base pass's strips), and over the armour it would tie with the other layers, so it takes the rung above them all;
 *                                   a multiply over the frame, it then also shades the reflection glints.
 * ENV_Z_BIAS was 1.0003 and OBJECT_DETAIL_Z_BIAS was added at the same value: the Chief's reflection tied with his detail layer (user). */
#define OBJECT_DETAIL_Z_BIAS 1.0003f
#define ENV_Z_BIAS 1.0006f
#define ENV_SHIELD_Z_BIAS 1.0009f
#define MODEL_DECAL_Z_BIAS 1.0009f
#define GALLERY_BUMP_Z_BIAS 1.0012f

/* The WORLD (BSP) depth ladder, one scale a rung (her priority 2026-10-29: z-fighting of coplanar metal, water and glass on every map). The BSP has thousands of coplanar,
 * overlapping surfaces of different materials (a50_control 5,100 pairs, a50_hangar 4,700, a50_muster 5,100 by a plane-and-box census), grates / panels / glass laid on a floor.
 * OpenCE draws them with ZFUNC LESSEQUAL and the same plane equation, so equal z and the draw order decide; the PVR (GREATER on 1/w floats, plane set up per triangle from fsrra
 * values with a 2^-21 = 4.8e-7 relative error) turns that tie into per-pixel noise. Ladder, all relative factors on 1/w (so the separation holds at every distance, see the numbers
 * below):
 *   material rank      1 + rank x BSP_RANK_STEP      a material's own base pass and every layer of the chunk drawn through draw_chunk (lightmap, detail, bump, flow): rank =
 *                                                   its place in the order opaque < alpha tested < alpha blend (water, glass) < additive < multiply, then the material index
 *                                                   (the build's draw order), capped at BSP_RANK_MAX. A later material wins a coplanar overlap.
 *   BSP_LAYER_Z_BIAS   1.0000012                     a same-rung layer of a chunk (lightmap, detail, bump, flow, self-illumination; detail_mode) over its base pass, gameplay, not a10 (F78 / F82; F-DETAIL-TIE): the tie was her dashes on every floor
 *   BSP_REFLECT_Z_BIAS 1.0000025                     the wall / metal reflection layer: a rung over its OWN material, under the step to the next rank
 *   BSP_GLASS_Z_BIAS   1.0000035                     the glass reflection over its own tint and base passes
 * The reflection rungs must stay under one rank step (else a low material's reflection beats a higher coplanar material's base: the old 1.0006 did exactly that) and over
 * the rasteriser noise (4.8e-7): 2.5e-6 and 3.5e-6 are 5x and 7x the noise, 0.5 and 0.7 of a 5e-6 step. Distance numbers (1/w float32: 24 bit mantissa, one ulp 1.2e-7 relative;
 * a relative step is the same at every distance, its size in world units is z x step): a rank step is 0.00045 wu at 90 wu (the far clip of a50, b30, c10, d20), 0.0013 wu at
 * 260 wu (d40's DYNAMIC ceiling) and 0.002 wu at 400 wu, that is 41 ulps; the capped total (200 ranks, 1e-3) is 0.09 wu at 90 wu and 0.4 wu at 400 wu, which only reorders surfaces
 * closer together than that at that range. Models keep their own ladder above (OBJECT_DETAIL, ENV, SHIELD / DECAL, GALLERY_BUMP: 3e-4 steps). tests/test_world_depth_ladder.py. */
#define BSP_RANK_STEP 5.0e-6f
#define BSP_RANK_MAX 200
#define BSP_LAYER_Z_BIAS 1.0000012f
#define BSP_REFLECT_Z_BIAS 1.0000025f
#define BSP_GLASS_Z_BIAS 1.0000035f
/* #460 (her real-hardware photos 2026-11-20, z-fight on the a30 wall's detail layer): the layer rung above is RELATIVE to a pixel's own 1/w, but a triangle's plane error follows its NEAREST vertex's 1/w (2^-21 of it), so on a long wall
 * seen along its length the far pixels sit under the noise. The detail / bump world layer (draw_detail, not water, not cinema) therefore takes an ADDITIVE offset on 1/w, one a chunk (every vertex of a strip agrees, the plane stays a plane):
 *   offset = BSP_DETAIL_SPREAD x (the chunk's nearest vertex 1/w), per vertex at most BSP_DETAIL_SPREAD_MAX x its own 1/w.
 * The clamp: 4e-5 of 1/w is 0.00096 wu at the 24 wu top of DETAIL DISTANCE, under the height a50's decals sit proud of their panel (0.0012 / 0.0046 wu), so a coplanar decal still sorts over the layer out to there (Parity: at 5e-5 the margin is 0.0000 and a LESSEQUAL tie would hang on draw order);
 * it is also 8 rank steps (BSP_RANK_STEP), 83x the rasteriser noise (4.8e-7). The model decals (MODEL_DECAL_Z_BIAS 9e-4) are above it. DEPARTURE, not OpenCE (rasterizer_xbox_environment.c:1079-1081: the world pass is ZFUNC LESSEQUAL, ZBIAS 0; its layer pass is ZFUNC EQUAL, 1382-1384 and 1461-1463): the layer sits a hair closer than its base. tests/test_world_depth_ladder.py. */
#define BSP_DETAIL_SPREAD 1.2e-6f
#define BSP_DETAIL_SPREAD_MAX 4.0e-5f
/* #497 (her b31 / b32: the normal map z-fights very badly, "it sits at the opaque depth"): the detail layer's margin over the base pass is SPREAD x the nearest 1/w = 1.2e-6, against a plane error of two vertices' fsrra
 * (2 x 2^-21 = 9.5e-7): 26 % of headroom, so any extra error (a cut piece's midpoint, a long base triangle, the PVR's own rounding) tips pixels of the layer under the opaque. The NORMAL MAP layer (every torch pass,
 * dot3 and multi-pass) takes 3.0e-6 instead, 3.2 x that error and still under one BSP_RANK_STEP (5.0e-6, with the two passes' step 1.5e-7 on top: 3.15e-6), so a higher coplanar material's base still beats it. Rung and
 * spread stay equal, as for the detail layer. Boot check, not measured: tests/test_world_depth_ladder.py.
 * Its far-vertex clamp is its own, BSP_TORCH_SPREAD_MAX 1.8e-6 x the vertex's 1/w (the detail layer's 4e-5 reaches 8 rank steps far out): rung 3.0e-6 + clamp 1.8e-6 + the passes' step 1.5e-7 = 4.95e-6, under ONE BSP_RANK_STEP
 * at any distance, and still 3.8 x the rasteriser noise (4.8e-7). */
#define BSP_TORCH_SPREAD 3.0e-6f
#define BSP_TORCH_Z_BIAS 1.000003f
#define BSP_TORCH_SPREAD_MAX 1.8e-6f

/* object_lights.c:471-484 default_object_lighting.reflection_tint_color { alpha, red, green, blue }. HYPOTHESIS for the port: the real value comes
 * from the object's lightmap samples (object_lights.c:2385-2391), which this port does not export; the default is what OpenCE uses without one. */
#define ENV_LIGHT_ALPHA 0.5f
#define ENV_LIGHT_RGB 1.0f

/* The two tints after OpenCE's multiplications, as the vertex program holds them: c[16] = parallel, c[15] = perpendicular - parallel (rgba). */
typedef struct {
    float para[4];
    float delta[4];
    float mask_scale;    /* the vertex mask byte 255 = this (the record's mask scale, 1.0) */
    float pole_start, pole_slope;   /* the -Z cap fade of the mesh being drawn (env_shade_pole) */
} env_shade_t;

/* rasterizer_xbox_models.c:1748-1761. cutoff 0: fraction 1 (the visor's). distance = camera distance along the camera's forward to the object. */
static inline float env_reflection_fraction(float distance, float falloff, float cutoff) {
    if (cutoff == 0.0f)
        return 1.0f;
    float span = falloff - cutoff;
    if (span == 0.0f)
        return distance >= cutoff ? 1.0f : 0.0f;
    return shz_saturatef((distance - cutoff) * shz_invf(span));
}

/* rasterizer_xbox_models.c:2082-2110 (specular_constants). tint rgb x light rgb; brightness x fraction x light alpha. */
static inline void env_shade_init(env_shade_t *s, const float perp_tint[3], float perp_brightness, const float para_tint[3], float para_brightness,
                                  float fraction, float light_alpha, float light_rgb, float mask_scale) {
    for (int k = 0; k < 3; k++) {
        float perp = perp_tint[k] * light_rgb, para = para_tint[k] * light_rgb;
        s->para[k] = para;
        s->delta[k] = perp - para;
    }
    float perp_a = fraction * perp_brightness * light_alpha, para_a = fraction * para_brightness * light_alpha;
    s->para[3] = para_a;
    s->delta[3] = perp_a - para_a;
    s->mask_scale = mask_scale;
    s->pole_start = ENV_POLE_START;
    s->pole_slope = ENV_POLE_SLOPE;
}

/* The pole fade of the mesh being drawn: 0 the part itself (base visor, the armor), 1 and 2 the tessellations (env_mesh_for_level). */
static inline void env_shade_pole(env_shade_t *s, unsigned mesh) {
    s->pole_start = mesh == 2 ? ENV_POLE_START_TESS2 : mesh == 1 ? ENV_POLE_START_TESS1 : ENV_POLE_START;
    s->pole_slope = mesh == 2 ? ENV_POLE_SLOPE_TESS2 : mesh == 1 ? ENV_POLE_SLOPE_TESS1 : ENV_POLE_SLOPE;
}

typedef struct { float u, v, r, g, b; } env_vertex_t;

/* One vertex. n: unit normal, e: from the vertex to the eye, both in the same space; axes[3]: where that space's x, y, z axes point in WORLD
 * space (a view space vertex passes the view's right, up and forward vectors; a world space one the identity), so R is rotated to the world
 * direction the sphere map is indexed by. mask: the vertex pad byte (0..255). Colour = oD1.rgb * (oD1.alpha * mask): the additive pass's
 * vertex colour (the texture, the sphere map, modulates it). */
static inline env_vertex_t env_vertex(shz_vec3_t n, shz_vec3_t e, const shz_vec3_t axes[3], const env_shade_t *s, uint32_t mask) {
    float ne = shz_vec3_dot(n, e);
    float e2 = shz_vec3_dot(e, e);
    float inv_len = shz_inv_sqrtf(e2);
    float len = e2 * inv_len;                                 /* |E| = |R| */
    float cosine = ne * inv_len;                              /* vertex program 9, instruction 42 (not clamped: oD1 is) */
    shz_vec3_t r = shz_vec3_sub(shz_vec3_scale(n, 2.0f * ne), e);   /* instructions 20-23 */
    shz_vec3_t w = shz_vec3_add(shz_vec3_add(shz_vec3_scale(axes[0], r.x), shz_vec3_scale(axes[1], r.y)), shz_vec3_scale(axes[2], r.z));
    float d = 2.0f * len * (len + w.z);
    if (d < 1e-12f)
        d = 1e-12f;
    float k = 0.5f * shz_inv_sqrtf(d);
    env_vertex_t out;
    out.u = shz_saturatef(0.5f + w.x * k);
    out.v = shz_saturatef(0.5f + w.y * k);
    float a = shz_saturatef(s->para[3] + cosine * s->delta[3]);
    /* Dreamcast departure (review follow-up 2026-10-19): the per vertex sphere uv is wrong between two vertices whose R is near the -Z pole (the
     * linear uv of vertices on opposite sides of the rim runs through the bright +Z centre). Fade the reflection out over the cap, the dark -Z
     * face of the cube (mean 0.21 against 0.6): 0 at R.z/|R| = -0.97, 1 at -0.80. Real visor mesh, camera sweep: 48 of 48 cameras at 80 deg
     * elevation had a UV error above 0.1 before, 0 after (largest weighted error 0.044). */
    float pole = shz_saturatef((w.z * inv_len + s->pole_start) * s->pole_slope);
    float weight = a * pole * (float)mask * (1.0f / 255.0f) * s->mask_scale;
    out.r = shz_saturatef(s->para[0] + cosine * s->delta[0]) * weight;
    out.g = shz_saturatef(s->para[1] + cosine * s->delta[1]) * weight;
    out.b = shz_saturatef(s->para[2] + cosine * s->delta[2]) * weight;
    return out;
}

/* env_vertex's colour alone, without the sphere map uv and the pole fade (one inverse square root instead of two): the fake wall reflection's
 * BASIC level, which multiplies it by the map's mean colour (src/env_probe.h). The pole fade only hides sphere uv errors, which a mean has none of. */
static inline void env_vertex_colour(shz_vec3_t n, shz_vec3_t e, const env_shade_t *s, float rgb[3]) {
    float cosine = shz_vec3_dot(n, e) * shz_inv_sqrtf(shz_vec3_dot(e, e));
    float weight = shz_saturatef(s->para[3] + cosine * s->delta[3]) * s->mask_scale;
    for (int k = 0; k < 3; k++)
        rgb[k] = shz_saturatef(s->para[k] + cosine * s->delta[k]) * weight;
}

/* ---- Glass (docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Glass") ----
 * OpenCE rasterizer_xbox_transparent_geometry.c:2964-3162, the reflection pass of a shader_transparent_glass (flat cube map; the decode below uses
 * port/linux/src/nv2a_psh.c's combiner reading):
 *   stage 0: R0 = dot(expand(T2), expand(C0)), C0 = 0.5 - camera forward / 2 (:3108-3118), so R0 = N . -forward;  R1 = cube x cube
 *   stage 1: R0 = max(R0, 0)^2 (input mapping unsigned identity);  stage 2: R1 = R1^2 (so cube^8)
 *   stage 3: R0 = lerp(parallel, perpendicular, R0) rgb and alpha (constant_0[3] perpendicular, constant_1[3] parallel argb, :3142-3145)
 *   stage 4: R0.rgb = (1 - R0) cube^8 + R0 cube;  final: R0.rgb x R0.a x V0.a, blended SRCALPHA / ONE with alpha 1 (:3061-3063): an add.
 * Dreamcast: the cube baked to the sphere map (as the visor) looked up per vertex along R = 2 (N.E) N - E, its colour the stage 3 lerp x alpha; the
 * cube^8 term (a per texel power) is dropped (DEPARTURE: the reflection is (tint x cube) where OpenCE adds (1 - tint) cube^8, the cube's highlights).
 * HYPOTHESIS: T2 carries the vertex normal (the glass reflection vertex program was not decoded). */
typedef struct { float perp[4], para[4]; } glass_shade_t;   /* rgb, alpha (the tag's "brightness") */

/* Stages 1 and 3: f = max(N . -forward, 0)^2, rgb = lerp(para, perp, f) x lerp(para.a, perp.a, f). cos_back: N . -camera forward. */
static inline void glass_colour(const glass_shade_t *g, float cos_back, float rgb[3]) {
    float c = cos_back > 0.0f ? cos_back : 0.0f;
    float f = c * c;
    float a = shz_saturatef(shz_lerpf(g->para[3], g->perp[3], f));
    for (int k = 0; k < 3; k++)
        rgb[k] = shz_saturatef(shz_lerpf(g->para[k], g->perp[k], f)) * a;
}

/* The sphere map uv of R (env_vertex's mapping: pole -Z, R rotated to WORLD space by axes) and the -Z cap fade (s->pole_start / pole_slope as the
 * visor's base mesh: ENV_POLE_START / ENV_POLE_SLOPE). n unit, e from the vertex to the eye. */
static inline float glass_sphere_uv(shz_vec3_t n, shz_vec3_t e, const shz_vec3_t axes[3], float *u, float *v) {
    float ne = shz_vec3_dot(n, e);
    float e2 = shz_vec3_dot(e, e);
    float inv_len = shz_inv_sqrtf(e2);
    float len = e2 * inv_len;
    shz_vec3_t r = shz_vec3_sub(shz_vec3_scale(n, 2.0f * ne), e);
    shz_vec3_t w = shz_vec3_add(shz_vec3_add(shz_vec3_scale(axes[0], r.x), shz_vec3_scale(axes[1], r.y)), shz_vec3_scale(axes[2], r.z));
    float d = 2.0f * len * (len + w.z);
    if (d < 1e-12f)
        d = 1e-12f;
    float k = 0.5f * shz_inv_sqrtf(d);
    *u = shz_saturatef(0.5f + w.x * k);
    *v = shz_saturatef(0.5f + w.y * k);
    return shz_saturatef((w.z * inv_len + ENV_POLE_START) * ENV_POLE_SLOPE);
}

#endif
