/* Planar fog (OpenCE's BSP fog planes: the a10a smoke), the pure part shared by level.c draw_planar_fog and the host test (tests/planarfog_test.c).
 * File: bsp/<name>.dcf (tools/assets/export_planar_fog.py); the clusters' designators are in the .dcb (bsp_cluster.fog). No KOS, no PVR.
 *
 * CONFIRMED (OpenCE source, <OpenCE checkout>/source):
 *   render/render.c:468-475                    one planar fog per window, from the CAMERA cluster: structure_get_planar_fog(render.cluster_index)
 *   structures/structures.c:937-1104           cluster fog designator: NONE no fog; bit 15 a fog plane (its region); else a region alone, the
 *                                              'fully fogged' mode; region -> fog palette -> fog tag (colour, maximum density, opaque distance,
 *                                              opaque depth, flags); the plane never moves (animation distance x 0)
 *   scenario/scenario.c:632, math/real_math.h:1555-1560   s(P) = n . P - d; the fogged side is s < 0
 *   rasterizer_xbox.c:874-997 _rasterizer_window_set_fog   u = view depth / opaque distance, v = -s(P) / opaque depth, Pe = clamp(-s(camera) /
 *                                              opaque depth, 0, 1), Pmax = maximum density (<= 0 reads 1); fog screen only or no plane: Pmax 0;
 *                                              fully fogged: the camera forward plane at z far (clipped to the opaque distance, render.c:492-498),
 *                                              depth 1, so Pe = 1
 *   rasterizer_xbox_environment_fog.c:569-734  the world fog pass over every visible opaque surface: ZFUNC EQUAL, no Z write, ONE / INVSRCALPHA,
 *                                              p = Pmax ((1 - Pe) T1.a(u, v) + Pe T1.y(u)); the globals' 'planar fog density' bitmap (16 x 16 A8Y8)
 *                                              holds Y(u) = g(u), A(u, v) = g(u) g(v), g(t) = sin^2(pi t / 2) (decoded from the a10 bitmaps.pak);
 *                                              with the atmospheric fog a: dst' = (1 - a)(1 - p) S + p (1 - Ae a) Cp + ..., Ae = clamp(s(camera) /
 *                                              atmospheric end, 0, 1) or 1 when the fog is 'atmosphere dominant'
 * DREAMCAST ADAPTATIONS (the PVR has no second texture lookup per pass):
 *   - p and the colour per vertex (OpenCE per pixel through the density bitmap); the PVR table fog already drew a on the base pass, so the
 *     overlay is Cp (1 - Ae a) at alpha p with SRCALPHA / INVSRCALPHA, which gives the same dst' (fog off on the overlay).
 *   - models: per vertex too (OpenCE's model shader evaluates its polynomial per vertex as well). */
#ifndef PLANARFOG_H
#define PLANARFOG_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define PLANARFOG_VERSION 1
#define PLANARFOG_HEADER_BYTES 32
#define PLANARFOG_PLANE_BYTES 20
#define PLANARFOG_FOG_BYTES 32
#define PLANARFOG_NONE 0xFFFFFFFFu
#define PLANARFOG_F_FOG_SCREEN_ONLY 4u
#define PLANARFOG_F_ATMOSPHERE_DOMINANT 2u
enum { PLANARFOG_OFF, PLANARFOG_PLANE, PLANARFOG_FULL };

typedef struct { float n[3], d; uint32_t region; } planarfog_plane_t;
typedef struct { float colour[3], max_density, opaque_distance, opaque_depth; uint32_t flags, pad; } planarfog_fog_t;
/* ALIGNMENT (the hard rule, SH-4 address error on an unaligned 4 byte access; the RT audit 2026-11-18): planarfog_parse hands out typed pointers into the file's buffer. They are 4 byte aligned because the
 * buffer is (checked at run time: data & 3) and every offset into it is a multiple of 4 (the header, the plane and fog rows and the 4 byte region words: pinned here); the structs have 4 byte members only. */
_Static_assert(PLANARFOG_HEADER_BYTES % 4 == 0 && PLANARFOG_PLANE_BYTES % 4 == 0 && PLANARFOG_FOG_BYTES % 4 == 0, "every DCPF offset is a multiple of 4");
_Static_assert(sizeof(planarfog_plane_t) == PLANARFOG_PLANE_BYTES && sizeof(planarfog_fog_t) == PLANARFOG_FOG_BYTES && _Alignof(planarfog_plane_t) == 4 && _Alignof(planarfog_fog_t) == 4, "the rows are 4 byte aligned structs");
typedef struct {
    const planarfog_plane_t *planes;
    const uint32_t *region_fog;   /* per region: the fog index, PLANARFOG_NONE none */
    const planarfog_fog_t *fogs;
    uint32_t plane_count, region_count, fog_count;
} planarfog_set_t;

/* This window's fog (_rasterizer_window_set_fog's constants). */
typedef struct {
    int mode;                    /* PLANARFOG_OFF / _PLANE / _FULL */
    float n[3], d;               /* the plane (mode PLANE) */
    float colour[3];
    float pmax, inv_distance, inv_depth, pe;
    float ae, a_start, a_inv_range, a_max;   /* the atmospheric fog's fraction a at a view depth, and Ae */
    float nv[3], dv;             /* the plane in this frame's view space (planarfog_view): s = nv . Pv - dv */
} planarfog_frame_t;

/* Map a DCPF file in memory (4-byte aligned; the set points into it). 0 on success; damage returns a negative code and leaves *s empty. */
static inline int planarfog_parse(planarfog_set_t *s, const uint8_t *data, size_t size) {
    dce_memset(s, 0, sizeof(*s));
    if (!data || size < PLANARFOG_HEADER_BYTES || memcmp(data, "DCPF", 4) || ((uintptr_t)data & 3u)) return -1;
    uint32_t h[4];
    dce_memcpy(h, data + 4, sizeof(h));
    if (h[0] != PLANARFOG_VERSION) return -2;
    const uint64_t need = PLANARFOG_HEADER_BYTES + (uint64_t)h[1] * PLANARFOG_PLANE_BYTES + (uint64_t)h[2] * 4u + (uint64_t)h[3] * PLANARFOG_FOG_BYTES;
    if (need > size || h[1] > 4096 || h[2] > 4096 || h[3] > 4096) return -3;
    const planarfog_plane_t *planes = (const planarfog_plane_t *)(data + PLANARFOG_HEADER_BYTES);
    const uint32_t *regions = (const uint32_t *)(data + PLANARFOG_HEADER_BYTES + h[1] * PLANARFOG_PLANE_BYTES);
    const planarfog_fog_t *fogs = (const planarfog_fog_t *)((const uint8_t *)regions + h[2] * 4u);
    for (uint32_t i = 0; i < h[1]; i++)
        if (planes[i].region >= h[2]) return -4;
    for (uint32_t i = 0; i < h[2]; i++)
        if (regions[i] != PLANARFOG_NONE && regions[i] >= h[3]) return -5;
    s->planes = planes; s->region_fog = regions; s->fogs = fogs;
    s->plane_count = h[1]; s->region_count = h[2]; s->fog_count = h[3];
    return 0;
}

/* structure_get_planar_fog + _rasterizer_window_set_fog for the camera cluster's designator (bsp_cluster.fog). a_*: this frame's atmospheric
 * fog (start, opaque distance, maximum density; a_end <= a_start: none). 1 when a fog is on this frame. */
static inline int planarfog_select(const planarfog_set_t *s, int designator, const float cam[3], float a_start, float a_end, float a_max,
                                   planarfog_frame_t *f) {
    dce_memset(f, 0, sizeof(*f));
    if (designator == -1 || !s->fog_count) return 0;
    const unsigned raw = (unsigned)designator & 0xFFFFu;
    uint32_t region;
    const planarfog_plane_t *plane = NULL;
    if (raw & 0x8000u) {
        const unsigned i = raw & 0x7FFFu;
        if (i >= s->plane_count) return 0;
        plane = &s->planes[i];
        region = plane->region;
    } else region = raw;
    if (region >= s->region_count || s->region_fog[region] == PLANARFOG_NONE) return 0;
    const planarfog_fog_t *fog = &s->fogs[s->region_fog[region]];
    if ((fog->flags & PLANARFOG_F_FOG_SCREEN_ONLY) || !(fog->opaque_distance > 0.0f)) return 0;
    f->pmax = fog->max_density > 0.0f ? fog->max_density : 1.0f;
    f->inv_distance = 1.0f / fog->opaque_distance;
    dce_memcpy(f->colour, fog->colour, sizeof(f->colour));
    float s_cam = 0.0f;
    if (plane) {
        if (!(fog->opaque_depth > 0.0f)) return 0;
        f->mode = PLANARFOG_PLANE;
        dce_memcpy(f->n, plane->n, sizeof(f->n));
        f->d = plane->d;
        f->inv_depth = 1.0f / fog->opaque_depth;
        s_cam = shz_vec3_dot(shz_vec3_init(cam[0], cam[1], cam[2]), shz_vec3_init(plane->n[0], plane->n[1], plane->n[2])) - plane->d;
        f->pe = shz_saturatef(-s_cam * f->inv_depth);
    } else {
        f->mode = PLANARFOG_FULL;
        f->pe = 1.0f;
        s_cam = -fog->opaque_distance;   /* the camera forward plane at z far: the camera is that far into it */
    }
    if (a_end > a_start && a_max > 0.0f) {
        f->a_start = a_start;
        f->a_inv_range = 1.0f / (a_end - a_start);
        f->a_max = a_max;
        f->ae = (fog->flags & PLANARFOG_F_ATMOSPHERE_DOMINANT) ? 1.0f : shz_saturatef(s_cam / a_end);
    }
    return 1;
}

/* The density bitmap's curve: g(t) = sin^2(pi t / 2) on [0, 1]. */
static inline float planarfog_g(float t) {
    const float s = shz_sinf(shz_saturatef(t) * 1.5707963f);
    return s * s;
}

/* p at a world point P with view depth z (F . (P - C)). */
static inline float planarfog_density(const planarfog_frame_t *f, float x, float y, float z, float view_depth) {
    const float gu = planarfog_g(view_depth * f->inv_distance);
    if (f->mode != PLANARFOG_PLANE) return f->pmax * gu;
    const float s = shz_vec3_dot(shz_vec3_init(x, y, z), shz_vec3_init(f->n[0], f->n[1], f->n[2])) - f->d;
    const float gv = planarfog_g(-s * f->inv_depth);
    return f->pmax * ((1.0f - f->pe) * gu * gv + f->pe * gu);
}

/* The plane in the view space of a column major 3x4 world -> view matrix m (its 3x3 the rows right, up, forward; m[9..11] the translation):
 * Pv = R (P - eye), so n . P - d = (R n) . Pv - (d + (R n) . m[9..11]). The model pass works in view space (its node matrices). */
static inline void planarfog_view(planarfog_frame_t *f, const float m[12]) {
    const shz_vec3_t n = shz_vec3_init(f->n[0], f->n[1], f->n[2]);
    f->nv[0] = shz_vec3_dot(n, shz_vec3_init(m[0], m[3], m[6]));
    f->nv[1] = shz_vec3_dot(n, shz_vec3_init(m[1], m[4], m[7]));
    f->nv[2] = shz_vec3_dot(n, shz_vec3_init(m[2], m[5], m[8]));
    f->dv = f->d + shz_vec3_dot(shz_vec3_init(f->nv[0], f->nv[1], f->nv[2]), shz_vec3_init(m[9], m[10], m[11]));
}

/* p at a view space point (its z is the view depth): the models' fog (OpenCE's model shader evaluates it per vertex too). */
static inline float planarfog_density_view(const planarfog_frame_t *f, float x, float y, float z) {
    const float gu = planarfog_g(z * f->inv_distance);
    if (f->mode != PLANARFOG_PLANE) return f->pmax * gu;
    const float s = shz_vec3_dot(shz_vec3_init(x, y, z), shz_vec3_init(f->nv[0], f->nv[1], f->nv[2])) - f->dv;
    const float gv = planarfog_g(-s * f->inv_depth);
    return f->pmax * ((1.0f - f->pe) * gu * gv + f->pe * gu);
}

/* The overlay colour at view depth z: Cp (1 - Ae a(z)), a the atmospheric fraction (its linear ramp). */
static inline void planarfog_colour(const planarfog_frame_t *f, float view_depth, float rgb[3]) {
    const float a = f->a_max * shz_saturatef((view_depth - f->a_start) * f->a_inv_range);
    const float k = 1.0f - f->ae * a;
    rgb[0] = f->colour[0] * k;
    rgb[1] = f->colour[1] * k;
    rgb[2] = f->colour[2] * k;
}

#endif
