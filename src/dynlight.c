/* Dynamic lights (dynlight.h has the OpenCE trace and the departures). Portable C, host tested by tests/dynlight_test.c. */
#include "dynlight.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "finite_f32.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

/* ---- the file ---------------------------------------------------------------------------------------------------------------------------
 * 'DCDL' | version u32 | objects u16 | lights u16 | functions u16 | gels u16 | lit shaders u16 | change colours u16 | self-illum u16 | 10 reserved
 * objects   48 B: model_tag u32, pos 3f, kind u8, fn_count u8, fn_first u16, in_mode 4 x u8, in_const 4f, cc_first u16, cc_count u8, pad 5
 * functions 64 B: objfunc.h record (objfunc_def_read)
 * colours   32 B: lower 3f, upper 3f, scaled_by i8, darken_by i8, flags u8, pad 5
 * lights   128 B: object u16, function i8, change_color i8, flags u32, interp u32, radius f, rmod lo f, rmod hi f, cos falloff f, cos cutoff f,
 *                 colour lower argb 4f, colour upper argb 4f, gel s16, gel functions 3 x i8, pad, gel periods 3f, marker[32], pad 12
 * gels    4608 B: 6 faces (D3D order +x -x +y -y +z -z) x 16 x 16 rgb8, rows top down
 * lit shaders 4 B each: shader tag indexes (sotr / schi / scex) with the transparent-lit bit
 * self-illum 64 B: shader tag u32, bitmap tag u32, map scale f, flags u32, primary on 3f, primary off 3f, function i8, pad 3, period f, phase f, pad 12 */

static int finite_all(const float *v, int n) {
    for (int i = 0; i < n; i++)
        if (!finite_f32(v[i])) return 0;
    return 1;
}

void dynlight_free(dynlight_set_t *s) {
    free(s->owned);
    free(s->objects);
    free(s->fns);
    free(s->ccs);
    free(s->lights);
    free(s->placement);
    free(s->present);
    free(s->state);
    free(s->incoming);
    free(s->pose);
    free(s->placed);
    free(s->cluster);
    free(s->si);
    free(s->flares);
    dce_memset(s, 0, sizeof(*s));
}

int dynlight_parse(dynlight_set_t *s, const uint8_t *d, size_t size) {
    dce_memset(s, 0, sizeof(*s));
    if (!d || size < DYNLIGHT_HEADER_BYTES || memcmp(d, "DCDL", 4)) return -1;
    uint32_t version;
    uint16_t c[7], nfl16 = 0;
    dce_memcpy(&version, d + 4, 4);
    dce_memcpy(c, d + 8, sizeof(c));
    dce_memcpy(&nfl16, d + 22, 2);   /* the flare count sits in the header's first spare bytes (0 in a file baked before flares) */
    if (version != DYNLIGHT_VERSION) return -2;
    const uint32_t no = c[0], nl = c[1], nf = c[2], ng = c[3], ns = c[4], nc = c[5], nsi = c[6];
    const uint32_t nfl = nfl16;
    if (no > DYNLIGHT_MAX_OBJECTS || nl > DYNLIGHT_MAX_LIGHTS || nfl > DYNLIGHT_MAX_FLARES) return -3;
    const size_t need = DYNLIGHT_HEADER_BYTES + (size_t)no * DYNLIGHT_OBJECT_BYTES + (size_t)nf * OBJFUNC_RECORD_BYTES + (size_t)nc * DYNLIGHT_CC_BYTES +
                        (size_t)nl * DYNLIGHT_LIGHT_BYTES + (size_t)ng * DYNLIGHT_GEL_BYTES + (size_t)ns * 4 + (size_t)nsi * DYNLIGHT_SI_BYTES + (size_t)nfl * DYNLIGHT_FLARE_BYTES;
    if (need != size) return -4;
    s->objects = calloc(no ? no : 1, sizeof(*s->objects));
    s->fns = calloc(nf ? nf : 1, sizeof(*s->fns));
    s->ccs = calloc(nc ? nc : 1, sizeof(*s->ccs));
    s->lights = calloc(nl ? nl : 1, sizeof(*s->lights));
    s->placement = malloc((no ? no : 1) * sizeof(*s->placement));
    s->present = calloc(no ? no : 1, 1);
    s->state = calloc(no ? no : 1, sizeof(*s->state));
    s->incoming = calloc(no ? no : 1, sizeof(*s->incoming));
    s->pose = calloc(nl ? nl : 1, sizeof(*s->pose));
    s->placed = calloc(nl ? nl : 1, 1);
    s->cluster = malloc((nl ? nl : 1) * sizeof(*s->cluster));
    s->si = calloc(nsi ? nsi : 1, sizeof(*s->si));
    s->flares = calloc(nfl ? nfl : 1, sizeof(*s->flares));
    if (!s->flares ||!s->objects || !s->fns || !s->ccs || !s->lights || !s->placement || !s->present || !s->state || !s->incoming || !s->pose || !s->placed ||
        !s->cluster || !s->si) {
        dynlight_free(s);
        return -5;
    }
    const uint8_t *p = d + DYNLIGHT_HEADER_BYTES;
    for (uint32_t i = 0; i < no; i++, p += DYNLIGHT_OBJECT_BYTES) {
        dynlight_object_def_t *o = &s->objects[i];
        dce_memcpy(&o->model_tag, p, 4);
        dce_memcpy(o->pos, p + 4, 12);
        o->kind = p[16];
        o->fn_count = p[17];
        dce_memcpy(&o->fn_first, p + 18, 2);
        dce_memcpy(o->in_mode, p + 20, 4);
        dce_memcpy(o->in_const, p + 24, 16);
        dce_memcpy(&o->cc_first, p + 40, 2);
        o->cc_count = p[42];
        if (o->fn_count > OBJFUNC_MAX || (uint32_t)o->fn_first + o->fn_count > nf || (uint32_t)o->cc_first + o->cc_count > nc ||
            !finite_all(o->pos, 3) || !finite_all(o->in_const, 4)) {
            dynlight_free(s);
            return -6;
        }
        for (int k = 0; k < 4; k++)
            if (o->in_mode[k] > OBJFUNC_DEVICE_DELAY) { dynlight_free(s); return -6; }
        s->placement[i] = -1;
    }
    for (uint32_t i = 0; i < nf; i++, p += OBJFUNC_RECORD_BYTES) objfunc_def_read(p, &s->fns[i]);
    for (uint32_t i = 0; i < nc; i++, p += DYNLIGHT_CC_BYTES) {
        dynlight_cc_def_t *cc = &s->ccs[i];
        dce_memcpy(cc->lower, p, 12);
        dce_memcpy(cc->upper, p + 12, 12);
        cc->scaled_by = (int8_t)p[24];
        cc->darken_by = (int8_t)p[25];
        cc->flags = p[26];
    }
    for (uint32_t i = 0; i < nl; i++, p += DYNLIGHT_LIGHT_BYTES) {
        dynlight_light_def_t *L = &s->lights[i];
        dce_memcpy(&L->object, p, 2);
        L->function = (int8_t)p[2];
        L->change_color = (int8_t)p[3];
        dce_memcpy(&L->flags, p + 4, 4);
        dce_memcpy(&L->interp, p + 8, 4);
        dce_memcpy(&L->radius, p + 12, 4);
        dce_memcpy(&L->rmod_lo, p + 16, 4);
        dce_memcpy(&L->rmod_hi, p + 20, 4);
        dce_memcpy(&L->cos_falloff, p + 24, 4);
        dce_memcpy(&L->cos_cutoff, p + 28, 4);
        dce_memcpy(L->col_lo, p + 32, 16);
        dce_memcpy(L->col_hi, p + 48, 16);
        dce_memcpy(&L->gel, p + 64, 2);
        L->gel_fn[0] = (int8_t)p[66];
        L->gel_fn[1] = (int8_t)p[67];
        L->gel_fn[2] = (int8_t)p[68];
        dce_memcpy(L->gel_period, p + 72, 12);
        dce_memcpy(L->marker, p + 84, 32);
        L->marker[31] = 0;
        if (L->object >= no || L->gel >= (int)ng || L->gel < -1 || !finite_all(&L->radius, 5) || !finite_all(L->col_lo, 4) ||
            !finite_all(L->col_hi, 4) || !finite_all(L->gel_period, 3) || L->radius < 0.0f) {
            dynlight_free(s);
            return -7;
        }
        s->cluster[i] = -1;
    }
    s->gels = p;
    p += (size_t)ng * DYNLIGHT_GEL_BYTES;
    s->lit_shaders = (const uint32_t *)(const void *)p;   /* 4 aligned: every section above is a multiple of 4 */
    p += (size_t)ns * 4;
    for (uint32_t i = 0; i < nsi; i++, p += DYNLIGHT_SI_BYTES) {
        dynlight_si_t *r = &s->si[i];
        dce_memcpy(&r->shader, p, 4);
        dce_memcpy(&r->bitmap, p + 4, 4);
        dce_memcpy(&r->scale, p + 8, 4);
        dce_memcpy(&r->flags, p + 12, 4);
        dce_memcpy(r->on, p + 16, 12);
        dce_memcpy(r->off, p + 28, 12);
        r->function = (int8_t)p[40];
        dce_memcpy(&r->period, p + 44, 4);
        dce_memcpy(&r->phase, p + 48, 4);
        if (!finite_all(&r->scale, 1) || !finite_all(r->on, 3) || !finite_all(r->off, 3) || !finite_all(&r->period, 2)) {
            dynlight_free(s);
            return -8;
        }
    }
    for (uint32_t i = 0; i < nfl; i++, p += DYNLIGHT_FLARE_BYTES) {
        dynlight_flare_def_t *f = &s->flares[i];
        dce_memcpy(&f->light, p, 2);
        f->scale_fn = p[2];
        f->rot_fn = p[3];
        f->refl_flags = p[4];
        dce_memcpy(&f->near_fade, p + 6, 40);   /* near, far, radius lo / hi, bright lo / hi, rot scale / offset, cos falloff / cutoff */
        dce_memcpy(f->tint, p + 46, 12);
        f->beam = p[58];
        if (f->light >= nl || f->scale_fn > 3 || f->beam > 1 || !finite_all(&f->near_fade, 10) || !finite_all(f->tint, 3)) {
            dynlight_free(s);
            return -9;
        }
    }
    s->flare_count = nfl;
    s->object_count = no;
    s->light_count = nl;
    s->fn_count = nf;
    s->gel_count = ng;
    s->lit_shader_count = ns;
    s->cc_count = nc;
    s->si_count = nsi;
    return 0;
}

int dynlight_load(dynlight_set_t *s, const char *path) {
    dce_memset(s, 0, sizeof(*s));
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return -1;
    uint8_t *buf = NULL;
    long n = -1;
    if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
    if (n > 0 && fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)n)) && fread(buf, 1, (size_t)n, f) == (size_t)n) {
        fclose(f);
        int r = dynlight_parse(s, buf, (size_t)n);
        if (r < 0) { free(buf); return r; }
        s->owned = buf;
        return 0;
    }
    fclose(f);
    free(buf);
    return -1;
}

int dynlight_shader_lit(const dynlight_set_t *s, uint32_t tag) {
    for (uint32_t i = 0; i < s->lit_shader_count; i++) {
        uint32_t v;
        dce_memcpy(&v, &s->lit_shaders[i], 4);
        if (v == tag) return 1;
    }
    return 0;
}

const dynlight_si_t *dynlight_self_illum(const dynlight_set_t *s, uint32_t tag) {
    for (uint32_t i = 0; i < s->si_count; i++)
        if (s->si[i].shader == tag) return &s->si[i];
    return NULL;
}

/* rasterizer_xbox_environment.c :838-866: primary = off x (1 - v) + on x v (OpenCE asserts a nonzero period; 0 reads as v = 1 here) */
void dynlight_si_colour(const dynlight_si_t *r, float seconds, float rgb[3]) {
    const float v = r->period != 0.0f ? objfunc_periodic(r->function, (seconds + r->phase) / r->period) : 1.0f;
    for (int k = 0; k < 3; k++) rgb[k] = r->off[k] * (1.0f - v) + r->on[k] * v;
}

void dynlight_update_functions(dynlight_set_t *s, uint32_t ticks) {
    for (uint32_t i = 0; i < s->object_count; i++) {
        const dynlight_object_def_t *o = &s->objects[i];
        if (!s->present[i] || !o->fn_count) continue;
        objfunc_compute(&s->fns[o->fn_first], o->fn_count, (uint32_t)(s->placement[i] < 0 ? 0 : s->placement[i]), ticks, s->incoming[i], &s->state[i]);
    }
}

/* rgb_colors_interpolate (bitmap_utilities.c:2683) in rgb: the hsv flag is not followed (HYPOTHESIS: no a10 light sets it) */
static void lerp3(const float *a, const float *b, float t, float *out) {
    for (int k = 0; k < 3; k++) out[k] = shz_lerpf(a[k], b[k], t);
}

int dynlight_colour(const dynlight_light_def_t *L, float i, const float *cc, float colour[3], float *radius) {
    lerp3(L->col_lo + 1, L->col_hi + 1, i, colour);
    if (cc) {   /* rgb_colors_interpolate_and_scale :2745-2785 */
        if (L->col_lo[0] > 0.0001f || L->col_hi[0] > 0.0001f) {
            const float a = shz_lerpf(L->col_lo[0], L->col_hi[0], i);
            for (int k = 0; k < 3; k++) colour[k] = shz_lerpf(cc[k], colour[k], a);
        } else {
            for (int k = 0; k < 3; k++) colour[k] *= cc[k];
        }
    }
    for (int k = 0; k < 3; k++) colour[k] = shz_clampf(colour[k], 0.0f, 1.0f);
    if (colour[0] == 0.0f && colour[1] == 0.0f && colour[2] == 0.0f) return 0;
    *radius = shz_lerpf(L->rmod_lo, L->rmod_hi, i) * L->radius;
    return *radius != 0.0f;
}

static float incoming_ref(const dynlight_set_t *s, uint32_t obj, int ref) {   /* OBJECT_INCOMING_FUNCTION_GET_VALUE */
    if (ref >= 1 && ref <= 4) return s->incoming[obj][ref - 1];
    if (ref >= 5 && ref <= 8) return s->state[obj].out[ref - 5];
    return 0.0f;
}

/* object_compute_change_colors (objects.c:5510-5563) for one colour; no scaled_by: white (dynlight.h departure) */
static void change_colour(const dynlight_set_t *s, uint32_t obj, int index, float out[3]) {
    out[0] = out[1] = out[2] = 1.0f;
    const dynlight_object_def_t *o = &s->objects[obj];
    if (index < 0 || index >= o->cc_count) return;
    const dynlight_cc_def_t *cc = &s->ccs[o->cc_first + index];
    if (cc->scaled_by) lerp3(cc->lower, cc->upper, incoming_ref(s, obj, cc->scaled_by), out);
    if (cc->darken_by) {
        const float k = incoming_ref(s, obj, cc->darken_by);
        out[0] *= k; out[1] *= k; out[2] *= k;
    }
    for (int k = 0; k < 3; k++) out[k] = shz_clampf(out[k], 0.0f, 1.0f);
}

/* matrix4x3_rotation_from_angles (matrix_math.c:656-686) then matrix4x3_transform_normal: v.x n[0] + v.y n[1] + v.z n[2] */
static void rotate_angles(float yaw, float pitch, float roll, const float v[3], float out[3]) {
    const shz_sincos_t r = shz_sincosf(roll), p = shz_sincosf(pitch), y = shz_sincosf(yaw);
    const float spcr = p.sin * r.cos, spsr = p.sin * r.sin;
    const float n[3][3] = { { y.cos * p.cos, y.sin * r.cos - y.cos * spsr, y.cos * spcr + y.sin * r.sin },
                            { -(y.sin * p.cos), y.sin * spsr + y.cos * r.cos, y.cos * r.sin - y.sin * spcr },
                            { -p.sin, -(p.cos * r.sin), p.cos * r.cos } };
    for (int k = 0; k < 3; k++) out[k] = v[0] * n[0][k] + v[1] * n[1][k] + v[2] * n[2][k];
}

/* One light at an intensity: lights_preprocess_scene's colour, radius, cone and gel axes (the gel rotated to `seconds`). 0 when it submits nothing. */
static int light_eval(const dynlight_set_t *s, uint32_t i, float intensity, float seconds, dynlight_frame_light_t *o) {
    const dynlight_light_def_t *L = &s->lights[i];
    float cc[3], colour[3], radius;
    change_colour(s, L->object, L->change_color, cc);
    if (!dynlight_colour(L, intensity, cc, colour, &radius)) return 0;   /* cc: white for NONE (global_real_rgb_white) */
    const float *pose = s->pose[i];
    dce_memcpy(o->pos, pose, 12);
    dce_memcpy(o->fwd, pose + 3, 12);
    dce_memcpy(o->up, pose + 6, 12);
    dce_memcpy(o->colour, colour, 12);
    o->radius = radius;
    o->inv_r2 = 1.0f / (radius * radius);
    o->brightness = colour[0] * 0.299f + colour[1] * 0.587f + colour[2] * 0.114f;
    if (L->cos_falloff != -1.0f && L->cos_falloff != L->cos_cutoff) {
        o->fscale = 1.0f / (L->cos_falloff - L->cos_cutoff);
        o->foffset = -(o->fscale * L->cos_cutoff);
    } else {
        o->fscale = 0.0f;
        o->foffset = 1.0f;
    }
    o->object = (int16_t)L->object;
    o->gel = L->gel;
    o->flags = L->flags;
    o->left[0] = o->left[1] = o->left[2] = 0.0f;   /* only a gel light has the left axis */
    if (L->gel >= 0) {   /* rasterizer_xbox_environment.c :1192-1212 */
        float a[3];
        for (int k = 0; k < 3; k++) {
            a[k] = L->gel_period[k] > 0.0f ? objfunc_periodic(L->gel_fn[k], seconds / L->gel_period[k]) * 6.2831855f : 0.0f;
            if (L->gel_period[k] > 0.0f && L->gel_fn[k] != OBJFUNC_WAVE_ONE && L->gel_fn[k] >= 0 && L->gel_fn[k] < OBJFUNC_WAVES) o->flags |= DYNLIGHT_F_PORT_SPIN;   /* a wave that moves (objfunc_periodic: ONE and unknown waves are constant) */
        }
        float fw[3], up[3];
        rotate_angles(a[0], a[1], a[2], pose + 3, fw);
        rotate_angles(a[0], a[1], a[2], pose + 6, up);
        const shz_vec3_t l = shz_vec3_normalize(shz_vec3_cross(shz_vec3_init(fw[0], fw[1], fw[2]), shz_vec3_init(up[0], up[1], up[2])));
        dce_memcpy(o->fwd, fw, 12);   /* the gel's axes; the cone (none for a gel light in the census) uses the same forward */
        dce_memcpy(o->up, up, 12);
        o->left[0] = l.x; o->left[1] = l.y; o->left[2] = l.z;
    }
    return 1;
}

void dynlight_frame(const dynlight_set_t *s, dynlight_frame_t *f, const float cam[3], float seconds,
                    int (*cluster_visible)(int cluster, void *user), void *user) {
    float dist[DYNLIGHT_FRAME_MAX];
    f->count = 0;
    for (uint32_t i = 0; i < s->light_count; i++) {
        const dynlight_light_def_t *L = &s->lights[i];
        if (!s->placed[i] || !s->present[L->object] || !(L->flags & DYNLIGHT_F_DYNAMIC)) continue;
        if (cluster_visible && s->cluster[i] >= 0 && !cluster_visible(s->cluster[i], user)) continue;
        float intensity;
        objfunc_value(&s->state[L->object], L->function, &intensity);
        dynlight_frame_light_t light;
        if (!light_eval(s, i, intensity, seconds, &light)) continue;
        const float *pose = s->pose[i];
        const float dx = pose[0] - cam[0], dy = pose[1] - cam[1], dz = pose[2] - cam[2], dd = shz_mag_sqr3f(dx, dy, dz);
        int at = f->count;
        if (at == DYNLIGHT_FRAME_MAX) {   /* full: replace the farthest when this one is nearer */
            int far = 0;
            for (int k = 1; k < f->count; k++)
                if (dist[k] > dist[far]) far = k;
            if (dist[far] <= dd) continue;
            at = far;
        } else f->count++;
        dist[at] = dd;
        f->l[at] = light;
    }
}

float dynlight_flare_cone(const dynlight_flare_def_t *f, float cosine) {
    const float d = f->cos_falloff - f->cos_cutoff;
    if (shz_fabsf(d) < 1e-6f) return cosine >= f->cos_cutoff ? 1.0f : 0.0f;   /* a degenerate cone (also keeps 1 / d finite) */
    const float k = 1.0f / d;
    return shz_clampf(cosine * k - f->cos_cutoff * k, 0.0f, 1.0f);
}

float dynlight_flare_brightness(const dynlight_flare_def_t *f, float depth, float light_scale, float scale_in) {
    float b = 1.0f;
    if (f->far_fade > 0.0f) {   /* :984-995 */
        const float span = f->near_fade - f->far_fade;
        b = shz_fabsf(span) < 1e-6f ? (depth < f->far_fade ? 1.0f : 0.0f) : shz_clampf((depth - f->far_fade) / span, 0.0f, 1.0f);
    }
    const float fn = f->scale_fn ? scale_in : 1.0f;
    return b * shz_lerpf(f->bright_lo, f->bright_hi, light_scale) * fn;   /* :1037-1045 */
}

int dynlight_flare_eval(const dynlight_set_t *s, uint32_t i, dynlight_flare_frame_t *out) {
    if (i >= s->flare_count) return 0;
    const dynlight_flare_def_t *f = &s->flares[i];
    const dynlight_light_def_t *L = &s->lights[f->light];
    if (!s->placed[f->light] || !s->present[L->object]) return 0;
    float intensity;
    objfunc_value(&s->state[L->object], L->function, &intensity);
    float cc[3], colour[3], radius;
    change_colour(s, L->object, L->change_color, cc);
    if (!dynlight_colour(L, intensity, cc, colour, &radius)) return 0;
    const float alpha = shz_lerpf(L->col_lo[0], L->col_hi[0], intensity);   /* compressed_light_color alpha (:954-955, :998) */
    if (alpha <= 0.0f) return 0;
    const float *pose = s->pose[f->light];
    dce_memcpy(out->pos, pose, 12);
    dce_memcpy(out->fwd, pose + 3, 12);
    if (f->tint[0] != 0.0f || f->tint[1] != 0.0f || f->tint[2] != 0.0f) dce_memcpy(out->rgb, f->tint, 12);
    else dce_memcpy(out->rgb, colour, 12);
    out->alpha = shz_clampf(alpha, 0.0f, 1.0f);
    out->scale = shz_clampf(intensity, 0.0f, 1.0f);
    return 1;
}

int dynlight_frame_push(dynlight_frame_t *f, const dynlight_frame_light_t *light, const float cam[3]) {
    if (f->count < DYNLIGHT_FRAME_MAX) {
        f->l[f->count++] = *light;
        return 1;
    }
    int far = -1;
    float far_dd = shz_mag_sqr3f(light->pos[0] - cam[0], light->pos[1] - cam[1], light->pos[2] - cam[2]);
    for (int k = 0; k < f->count; k++) {
        const float e = shz_mag_sqr3f(f->l[k].pos[0] - cam[0], f->l[k].pos[1] - cam[1], f->l[k].pos[2] - cam[2]);
        if (e > far_dd) { far_dd = e; far = k; }
    }
    if (far < 0) return 0;
    f->l[far] = *light;
    return 1;
}

int dynlight_full(const dynlight_set_t *s, uint32_t i, dynlight_frame_light_t *out) {
    if (i >= s->light_count || !s->placed[i] || !(s->lights[i].flags & DYNLIGHT_F_DYNAMIC)) return 0;
    return light_eval(s, i, 1.0f, 0.0f, out);
}

int dynlight_pick(const dynlight_frame_t *f, const dynlight_set_t *s, const float c[3], float radius, int owner, int idx[DYNLIGHT_PER_OBJECT]) {
    return dynlight_pick_for(f, s, c, radius, owner, 0, idx);
}

int dynlight_pick_for(const dynlight_frame_t *f, const dynlight_set_t *s, const float c[3], float radius, int owner, uint32_t cls, int idx[DYNLIGHT_PER_OBJECT]) {
    float best[DYNLIGHT_PER_OBJECT];
    int count = 0;
    for (int k = 0; k < f->count; k++) {
        const dynlight_frame_light_t *l = &f->l[k];
        if ((l->flags & DYNLIGHT_F_DONT_LIGHT_OWN) && owner >= 0 && s->placement[l->object] == owner) continue;
        if (!dynlight_light_affects(l->flags, cls)) continue;   /* #299: the editor's object mask */
        const shz_vec3_t d = shz_vec3_init(l->pos[0] - c[0], l->pos[1] - c[1], l->pos[2] - c[2]);
        const float distance = shz_sqrtf(shz_vec3_dot(d, d));
        if (!(distance < radius + l->radius)) continue;
        const float intensity = l->brightness * (1.0f - distance * distance * l->inv_r2);
        int at;
        if (count < DYNLIGHT_PER_OBJECT) at = count++;
        else {   /* the dimmest is replaced when it is dimmer than this one (object_lights.c :2026-2046) */
            int dim = -1;
            float minimum = 3.402823466e+38f;
            for (int j = 0; j < count; j++)
                if (minimum > best[j]) { minimum = best[j]; dim = j; }
            if (!(minimum < intensity)) continue;
            at = dim;
        }
        idx[at] = k;
        best[at] = intensity;
    }
    return count;
}

int dynlight_reach(const dynlight_frame_light_t *lights, int light_count, const dynlight_set_t *s, const float c[3], float radius, int owner, int *idx, float *intensity, int max) {
    return dynlight_reach_for(lights, light_count, s, c, radius, owner, 0, idx, intensity, max);
}

int dynlight_reach_for(const dynlight_frame_light_t *lights, int light_count, const dynlight_set_t *s, const float c[3], float radius, int owner, uint32_t cls, int *idx, float *intensity, int max) {
    int count = 0;
    for (int k = 0; k < light_count && max > 0; k++) {
        const dynlight_frame_light_t *l = &lights[k];
        if ((l->flags & DYNLIGHT_F_DONT_LIGHT_OWN) && owner >= 0 && s->placement[l->object] == owner) continue;
        if (!dynlight_light_affects(l->flags, cls)) continue;   /* #299 */
        const shz_vec3_t d = shz_vec3_init(l->pos[0] - c[0], l->pos[1] - c[1], l->pos[2] - c[2]);
        const float distance = shz_sqrtf(shz_vec3_dot(d, d));
        if (!(distance < radius + l->radius)) continue;
        const float value = l->brightness * (1.0f - distance * distance * l->inv_r2);
        int at;
        if (count < max) at = count++;
        else if (intensity[max - 1] < value) at = max - 1;   /* full: the dimmest, the last, goes */
        else continue;
        while (at > 0 && intensity[at - 1] < value) {   /* keep the list brightest first (ties keep the frame order) */
            idx[at] = idx[at - 1];
            intensity[at] = intensity[at - 1];
            at--;
        }
        idx[at] = k;
        intensity[at] = value;
    }
    return count;
}

void dynlight_draw_world(const dynlight_set_t *s, const dynlight_frame_light_t *fl, float gain, dynlight_draw_light_t *o) {
    dce_memcpy(o->pos, fl->pos, 12);
    dce_memcpy(o->fwd, fl->fwd, 12);
    for (int k = 0; k < 3; k++) o->colour[k] = fl->colour[k] * gain;
    o->r2 = fl->radius * fl->radius;
    o->inv_r2 = fl->inv_r2;
    o->fscale = fl->fscale;
    o->foffset = fl->foffset;
    o->gel = fl->gel >= 0 && (uint32_t)fl->gel < s->gel_count ? s->gels + (size_t)fl->gel * DYNLIGHT_GEL_BYTES : NULL;
    dce_memcpy(o->gaxis[0], fl->fwd, 12);
    dce_memcpy(o->gaxis[1], fl->left, 12);
    dce_memcpy(o->gaxis[2], fl->up, 12);
    o->gel_mix = 1.0f;
}

/* The D3D / OpenGL cube face table (env_reflect.face_select), then bilinear at texel centres inside the face. */
void dynlight_gel_sample(const uint8_t *gel, float x, float y, float z, float rgb[3]) {
    const float ax = shz_fabsf(x), ay = shz_fabsf(y), az = shz_fabsf(z);
    int face;
    float sc, tc, ma;
    if (ax >= ay && ax >= az) {
        ma = ax;
        if (x >= 0.0f) { face = 0; sc = -z; tc = -y; } else { face = 1; sc = z; tc = -y; }
    } else if (ay >= az) {
        ma = ay;
        if (y >= 0.0f) { face = 2; sc = x; tc = z; } else { face = 3; sc = x; tc = -z; }
    } else {
        ma = az;
        if (z >= 0.0f) { face = 4; sc = x; tc = -y; } else { face = 5; sc = -x; tc = -y; }
    }
    if (ma < 1e-30f) { rgb[0] = rgb[1] = rgb[2] = 0.0f; return; }
    const float inv = 0.5f / ma;
    const float n = (float)DYNLIGHT_GEL_SIDE;
    const float fx = shz_clampf((sc * inv + 0.5f) * n - 0.5f, 0.0f, n - 1.0f), fy = shz_clampf((tc * inv + 0.5f) * n - 0.5f, 0.0f, n - 1.0f);
    const int x0 = (int)fx, y0 = (int)fy;
    const int x1 = x0 + 1 < DYNLIGHT_GEL_SIDE ? x0 + 1 : x0, y1 = y0 + 1 < DYNLIGHT_GEL_SIDE ? y0 + 1 : y0;
    const float wx = fx - (float)x0, wy = fy - (float)y0;
    const uint8_t *f = gel + (size_t)face * DYNLIGHT_GEL_SIDE * DYNLIGHT_GEL_SIDE * 3;
    const uint8_t *a = f + (y0 * DYNLIGHT_GEL_SIDE + x0) * 3, *b = f + (y0 * DYNLIGHT_GEL_SIDE + x1) * 3;
    const uint8_t *c = f + (y1 * DYNLIGHT_GEL_SIDE + x0) * 3, *d = f + (y1 * DYNLIGHT_GEL_SIDE + x1) * 3;
    for (int k = 0; k < 3; k++)
        rgb[k] = shz_lerpf(shz_lerpf(a[k], b[k], wx), shz_lerpf(c[k], d[k], wx), wy) * (1.0f / 255.0f);
}
