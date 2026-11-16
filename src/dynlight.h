/* Dynamic lights: the ligh attachments of placed objects (OpenCE object_lights.c), per vertex on models and on the BSP near them.
 * Portable C (no KOS / PVR), host tested by tests/dynlight_test.c (tests/test_dynlight.py); the vector maths is SH4ZAM.
 * File: bsp/<name>.dyl, tools/assets/export_dynamic_lights.py. Docs: docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Dynamic lights".
 *
 * CONFIRMED (OpenCE source, <OpenCE checkout>/source):
 *   objects.c attachments_new :3300-3340          a ligh attachment -> light_new(definition, object, attachment, primary scale fn - 1, change colour - 1)
 *   object_lights.c light_new :851-918             only a ligh with the dynamic bit (or a lens flare) makes a light; the dynamic bit lights things
 *   object_lights.c :1967-1982                    the light's position / forward / up = its marker's NODE matrix of the frame (Parity's trace 2026-11-10,
 *                                                  #253): a light on a machine's animated node turns with it. The a10 alert lamp's `light` and `lens flare`
 *                                                  markers ride node `frame siren light`, spun by its `device position` clip: that is the PC sweep (the gel's own
 *                                                  yaw / pitch / roll functions are `one`). An earlier note here said a spinning machine's light does not turn;
 *                                                  it was wrong (level.c lamp_marker_pose now follows the node each tick).
 *   object_lights.c lights_preprocess_scene :961  per frame: intensity = object_get_function_value(object, function) (NONE = 1);
 *                                                  colour = rgb_colors_interpolate_and_scale(lower, upper, change colour or white, intensity)
 *                                                  (bitmap_utilities.c:2753: the bounds' alpha blends toward the change colour, else multiplies);
 *                                                  radius = (modifier lower x (1 - i) + modifier upper x i) x radius; a black colour or a 0 radius
 *                                                  submits nothing
 *   object_lights.c find_point_light_for_object :1994-2056  per object (its bounding sphere): a light reaches it when distance < r_object +
 *                                                  r_light; attenuation = 1 - d^2 / r^2 (light_attenuation :1669-1674); intensity = brightness
 *                                                  (0.299 r + 0.587 g + 0.114 b) x attenuation; the MAXIMUM_RENDERED_POINT_LIGHTS = 2 brightest
 *                                                  (render.h:22) are kept; _light_definition_dont_light_own_object_bit skips the light's own object
 *   rasterizer_xbox.c rasterizer_set_model_lighting_point_light :1092-1150  per model light: position, 1 / r^2, forward, colour, and the cone
 *                                                  falloff_scale = 1 / (cos falloff - cos cutoff), offset = -scale x cos cutoff (cos falloff -1: 0, 1)
 *   rasterizer_xbox_environment.c :1149-1240      the BSP's diffuse light pass: additive (ONE, ONE) into the lightmap light before the texture
 *                                                  multiply, the gel cube map rotated by the yaw / pitch / roll periodic functions
 *                                                  (matrix_math.c matrix4x3_rotation_from_angles), texcoord rows -forward, -left, -up
 * HYPOTHESIS:
 *   - the per vertex model term colour x saturate(N.L) x saturate(1 - d^2 / r^2) x cone: the NV2A vertex program is microcode; the constants
 *     above are what it is fed. The BSP's distance attenuation is a texture OpenCE reads (distance_attenuation); the same 1 - d^2 / r^2 here.
 *   - the gel lookup: texcoord = (-forward, -left, -up) . (vertex - light), the D3D cube face table (tools/assets/env_reflect.face_select).
 * DREAMCAST ADAPTATIONS (the PVR has no per pixel light or cube map):
 *   - per vertex, not per pixel; the gel is a 16 x 16 per face downsample, sampled per BSP vertex (bilinear in a face).
 *   - DYNLIGHT_FRAME_MAX 16 lights a frame (OpenCE MAXIMUM_LIGHTS_PER_WINDOW 128, rasterizer/rasterizer.h:22): the nearest to the camera of the lights whose owner's cluster is
 *     visible (OpenCE walks the visible clusters' lights).
 *   - a BSP vertex budget per frame (level.c): chunks past it keep the lightmap alone.
 *   - a light's change colour without a scaled_by function is white (OpenCE: the random permutation colour the object was made with).
 *   - the object functions' phase index is the placement index, not the datum index (objfunc.h). */
#ifndef DYNLIGHT_H
#define DYNLIGHT_H

#include <stddef.h>
#include <stdint.h>

#include <sh4zam/shz_sh4zam.h>

#include "objfunc.h"

#define DYNLIGHT_VERSION 1
#define DYNLIGHT_HEADER_BYTES 32
#define DYNLIGHT_OBJECT_BYTES 48
#define DYNLIGHT_CC_BYTES 32
#define DYNLIGHT_LIGHT_BYTES 128
#define DYNLIGHT_GEL_SIDE 16
#define DYNLIGHT_GEL_BYTES (6 * DYNLIGHT_GEL_SIDE * DYNLIGHT_GEL_SIDE * 3)
#define DYNLIGHT_SI_BYTES 64
#define DYNLIGHT_FLARE_BYTES 64   /* one lens flare record (after the self-illumination rows) */
#define DYNLIGHT_MAX_FLARES 512
#define DYNLIGHT_SI_DATA_INDEX 0xA0   /* bitmaps.pak derived entry: the RED mask of a senv self-illumination map (convert_bitmaps.py self_illum_entry) */
#define DYNLIGHT_FRAME_MAX 16
#define DYNLIGHT_PER_OBJECT 2        /* MAXIMUM_RENDERED_POINT_LIGHTS (render.h:22) */
#define DYNLIGHT_MAX_OBJECTS 512
#define DYNLIGHT_MAX_LIGHTS 512

/* ligh flags (object_lights.c :193-201) */
enum { DYNLIGHT_F_DYNAMIC = 1, DYNLIGHT_F_NO_SPECULAR = 2, DYNLIGHT_F_DONT_LIGHT_OWN = 4, DYNLIGHT_F_SUPERSIZE_FP = 8, DYNLIGHT_F_FP_FLASHLIGHT = 16,
       DYNLIGHT_F_DONT_FADE_CAMO = 32 };
/* #299 (Halo: DCE DEPARTURE, her ask: OpenCE object_lights.c picks a light's objects by distance and brightness only): the map editor's per-light OBJECT MASK, bits 8..15 of the
 * light's flags (tools/assets/export_dynamic_lights.py writes it, level.c reads it once per object / chunk). A SET bit = the light does NOT affect that class of thing; 0 = every
 * class (the default: nothing changes unless she sets it). A class of 0 asks for no filter (dynlight_pick, dynlight_reach). The .dyl row and the struct keep their size. */
#define DYNLIGHT_MASK_SHIFT 8
enum { DYNLIGHT_CLASS_CHARACTER = 1, DYNLIGHT_CLASS_VEHICLE = 2, DYNLIGHT_CLASS_SCENERY = 4, DYNLIGHT_CLASS_WEAPON = 8, DYNLIGHT_CLASS_WORLD = 16 };
static inline int dynlight_light_affects(uint32_t flags, uint32_t cls) {
    return !cls || !(((flags >> DYNLIGHT_MASK_SHIFT) & 0xFFu) & cls);
}
/* Port only (above the ligh flags): a held weapon's light that is no placement (level.c sword_lights_push, the energy sword's): object -1, gel -1.
 * FAIRY takes no cone from it (it is in the holder's hand). */
#define DYNLIGHT_F_PORT_HELD 0x10000u
/* Port only: the light's PATTERN turns: its gel has a moving function (light_eval sets it on the frame light), or it has a gel and rides a machine's animated node
 * (level.c lamp_ride_bind sets it on the light, #253: the alert lamp). LAMP SWEEP (F-LIGHT-MODES) shows such a pattern on models too. */
#define DYNLIGHT_F_PORT_SPIN 0x20000u
/* Port only, on the light: it takes position, forward and up from its machine's posed node every tick (level.c lamp_ride_bind decides once a load, #253; OpenCE
 * objects/object_lights.c:1967-1982). With or without a gel: a door's lock light rides its leaf and is no turning pattern. */
#define DYNLIGHT_F_PORT_RIDES 0x40000u
/* Port only, on the FRAME light: its cone is LAMP SWEEP's (level.c lamp_sweep_frame added it), not the tag's: the only cone dyn_object_prepare may take away again. */
#define DYNLIGHT_F_PORT_SWEPT 0x80000u
/* Port only, on the FRAME light: a vehicle's headlight spot (level.c vehicle_headlights_frame): the WEDGE dims the world round it outside its cone (#177). */
#define DYNLIGHT_F_PORT_HEADLAMP 0x100000u
/* incoming function sources of an object row: 0 the constant, 1..6 the device modes (objfunc.h OBJFUNC_DEVICE_*) */

typedef struct {
    uint32_t model_tag;
    float pos[3];                 /* the .pl row's position (the placement is found by model tag + position) */
    uint8_t kind, fn_count;
    uint16_t fn_first;
    uint8_t in_mode[4];
    float in_const[4];
    uint16_t cc_first;
    uint8_t cc_count;
} dynlight_object_def_t;

typedef struct {
    float lower[3], upper[3];
    int8_t scaled_by, darken_by;  /* function references 0 none, 1..8 (objfunc.h) */
    uint8_t flags;                /* bit 0 hsv (interpolated in rgb here: HYPOTHESIS), bit 1 more colours */
} dynlight_cc_def_t;

typedef struct {
    uint16_t object;
    int8_t function, change_color;   /* -1 none */
    uint32_t flags, interp;
    float radius, rmod_lo, rmod_hi, cos_falloff, cos_cutoff;
    float col_lo[4], col_hi[4];      /* argb */
    int16_t gel;                     /* gel index, -1 none */
    int8_t gel_fn[3];                /* yaw, pitch, roll periodic functions */
    float gel_period[3];
    char marker[32];
} dynlight_light_def_t;

/* A lens flare (rasterizer_lights.c :532-644 submit, :923-1190 draw): the corona (reflection 0) of a NON dynamic ligh that has a lens flare tag (the alert light's
 * `alert_light flare`, a door's `locklight`, the light lens flare scenery ...). `light` is the row of the lights array that holds the pose, object, intensity function,
 * change colour and colour bounds (flags without DYNLIGHT_F_DYNAMIC, so no lighting loop touches it). */
typedef struct {
    uint16_t light;
    uint8_t scale_fn;                 /* reflection 0 brightness scale function: 0 none, 1 light direction, 2 light to camera, 3 camera direction */
    uint8_t rot_fn;                   /* corona rotation function (parsed, not drawn: the port's glow is round) */
    uint8_t refl_flags;               /* lens_flare_reflection flags (bit 1: radius not scaled by distance) */
    float near_fade, far_fade, radius_lo, radius_hi, bright_lo, bright_hi, rot_scale, rot_offset, cos_falloff, cos_cutoff;
    float tint[3];                    /* reflection tint rgb; all 0 = the light's colour */
    uint8_t beam;                     /* a30 beam emitter flare (export byte 58, #171): rise-gated and half size in level.c, never on any other flare */
} dynlight_flare_def_t;

/* One flare this frame. */
typedef struct {
    float pos[3], fwd[3], rgb[3];
    float alpha;                      /* the light colour's alpha x intensity-free brightness scale (compressed_light_color alpha) */
    float scale;                      /* light_scale: the light's intensity 0..1 */
} dynlight_flare_frame_t;

/* A senv self-illumination row (rasterizer_xbox_environment.c :725-900): the map (its RED = the primary mask), its scale on the base uv, the
 * primary colour = off x (1 - v) + on x v, v = periodic(function, (time + phase) / period). */
typedef struct {
    uint32_t shader, bitmap, flags;
    float scale, on[3], off[3], period, phase;
    int8_t function;
} dynlight_si_t;

/* The runtime state of one BSP's lights. */
typedef struct {
    uint8_t *owned;
    uint32_t object_count, light_count, fn_count, gel_count, lit_shader_count, cc_count, si_count, flare_count;
    dynlight_flare_def_t *flares;
    dynlight_si_t *si;
    dynlight_object_def_t *objects;
    objfunc_def_t *fns;
    dynlight_cc_def_t *ccs;
    dynlight_light_def_t *lights;
    const uint8_t *gels;
    const uint32_t *lit_shaders;
    /* bound by the caller (level.c): */
    int16_t *placement;            /* per object: the placement index, -1 unbound */
    uint8_t *present;              /* per object: 1 when the object exists (not absent) */
    objfunc_state_t *state;        /* per object */
    float (*incoming)[4];          /* per object: this frame's a..d in (the caller fills device inputs) */
    float (*pose)[9];              /* per light: world position, forward, up (the creation pose) */
    uint8_t *placed;               /* per light: 1 when its pose is set */
    int16_t *cluster;              /* per light: the owner's cluster, -1 unknown (always a candidate) */
} dynlight_set_t;

/* Flare i of the set at its light's current intensity: position, forward, colour, the alpha and the light scale. 0 when the light is not placed / present or submits nothing
 * (a black colour or alpha 0: rasterizer_lights.c :954-956). */
int dynlight_flare_eval(const dynlight_set_t *s, uint32_t i, dynlight_flare_frame_t *out);
/* rasterizer_lights.c :984-1045 for reflection 0 at the camera depth `depth`, `cosv` = the scale function's input (cosine to the cone, already computed by the caller): the
 * distance fade x the brightness bounds at `light_scale` x the scale function. Pure. `scale_in` is the saturated cone term for scale_fn 1..3 (ignored for 0). */
float dynlight_flare_brightness(const dynlight_flare_def_t *f, float depth, float light_scale, float scale_in);
/* The cone term of the scale functions (:1007-1025): saturate(cos x k + offset), k = 1 / (cos falloff - cos cutoff), offset = -cos cutoff x k. */
float dynlight_flare_cone(const dynlight_flare_def_t *f, float cosine);

/* One light this frame (lights_preprocess_scene's result). */
typedef struct {
    float pos[3], fwd[3], up[3], left[3];   /* world; the gel axes are the rotated forward / left / up */
    float colour[3];
    float radius, inv_r2, brightness;
    float fscale, foffset;                  /* the cone (rasterizer_xbox.c :1121-1135); fscale 0 = omni */
    int16_t object, gel;
    uint32_t flags;
} dynlight_frame_light_t;

typedef struct {
    dynlight_frame_light_t l[DYNLIGHT_FRAME_MAX];
    int count;
} dynlight_frame_t;

/* A light prepared for one draw (an object's two, or a chunk's): position and forward in the space the vertices are in. */
typedef struct {
    float pos[3], fwd[3], colour[3];
    float r2, inv_r2, fscale, foffset;
    const uint8_t *gel;          /* the gel faces, NULL none (the BSP; a model only for a turning light, level.c LAMP SWEEP, #253) */
    float gaxis[3][3];           /* forward, left, up of the gel, in the space the vertices are in */
    float gel_mix;               /* 1: the gel as it is (the BSP); below 1 the share of it a model takes: 1 - mix + mix x gel. Written by dynlight_draw_world (1) and
                                  * level.c dyn_object_prepare; read only when gel is not NULL, so a draw light built by hand without a gel need not set it */
} dynlight_draw_light_t;
typedef struct {
    dynlight_draw_light_t l[DYNLIGHT_FRAME_MAX];
    int count;
} dynlight_draw_t;

/* Parse a .dyl in memory (the set points into data, which must outlive it; dynlight_load owns its buffer). Allocates the runtime arrays.
 * 0 on success; damage (magic, version, sizes, indexes) returns a negative code and leaves *s empty. */
int dynlight_parse(dynlight_set_t *s, const uint8_t *data, size_t size);
int dynlight_load(dynlight_set_t *s, const char *path);
void dynlight_free(dynlight_set_t *s);
/* 1 when the shader tag carries the transparent-lit bit (shaders.c :298, :332): a sotr / schi / scex without it is drawn unlit. */
int dynlight_shader_lit(const dynlight_set_t *s, uint32_t shader_tag);
/* The self-illumination row of a BSP shader tag, NULL none; and its primary colour at game time t (seconds). */
const dynlight_si_t *dynlight_self_illum(const dynlight_set_t *s, uint32_t shader_tag);
void dynlight_si_colour(const dynlight_si_t *r, float seconds, float rgb[3]);

/* object_compute_function_values for every present object at this game time (incoming from s->incoming). */
void dynlight_update_functions(dynlight_set_t *s, uint32_t game_ticks);
/* lights_preprocess_scene: this frame's lights. cluster_visible(cluster) may be NULL (all); game_seconds drives the gel rotation. The nearest
 * DYNLIGHT_FRAME_MAX to cam are kept. */
void dynlight_frame(const dynlight_set_t *s, dynlight_frame_t *f, const float cam[3], float game_seconds,
                    int (*cluster_visible)(int cluster, void *user), void *user);
/* Light i switched fully on (intensity 1: its upper colour and radius), the gel at its rest angles, wherever the camera is: the lamp glow bake's
 * light (level.c lamp_bake). 0 when it is not placed, not dynamic or submits nothing. Presence is the caller's (the bake runs before the first
 * frame fills `present`). */
int dynlight_full(const dynlight_set_t *s, uint32_t i, dynlight_frame_light_t *out);
/* A light that is no placement (DYNLIGHT_F_PORT_HELD) into this frame, as dynlight_frame keeps them: appended while there is room, else in place of
 * the farthest from cam when nearer. 1 when kept. */
int dynlight_frame_push(dynlight_frame_t *f, const dynlight_frame_light_t *light, const float cam[3]);
/* The light's colour and radius at an intensity (lights_preprocess_scene :1046-1083 with the change colour cc, NULL = white). 0 when it
 * submits nothing. */
int dynlight_colour(const dynlight_light_def_t *L, float intensity, const float *cc, float colour[3], float *radius);
/* find_point_light_for_object over the frame: the brightest DYNLIGHT_PER_OBJECT lights reaching the sphere (owner: the object's own placement
 * index, -1 none). Returns the count; idx[] are frame indexes. */
int dynlight_pick(const dynlight_frame_t *f, const dynlight_set_t *s, const float centre[3], float radius, int owner, int idx[DYNLIGHT_PER_OBJECT]);
/* The same test for more than DYNLIGHT_PER_OBJECT lights: every light reaching the sphere (find_point_light_for_object's test and intensity), the brightest `max`
 * of them, brightest first; intensity[] the OpenCE intensity (brightness x attenuation), idx[] indexes into `lights` (a frame's l[], or the baked lamps). Returns the count. A Dreamcast addition for FAIRY's
 * extra foot cones (shadow.h SHADOW_FOOT_LAYERS): OpenCE keeps only the two brightest for an object's lighting. */
int dynlight_reach(const dynlight_frame_light_t *lights, int count, const dynlight_set_t *s, const float centre[3], float radius, int owner, int *idx, float *intensity, int max);
/* #299: the same two calls for an object of a known class (DYNLIGHT_CLASS_*): a light whose object mask has that class' bit set is left out (dynlight_light_affects). Class 0 = the two
 * calls above. level.c asks once per object (dyn_object_prepare, the shadow layers), never per vertex. */
int dynlight_pick_for(const dynlight_frame_t *f, const dynlight_set_t *s, const float centre[3], float radius, int owner, uint32_t cls, int idx[DYNLIGHT_PER_OBJECT]);
int dynlight_reach_for(const dynlight_frame_light_t *lights, int count, const dynlight_set_t *s, const float centre[3], float radius, int owner, uint32_t cls, int *idx, float *intensity, int max);
/* A frame light into a draw light in world space (BSP: with its gel) scaled by gain. */
void dynlight_draw_world(const dynlight_set_t *s, const dynlight_frame_light_t *fl, float gain, dynlight_draw_light_t *out);
/* The gel's value toward a direction in gel space (texcoord rows applied), bilinear in the face; rgb 0..1. */
void dynlight_gel_sample(const uint8_t *gel, float x, float y, float z, float rgb[3]);

/* The per vertex term (HYPOTHESIS above): adds every draw light to rgb. p: the vertex, n: its normal (any length, same space). */
static inline void dynlight_shade(const dynlight_draw_t *d, float px, float py, float pz, float nx, float ny, float nz, float rgb[3]) {
    const shz_vec3_t n = shz_vec3_init(nx, ny, nz);
    const float nn = shz_vec3_dot(n, n);
    for (int k = 0; k < d->count; k++) {
        const dynlight_draw_light_t *l = &d->l[k];
        const shz_vec3_t L = shz_vec3_init(l->pos[0] - px, l->pos[1] - py, l->pos[2] - pz);
        const float d2 = shz_vec3_dot(L, L);
        if (d2 >= l->r2) continue;
        const float ndl = shz_vec3_dot(n, L);
        if (ndl <= 0.0f) continue;
        float s = (1.0f - d2 * l->inv_r2) * ndl * shz_inv_sqrtf(d2 * nn + 1e-12f);
        if (l->fscale != 0.0f) {   /* the cone: saturate(cos x scale + offset), cos between the light's forward and the way to the vertex */
            float c = -shz_vec3_dot(L, shz_vec3_init(l->fwd[0], l->fwd[1], l->fwd[2])) * shz_inv_sqrtf(d2 + 1e-12f);
            s *= shz_saturatef(c * l->fscale + l->foffset);
        }
        if (s <= 0.0f) continue;
        if (l->gel) {
            float g[3];
            const shz_vec3_t f = shz_vec3_init(l->gaxis[0][0], l->gaxis[0][1], l->gaxis[0][2]);
            const shz_vec3_t lf = shz_vec3_init(l->gaxis[1][0], l->gaxis[1][1], l->gaxis[1][2]);
            const shz_vec3_t u = shz_vec3_init(l->gaxis[2][0], l->gaxis[2][1], l->gaxis[2][2]);
            dynlight_gel_sample(l->gel, shz_vec3_dot(f, L), shz_vec3_dot(lf, L), shz_vec3_dot(u, L), g);   /* (-axis) . (v - p) = axis . L */
            if (l->gel_mix != 1.0f) for (int j = 0; j < 3; j++) g[j] = shz_fmaf(l->gel_mix, g[j], 1.0f - l->gel_mix);   /* a model's share of a turning light's pattern */
            rgb[0] += l->colour[0] * s * g[0];
            rgb[1] += l->colour[1] * s * g[1];
            rgb[2] += l->colour[2] * s * g[2];
        } else {
            rgb[0] += l->colour[0] * s;
            rgb[1] += l->colour[1] * s;
            rgb[2] += l->colour[2] * s;
        }
    }
}

#endif
