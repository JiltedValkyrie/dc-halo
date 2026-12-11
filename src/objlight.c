/* Object lighting from the object light grid (src/objlight.h; format and OpenCE citations in tools/assets/export_object_lights.py). */
#include "objlight.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define FILE_MAX_BYTES (8u * 1024u * 1024u)
#define Z_UNIT (1.0f / 64.0f)

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static float rdf(const uint8_t *p) {
    uint32_t u = rd32(p);
    float f;
    dce_memcpy(&f, &u, 4);
    return f;
}

/* object_lights.c:471-484 default_object_lighting */
void objlight_default_object(objlight_lighting_t *o) {
    static const objlight_lighting_t d = {
        { 0.2f, 0.2f, 0.2f },
        { 1.0f, 1.0f, 1.0f }, { -0.577f, -0.577f, -0.577f },
        { 0.4f, 0.4f, 0.5f }, { 0.0f, 0.0f, 1.0f },
        { 0.5f, 1.0f, 1.0f, 1.0f },
        { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 0.0f },
    };
    *o = d;
}

void objlight_vertex_colour(const objlight_lighting_t *l, const float n[3], float rgb[3]) {
    shz_vec3_t nv = shz_vec3_init(n[0], n[1], n[2]);
    shz_vec2_t d = shz_vec3_dot2(nv, shz_vec3_init(-l->light0_dir[0], -l->light0_dir[1], -l->light0_dir[2]),
                                 shz_vec3_init(-l->light1_dir[0], -l->light1_dir[1], -l->light1_dir[2]));
    float d0 = shz_fmaxf(d.x, 0.0f), d1 = shz_fmaxf(d.y, 0.0f);
    for (int k = 0; k < 3; k++)
        rgb[k] = l->ambient[k] + l->light0_color[k] * d0 + l->light1_color[k] * d1;
}

/* by the exponent bits: the game builds with -ffast-math (finite math only), which may fold isfinite() to true */
static int finite_at(const uint8_t *p) { return ((rd32(p) >> 23) & 0xFF) != 0xFF; }

int objlight_parse(objlight_grid_t *g, const uint8_t *d, size_t size) {
    dce_memset(g, 0, sizeof(*g));
    objlight_default_object(&g->dflt);
    if (!d || size < OBJLIGHT_HEADER_BYTES || memcmp(d, "DCOL", 4))
        return -1;
    if (rd32(d + 4) != OBJLIGHT_VERSION)
        return -2;
    uint32_t flags = rd32(d + 8), nx = rd16(d + 12), ny = rd16(d + 14);
    float cell = rdf(d + 16), x0 = rdf(d + 20), y0 = rdf(d + 24), z0 = rdf(d + 28);
    uint32_t layers = rd32(d + 32), cells = rd32(d + 36);
    if (!nx || !ny || cells != nx * ny || !finite_at(d + 16) || !(cell > 0.0f) || !finite_at(d + 20) || !finite_at(d + 24) || !finite_at(d + 28))
        return -3;
    uint64_t want = (uint64_t)OBJLIGHT_HEADER_BYTES + ((uint64_t)ny + 1) * 4 + (uint64_t)cells * 2 + (uint64_t)layers * OBJLIGHT_LAYER_BYTES;
    if (want != size)
        return -4;
    float bounds[6], block[19];
    for (int i = 0; i < 6; i++) {
        bounds[i] = rdf(d + 40 + 4 * i);
        if (!finite_at(d + 40 + 4 * i))
            return -3;
    }
    for (int i = 0; i < 19; i++) {
        block[i] = rdf(d + 64 + 4 * i);
        if ((flags & 1) && !finite_at(d + 64 + 4 * i))
            return -3;
    }
    const uint8_t *rows = d + OBJLIGHT_HEADER_BYTES, *cols = rows + ((size_t)ny + 1) * 4;
    if (rd32(rows) != 0 || rd32(rows + (size_t)ny * 4) != layers)
        return -5;
    for (uint32_t y = 0; y < ny; y++) {
        uint32_t a = rd32(rows + (size_t)y * 4), b = rd32(rows + ((size_t)y + 1) * 4);
        if (b < a)
            return -5;
        uint32_t total = b - a, prev = 0;
        for (uint32_t x = 0; x < nx; x++) {
            uint32_t off = rd16(cols + ((size_t)y * nx + x) * 2);
            if ((x == 0 && off != 0) || off < prev || off > total)
                return -6;
            prev = off;
        }
    }
    g->rows = rows;
    g->cols = cols;
    g->layers = cols + (size_t)cells * 2;
    g->nx = nx;
    g->ny = ny;
    g->layer_count = layers;
    g->cell = cell;
    g->inv_cell = 1.0f / cell;
    g->x0 = x0;
    g->y0 = y0;
    g->z0 = z0;
    dce_memcpy(g->bounds, bounds, sizeof(bounds));
    if (flags & 1) {
        g->has_default = 1;
        dce_memcpy(g->dflt.ambient, block, 12);
        g->dflt.reflection_tint[0] = block[3];
        g->dflt.reflection_tint[1] = block[4];
        g->dflt.reflection_tint[2] = block[5];
        g->dflt.reflection_tint[3] = block[6];
        dce_memcpy(g->dflt.light0_color, block + 7, 12);
        dce_memcpy(g->dflt.light0_dir, block + 10, 12);
        dce_memcpy(g->dflt.light1_color, block + 13, 12);
        dce_memcpy(g->dflt.light1_dir, block + 16, 12);
    }
    return 0;
}

int objlight_load(objlight_grid_t *g, const char *path) {
    dce_memset(g, 0, sizeof(*g));
    objlight_default_object(&g->dflt);
    FILE *f = fopen(path, "rb");
    if (!f)
        return -10;
    uint8_t *buf = NULL;
    long size = -1;
    if (fseek(f, 0, SEEK_END) == 0)
        size = ftell(f);
    if (size >= OBJLIGHT_HEADER_BYTES && (unsigned long)size <= FILE_MAX_BYTES && fseek(f, 0, SEEK_SET) == 0 && (buf = (uint8_t *)malloc((size_t)size)) &&
        fread(buf, 1, (size_t)size, f) == (size_t)size) {
        fclose(f);
        int rc = objlight_parse(g, buf, (size_t)size);
        if (rc < 0) {
            free(buf);
            return rc;
        }
        g->owned = buf;
        return 0;
    }
    fclose(f);
    free(buf);
    return -11;
}

void objlight_free(objlight_grid_t *g) {
    free(g->owned);
    dce_memset(g, 0, sizeof(*g));
    objlight_default_object(&g->dflt);
}

void objlight_default(const objlight_grid_t *g, objlight_lighting_t *out) {
    if (g && g->has_default)
        *out = g->dflt;
    else
        objlight_default_object(out);
}

/* ---------------------------------------------------------------- one layer -> build_distant_lights */
static shz_vec3_t oct_decode(uint8_t bx, uint8_t by) {
    int sx = (int8_t)bx, sy = (int8_t)by;
    if (sx == -128 && sy == -128)
        return shz_vec3_init(0.0f, 0.0f, 0.0f);   /* none */
    float x = (float)sx * (1.0f / 127.0f), y = (float)sy * (1.0f / 127.0f);
    float z = 1.0f - shz_fabsf(x) - shz_fabsf(y);
    if (z < 0.0f) {
        float nx = (1.0f - shz_fabsf(y)) * (x >= 0.0f ? 1.0f : -1.0f);
        float ny = (1.0f - shz_fabsf(x)) * (y >= 0.0f ? 1.0f : -1.0f);
        x = nx;
        y = ny;
    }
    return shz_vec3_normalize_safe(shz_vec3_init(x, y, z));
}

/* object_lights.c:2392-2413 with radiosity accuracy 1: the shadow vector is light 0's direction with its horizontal part kept and its vertical part
 * -sqrt(1 - h^2), or, past 45 degrees from straight down (h >= 0.707), the horizontal part scaled to 0.707 and k = -0.707; the shadow colour is
 * 1 - 1.3 x light 0's colour, pinned to [object_light_ambient_base 0.03, 1]. */
static void shadow_from_light0(objlight_lighting_t *o) {
    float i = o->light0_dir[0], j = o->light0_dir[1];
    float h = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(i, j)));
    if (h < 0.707f) {
        o->shadow_dir[0] = i;
        o->shadow_dir[1] = j;
        o->shadow_dir[2] = -shz_sqrtf(1.0f - h * h);
    } else {
        float s = shz_divf(0.707f, h);
        o->shadow_dir[0] = i * s;
        o->shadow_dir[1] = j * s;
        o->shadow_dir[2] = -0.707f;
    }
    for (int k = 0; k < 3; k++)
        o->shadow_color[k] = shz_clampf(1.0f - o->light0_color[k] * 1.3f, 0.03f, 1.0f);
}

/* object_lights.c:1704-1726 brighten_real_rgb_color */
static void brighten(float c[3], float fraction) {
    float mx = shz_fmaxf(c[0], shz_fmaxf(c[1], c[2])), scale = fraction + 1.0f, scaled = scale * mx;
    if (scaled > 1.0f)
        scale = 1.0f / mx;
    else if (scaled < fraction)
        scale = mx > 0.0f ? fraction / mx : 1.0f;
    for (int k = 0; k < 3; k++)
        c[k] *= scale;
}

/* build_distant_lights, object_lights.c:2361-2424.  The grid keeps the radiosity normal unit length (its length, the radiosity accuracy, is not
 * exported), so accuracy is 1 here: the shadow vector is light 0's direction and the shadow colour gets no (1 - accuracy) / 2 lift (:2354, :2369). */
static void layer_lighting(const uint8_t *r, unsigned flags, objlight_lighting_t *o) {
    float lm[3], df[3];
    for (int k = 0; k < 3; k++) {
        lm[k] = (float)r[2 + k] * (1.0f / 255.0f);
        df[k] = (float)r[5 + k] * (1.0f / 255.0f);
    }
    float brightness = shz_dot6f(lm[0], lm[1], lm[2], 0.299f, 0.587f, 0.114f);   /* real_rgb_color_brightness, bitmap_utilities.c:2265 */
    shz_vec3_t rn = oct_decode(r[8], r[9]), sn = oct_decode(r[10], r[11]);
    for (int k = 0; k < 3; k++) {
        o->ambient[k] = lm[k] * 0.4f + 0.03f;                     /* object_light_ambient_scale / _base */
        o->light0_color[k] = lm[k];
        o->light1_color[k] = df[k] * 1.0f * brightness;           /* object_light_secondary_scale */
        o->reflection_tint[1 + k] = shz_saturatef(df[k] * 3.0f + 0.5f) * shz_saturatef(lm[k] * 2.0f + 0.25f);
    }
    o->reflection_tint[0] = shz_saturatef(brightness * 1.5f + 0.25f);
    o->light0_dir[0] = -rn.x;
    o->light0_dir[1] = -rn.y;
    o->light0_dir[2] = -rn.z;
    o->light1_dir[0] = sn.x;
    o->light1_dir[1] = sn.y;
    o->light1_dir[2] = sn.z;
    shadow_from_light0(o);
    if (flags & OBJLIGHT_BRIGHTEN) {
        brighten(o->ambient, 0.2f);
        brighten(o->light0_color, 0.3f);
        brighten(o->light1_color, 0.2f);
        brighten(o->reflection_tint + 1, 0.5f);
        o->reflection_tint[0] = 1.0f;
    }
}

/* ---------------------------------------------------------------- the query */
typedef struct {
    float w, z;
    const uint8_t *rec;
} cand_t;

/* The first layer of a column (highest first) at or below z and within the 10 unit ray. */
static int column_layer(const objlight_grid_t *g, uint32_t cx, uint32_t cy, float z, const uint8_t **rec, float *lz) {
    uint32_t row = rd32(g->rows + (size_t)cy * 4), total = rd32(g->rows + ((size_t)cy + 1) * 4) - row;
    uint32_t i = rd16(g->cols + ((size_t)cy * g->nx + cx) * 2);
    uint32_t end = cx + 1 < g->nx ? rd16(g->cols + ((size_t)cy * g->nx + cx + 1) * 2) : total;
    for (; i < end; i++) {
        const uint8_t *r = g->layers + ((size_t)row + i) * OBJLIGHT_LAYER_BYTES;
        float rz = g->z0 + (float)(r[0] | (r[1] << 8)) * Z_UNIT;
        if (rz > z + OBJLIGHT_Z_EPS)
            continue;
        if (rz < z - OBJLIGHT_RAY - OBJLIGHT_Z_EPS)
            return 0;
        *rec = r;
        *lz = rz;
        return 1;
    }
    return 0;
}

int objlight_point(const objlight_grid_t *g, const float p[3], unsigned flags, objlight_lighting_t *out) {
    if (!g || !g->layer_count) {
        objlight_default(g, out);
        return 0;
    }
    float fx = (p[0] - g->x0) * g->inv_cell, fy = (p[1] - g->y0) * g->inv_cell;
    if (!(fx > -2.0f && fx < (float)g->nx + 1.0f && fy > -2.0f && fy < (float)g->ny + 1.0f && p[2] == p[2])) {   /* also NaN */
        objlight_default(g, out);
        return 0;
    }
    int ix = (int)shz_floorf(fx), iy = (int)shz_floorf(fy);
    float ax = fx - (float)ix, ay = fy - (float)iy;
    cand_t cands[4];
    int n = 0, ref = 0;
    for (int dy = 0; dy < 2; dy++)
        for (int dx = 0; dx < 2; dx++) {
            int cx = ix + dx, cy = iy + dy;
            if (cx < 0 || cy < 0 || cx >= (int)g->nx || cy >= (int)g->ny)
                continue;
            cand_t c;
            c.w = (dx ? ax : 1.0f - ax) * (dy ? ay : 1.0f - ay);
            if (!column_layer(g, (uint32_t)cx, (uint32_t)cy, p[2], &c.rec, &c.z))
                continue;
            if (n && c.w > cands[ref].w)
                ref = n;
            cands[n++] = c;
        }
    if (!n) {
        objlight_default(g, out);
        return 0;
    }
    float total = 0.0f;
    int used[4], u = 0;
    for (int i = 0; i < n; i++)
        if (shz_fabsf(cands[i].z - cands[ref].z) <= OBJLIGHT_STEP_Z) {
            used[u++] = i;
            total += cands[i].w;
        }
    dce_memset(out, 0, sizeof(*out));
    shz_vec3_t d0 = shz_vec3_init(0.0f, 0.0f, 0.0f), d1 = d0, ds = d0;
    for (int j = 0; j < u; j++) {
        objlight_lighting_t l;
        layer_lighting(cands[used[j]].rec, flags, &l);
        float w = total > 0.0f ? cands[used[j]].w / total : 1.0f / (float)u;
        for (int k = 0; k < 3; k++) {
            out->ambient[k] += l.ambient[k] * w;
            out->light0_color[k] += l.light0_color[k] * w;
            out->light1_color[k] += l.light1_color[k] * w;
            out->shadow_color[k] += l.shadow_color[k] * w;
        }
        for (int k = 0; k < 4; k++)
            out->reflection_tint[k] += l.reflection_tint[k] * w;
        d0 = shz_vec3_add(d0, shz_vec3_scale(shz_vec3_init(l.light0_dir[0], l.light0_dir[1], l.light0_dir[2]), w));
        d1 = shz_vec3_add(d1, shz_vec3_scale(shz_vec3_init(l.light1_dir[0], l.light1_dir[1], l.light1_dir[2]), w));
        ds = shz_vec3_add(ds, shz_vec3_scale(shz_vec3_init(l.shadow_dir[0], l.shadow_dir[1], l.shadow_dir[2]), w));
    }
    d0 = shz_vec3_normalize_safe(d0);
    d1 = shz_vec3_normalize_safe(d1);
    ds = shz_vec3_normalize_safe(ds);
    out->light0_dir[0] = d0.x; out->light0_dir[1] = d0.y; out->light0_dir[2] = d0.z;
    out->light1_dir[0] = d1.x; out->light1_dir[1] = d1.y; out->light1_dir[2] = d1.z;
    out->shadow_dir[0] = ds.x; out->shadow_dir[1] = ds.y; out->shadow_dir[2] = ds.z;
    return 1;
}

/* object_lights.c:2612-2731 */
void objlight_object(const objlight_grid_t *g, const float center[3], float radius, unsigned flags, objlight_lighting_t *out) {
    objlight_lighting_t sum, s;
    dce_memset(&sum, 0, sizeof(sum));
    shz_vec3_t d0 = shz_vec3_init(0.0f, 0.0f, 0.0f), d1 = d0, ds = d0;
    int count = 0;
    for (int i = 0; i < 5; i++) {
        float pt[3] = { center[0], center[1], center[2] };
        if (i) {
            if (!(radius > 0.0f))
                break;   /* the corners would repeat the centre */
            pt[0] += ((i - 1) & 1 ? OBJLIGHT_CORNER : -OBJLIGHT_CORNER) * radius;
            pt[1] += ((i - 1) & 2 ? OBJLIGHT_CORNER : -OBJLIGHT_CORNER) * radius;
        }
        if (!objlight_point(g, pt, flags, &s))
            continue;
        for (int k = 0; k < 3; k++) {
            sum.ambient[k] += s.ambient[k];
            sum.light0_color[k] += s.light0_color[k];
            sum.light1_color[k] += s.light1_color[k];
            sum.shadow_color[k] += s.shadow_color[k];
        }
        for (int k = 0; k < 4; k++)
            sum.reflection_tint[k] += s.reflection_tint[k];
        d0 = shz_vec3_add(d0, shz_vec3_init(s.light0_dir[0], s.light0_dir[1], s.light0_dir[2]));
        d1 = shz_vec3_add(d1, shz_vec3_init(s.light1_dir[0], s.light1_dir[1], s.light1_dir[2]));
        ds = shz_vec3_add(ds, shz_vec3_init(s.shadow_dir[0], s.shadow_dir[1], s.shadow_dir[2]));
        count++;
    }
    if (!count) {
        objlight_default(g, out);
        return;
    }
    if (count > 1) {   /* :2660-2691: mean, directions renormalized */
        float scale = 1.0f / (float)count;
        for (int k = 0; k < 3; k++) {
            sum.ambient[k] *= scale;
            sum.light0_color[k] *= scale;
            sum.light1_color[k] *= scale;
            sum.shadow_color[k] *= scale;
        }
        for (int k = 0; k < 4; k++)
            sum.reflection_tint[k] *= scale;
        d0 = shz_vec3_normalize_safe(shz_vec3_scale(d0, scale));
        d1 = shz_vec3_normalize_safe(shz_vec3_scale(d1, scale));
        ds = shz_vec3_normalize_safe(shz_vec3_scale(ds, scale));
    }
    sum.light0_dir[0] = d0.x; sum.light0_dir[1] = d0.y; sum.light0_dir[2] = d0.z;
    sum.light1_dir[0] = d1.x; sum.light1_dir[1] = d1.y; sum.light1_dir[2] = d1.z;
    sum.shadow_dir[0] = ds.x; sum.shadow_dir[1] = ds.y; sum.shadow_dir[2] = ds.z;
    *out = sum;
}

void objlight_reflection_tint(const objlight_grid_t *g, const float center[3], float radius, float out[4]) {
    objlight_lighting_t l;
    objlight_object(g, center, radius, 0, &l);
    dce_memcpy(out, l.reflection_tint, 4 * sizeof(float));
}

/* ---------------------------------------------------------------- temporal smoothing (render_objects.c:711-788, 983-1020) */
static void step_values(float *c, const float *d, int n, float delta) {
    for (int i = 0; i < n; i++)
        c[i] += shz_clampf(d[i] - c[i], -delta, delta);
}

static void step_dir(float c[3], const float d[3], float delta) {
    step_values(c, d, 3, delta);
    shz_vec3_t v = shz_vec3_normalize_safe(shz_vec3_init(c[0], c[1], c[2]));
    c[0] = v.x; c[1] = v.y; c[2] = v.z;
}

void objlight_state_update(objlight_state_t *s, const objlight_lighting_t *desired, unsigned steps) {
    if (!s->primed) {
        s->lighting = *desired;
        s->primed = 1;
        return;
    }
    float delta = OBJLIGHT_MAX_DELTA * (float)(steps ? steps : 1);
    objlight_lighting_t *l = &s->lighting;
    step_values(l->ambient, desired->ambient, 3, delta);
    step_values(l->reflection_tint, desired->reflection_tint, 4, delta);
    step_values(l->light0_color, desired->light0_color, 3, delta);
    step_dir(l->light0_dir, desired->light0_dir, delta);
    step_values(l->light1_color, desired->light1_color, 3, delta);
    step_dir(l->light1_dir, desired->light1_dir, delta);
    step_dir(l->shadow_dir, desired->shadow_dir, OBJLIGHT_SHADOW_DELTA * (float)(steps ? steps : 1));
    step_values(l->shadow_color, desired->shadow_color, 3, delta);
}

const objlight_lighting_t *objlight_track(objlight_state_t *s, const objlight_grid_t *g, const float center[3], float radius, unsigned flags, unsigned steps) {
    objlight_lighting_t desired;
    objlight_object(g, center, radius, flags, &desired);
    objlight_state_update(s, &desired, steps);
    return &s->lighting;
}
