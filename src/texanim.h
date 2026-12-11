/* Shader texture animation (CE fidelity plan Phase C, item 4): the per frame uv transform of an animated shader, as OpenCE evaluates it, for the
 * one texture the Dreamcast draws per shader. Portable (no KOS, no PVR), host tested by tests/texanim_test.c (tests/test_texanim.py). Data:
 * tools/assets/texanim.py (DCMD v3 texanim section, DCBS v7 texanim table); docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Texture animation".
 *
 * CONFIRMED (OpenCE source, <OpenCE checkout>/source):
 *   shaders/shaders.c:563-697 shader_texture_animation_evaluate: per axis u, v, r: input = 1 without a render animation, else 1 for source 0,
 *     else the object's function value[source - 1]; value = periodic_function_evaluate(function, (phase + time) / period) x scale x input
 *     (period 0 reads as 1). u = (u_offset - r_center.x) + u value, v likewise, angle = r value + r_offset degrees; the rows are
 *     u' = (cos u_scale, -sin v_scale, 0, cos u - sin v + center.x), v' = (sin u_scale, cos v_scale, 0, cos v + sin u + center.y).
 *   shaders/shaders.c:699-731 shader_environment_texture_animation_evaluate: a senv's u / v offset = periodic(function, time / period) x scale
 *     (the same record with source 0, phase 0, no rotation).
 *   rasterizer_xbox_models.c:2129-2141 (soso): u_scale = base map scale x map u scale, offsets and rotation 0. rasterizer_xbox_transparent_geometry.c
 *     :2094-2104 / :2619-2629 (generic / chicago maps): u_scale = map u scale (x the model's base map scale), u_offset = map u offset, r_offset =
 *     map rotation. The port's uv already carries the model's base map scale, so the record's map_scale is the map's own scale.
 *   rasterizer_xbox_transparent_geometry.c:2739-2747: the chicago framebuffer fade source scales the whole output by the object's function value
 *     (gain); rasterizer_xbox_environment.c:3184 a BSP transparent has no render animation (inputs 1, no fade).
 *   render/render_objects.c:690-692 + models/models.c:1252: the render animation values of an object are its outgoing function values (A..D out).
 *   rasterizer_xbox.c:2204 + render.c:622: time = game time in seconds; retail = ticks / 30 (the linux port's render_interpolation is not retail).
 *   math/periodic_functions.c periodic_function_evaluate: src/objfunc.c objfunc_periodic (time x 25.6 per table entry, 28 cycles per 1024 entries,
 *     so a function's own period is 1 / 0.7 of the tag's number: OpenCE's, kept).
 * DREAMCAST ADAPTATION: one texture per shader (convert_bsp.base_map's map; when that map is static the first animated map of the SAME bitmap,
 * texanim.py); the transform is applied to the vertex uv on the CPU once per frame per part (the Xbox does it in the vertex program). */
#ifndef TEXANIM_H
#define TEXANIM_H

#include <stdint.h>
#include <string.h>

#include "objfunc.h"
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define TEXANIM_RECORD_BYTES 80          /* tools/assets/texanim.py RECORD */
#define TEXANIM_MODEL_HEADER_BYTES 32    /* tools/assets/texanim.py MODEL_HEADER: the object's function sources before the DCMD records */
#define TEXANIM_UV 1u                    /* record flags: the uv moves */
#define TEXANIM_GAIN 2u                  /* the colour follows the object's framebuffer fade function (fade_src) */
#define TEXANIM_FADE_PARALLEL 4u         /* the shader's framebuffer fade mode is fade when parallel (no fade source): level.c facing_fade_vertices */
#define TEXANIM_NONE 0xFFu               /* per shader / material lookup: no record */
enum { TEXANIM_IN_REST = 0, TEXANIM_IN_VEHICLE = 1, TEXANIM_IN_MOUTH = 2,   /* model header: where an incoming value a..d comes from */
       TEXANIM_IN_TREAD_LEFT = 3, TEXANIM_IN_TREAD_RIGHT = 4,   /* 9c TREADS: units/vehicles.c:716-722 `left / right tread position` = tread / wheel circumference (an older
                                                                   * reader takes them as rest values, 0: the treads hold still, as before) */
       TEXANIM_IN_DEVICE = 5 };   /* a machine / control input (`device a..d in`): the live device through objfunc_device_input(in_mode), in_rest while no device is live */

/* The 80 byte record, as on disk (little endian). index: the DCMD shader / DCBS material it belongs to. */
typedef struct {
    uint16_t index;
    uint8_t flags, fade_src;             /* fade_src: 0 none, 1..4 = A..D out (chicago framebuffer fade source) */
    uint8_t func[3], pad0;               /* u, v, r periodic function (OBJFUNC_WAVE_*) */
    uint8_t src[3], pad1;                /* u, v, r source: 0 none, 1..4 = A..D out */
    float period[3], phase[3], scale[3]; /* u, v, r (r scale in degrees) */
    float center[2];                     /* rotation centre (r_center) */
    float map_scale[2], map_offset[2], map_rotation;   /* the map's own scale, offset, rotation in degrees (OpenCE u_scale / u_offset / r_offset) */
    float pad2;
} texanim_rec_t;
_Static_assert(sizeof(texanim_rec_t) == TEXANIM_RECORD_BYTES, "texanim record");

/* The DCMD model header: the object (first object tag drawing this model) whose function values feed the sources. */
typedef struct {
    uint8_t fn_count, vehicle;           /* object functions (64 B objfunc records after this header), the object is a vehicle */
    uint16_t rec_count;
    uint8_t in_kind[4];                  /* TEXANIM_IN_* per incoming a..d */
    float in_rest[4];                    /* the incoming value at rest (tools/assets/texanim.py rest_incoming) */
    uint8_t in_mode[4];                  /* OBJFUNC_DEVICE_* per incoming a..d where in_kind is TEXANIM_IN_DEVICE (0 otherwise); zero in a blob without device inputs */
    uint8_t pad[4];
} texanim_model_hdr_t;
_Static_assert(sizeof(texanim_model_hdr_t) == TEXANIM_MODEL_HEADER_BYTES, "texanim model header");

/* An extra layer (tools/assets/texanim.py extend_layers; DCMD v3 @104 offset, @108 count; gallery.pak blobs only for now): another map of a chicago
 * shader drawn as its own additive pass over the part (the a30 torpedo bridge deck's three 'bridge energy pulse' maps). tag: its bitmap; pad[0] holds
 * the pak entry the loader found (level.c load_model_texanim), -1 none; rec: its scale, offset and animation, rec.index its shader. */
typedef struct { uint32_t tag; int32_t pad[3]; texanim_rec_t rec; } texanim_layer_t;
#define TEXANIM_LAYER_BYTES 96
#define TEXANIM_LAYERS_MAX 16
_Static_assert(sizeof(texanim_layer_t) == TEXANIM_LAYER_BYTES, "texanim layer");

/* u' = u[0] u + u[1] v + u[2], v' = v[0] u + v[1] v + v[2]; gain multiplies the colour. */
typedef struct { float u[3], v[3], gain; } texanim_xf_t;

/* time: game seconds (ticks / 30). values: the object's outgoing function values A..D, NULL when the drawing has no render animation (BSP, sky). */
static inline void texanim_eval(const texanim_rec_t *r, const float *values, float time, texanim_xf_t *o) {
    float x[3];
    for (int a = 0; a < 3; a++) {
        const float period = r->period[a] == 0.0f ? 1.0f : r->period[a];
        float input = 1.0f;
        if (values && r->src[a] >= 1 && r->src[a] <= 4) input = values[r->src[a] - 1];
        x[a] = objfunc_periodic(r->func[a], (r->phase[a] + time) / period) * r->scale[a] * input;
    }
    const float ui = (r->map_offset[0] - r->center[0]) + x[0];
    const float vi = (r->map_offset[1] - r->center[1]) + x[1];
    const float angle = x[2] + r->map_rotation;
    float c = 1.0f, s = 0.0f;
    if (angle != 0.0f) {
        const shz_sincos_t sc = shz_sincosf_deg(shz_fmodf(angle, 360.0f));   /* wrapped: a slide rotation reaches hundreds of degrees */
        c = sc.cos;
        s = sc.sin;
    }
    o->u[0] = c * r->map_scale[0];
    o->u[1] = -(s * r->map_scale[1]);
    o->u[2] = c * ui - s * vi + r->center[0];
    o->v[0] = s * r->map_scale[0];
    o->v[1] = c * r->map_scale[1];
    o->v[2] = c * vi + s * ui + r->center[1];
    o->gain = 1.0f;
    if (values && r->fade_src >= 1 && r->fade_src <= 4) o->gain = values[r->fade_src - 1];
}

static inline void texanim_apply(const texanim_xf_t *t, float *u, float *v) {
    const float a = *u, b = *v;
    *u = t->u[0] * a + t->u[1] * b + t->u[2];
    *v = t->v[0] * a + t->v[1] * b + t->v[2];
}

/* Records out of a table (count at off, file size checked by the caller): -> a malloc'd copy is the caller's; this reads one. */
static inline void texanim_read(const uint8_t *src, texanim_rec_t *out) { dce_memcpy(out, src, sizeof(*out)); }

/* The object's outgoing function values for one placement this frame: OpenCE object_compute_function_values (objfunc_compute) over the model's
 * object function records, the incoming values from in_kind (rest value, the vehicle's, the mouth). vehicle_out: the vehicle sound state's
 * outgoing values when the object is a live vehicle with one (vehsound_function_outputs), else NULL. Stateless per frame (st zeroed):
 * DREAMCAST ADAPTATION, an additive function (flag 2) does not accumulate (none of the texanim objects of a10 / a30 / a50 / b30 has one). */
/* 9c TREADS: 1 when an incoming value of the model is a tread position (the Scorpion's tread shaders scroll by it) */
static inline int texanim_has_tread(const texanim_model_hdr_t *h) {
    for (int i = 0; i < 4; i++) if (h->in_kind[i] == TEXANIM_IN_TREAD_LEFT || h->in_kind[i] == TEXANIM_IN_TREAD_RIGHT) return 1;
    return 0;
}
/* The object's outgoing function values. tread: the vehicle's left / right tread positions (0..1), NULL none. A model with a tread input evaluates its own function chain
 * (objects.c object_compute_function_values, objfunc_compute) with the tread positions for those inputs and the rest values for the others, so the scroll does not wait on
 * the vehicle sound state, which evaluates only the functions its sounds read (vehsound.c, tools/assets/vehicle_audio.py). Otherwise as before: the vehicle sound state's
 * outputs when there are any, else the chain at rest. */
static inline void texanim_object_values_tread(const texanim_model_hdr_t *h, const objfunc_def_t *defs, uint32_t abs_index, uint32_t ticks,
                                               const float *vehicle_out, float mouth, const float *tread, float out[4]) {
    if (vehicle_out && !(tread && texanim_has_tread(h))) {
        for (int i = 0; i < 4; i++) out[i] = vehicle_out[i];
        return;
    }
    float in[4];
    for (int i = 0; i < 4; i++) {
        in[i] = h->in_kind[i] == TEXANIM_IN_MOUTH ? mouth : h->in_rest[i];
        if (tread && h->in_kind[i] == TEXANIM_IN_TREAD_LEFT) in[i] = tread[0];
        if (tread && h->in_kind[i] == TEXANIM_IN_TREAD_RIGHT) in[i] = tread[1];
    }
    objfunc_state_t st;
    dce_memset(&st, 0, sizeof(st));
    objfunc_compute(defs, h->fn_count > OBJFUNC_MAX ? OBJFUNC_MAX : h->fn_count, abs_index, ticks, in, &st);
    for (int i = 0; i < 4; i++) out[i] = st.out[i];
}
static inline void texanim_object_values(const texanim_model_hdr_t *h, const objfunc_def_t *defs, uint32_t abs_index, uint32_t ticks,
                                         const float *vehicle_out, float mouth, float out[4]) {
    texanim_object_values_tread(h, defs, abs_index, ticks, vehicle_out, mouth, NULL, out);
}

#endif
