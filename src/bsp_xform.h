/* BSP chunk vertex transform, the SH4 work reduction half of draw_chunk (docs/PERF_NOTES.md "BSP transform"). Portable (SH4ZAM has a
 * host backend), so tests/bsp_xform_test.c runs the very code level.c runs and compares it with the loop it replaced.
 *
 * Dreamcast reason: the SH4 does every vertex's work (no vertex shader), and the old loop spent most of its cycles outside the ftrv:
 * spills (the colour constants shared 12 FP registers with the outcode constants), the xf / xf_out / xf_argb globals reloaded after every
 * store, seven view-plane compares for vertices a box test proves are inside, and float colour conversions for a baked colour that is
 * submitted as its own bytes.  Every function here produces the same xf / xf_out / xf_argb bytes as the loop it replaces. */
#ifndef BSP_XFORM_H
#define BSP_XFORM_H
#include <stdint.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "flashlight.h"

typedef struct { float x, y, z, u, v, lu, lv; uint32_t argb; } bsp_vertex;

#define XF_STRIDE 8                /* transformed vertex: x y z u v r g b */
#define XF_CLIP_STRIDE 9           /* the clipper's record: + the vertex alpha 0..255 on water and surf (clip_emit_alpha) */
#define GUARD 2.0f
#define OUT_PLANES 63   /* the six view planes; a triangle with one of them shared by all three corners is not drawn */
#define OUT_NEAR 1
#define OUT_GUARD 64    /* past the guard band: the triangle needs clip_emit */

/* Cohen-Sutherland outcode of a view-space vertex against the six planes of the view (near, far, left, right, bottom, top) and the guard band. */
static inline __attribute__((always_inline)) uint8_t outcode_k(float x, float y, float z, float kx, float ky, float gkx, float gky, float nz, float fz) {
    return (uint8_t)((z < nz) | ((z > fz) << 1) | ((x < -kx * z) << 2) | ((x > kx * z) << 3) | ((y < -ky * z) << 4) | ((y > ky * z) << 5) |
                     ((shz_fabsf(x) > gkx * z || shz_fabsf(y) > gky * z) << 6));
}

/* The four side planes alone: for a chunk whose box is inside near, far and the guard band, bits 0, 1 and 6 are zero for every vertex. */
static inline __attribute__((always_inline)) uint8_t outcode_sides(float x, float y, float z, float kx, float ky) {
    return (uint8_t)(((x < -kx * z) << 2) | ((x > kx * z) << 3) | ((y < -ky * z) << 4) | ((y > ky * z) << 5));
}

/* ---- chunk box against the view planes ------------------------------------------------------------------------------------------------
 * Each outcode bit is "outside plane j": f_j(p) < 0 with f_j linear in the world point. Over a box f_j is smallest at
 * f_j(centre) - sum |a_k| half_k, so when that is at least a margin no vertex of the box can have the bit. The margin absorbs the float
 * error of the real transform (about 1e-4 wu at a10's coordinates) and of the box itself: a box that is not clearly inside takes the loop with
 * the full outcode, so a wrong answer can only be a missed saving, never a changed outcode. */
#define XFP_MARGIN 0.05f
enum { XFP_NEAR, XFP_FAR, XFP_L, XFP_R, XFP_B, XFP_T, XFP_GL, XFP_GR, XFP_GB, XFP_GT, XFP_COUNT };
typedef struct {
    float key[16];                 /* the inputs the planes were made from (bit patterns compared) */
    float a[XFP_COUNT][8];         /* a0 a1 a2 at |a0| |a1| |a2| pad */
    int valid;
} xf_planes_t;

/* SHZ_SH4_DOT_FIPR must stay OFF (shz_scalar_sh4.inl.h): only then are shz_dot6f / shz_dot8f / shz_vec3_dot here (xfp_plane, xfp_clear) the plain fmac sums; with FIPR on, these dots go back on the held list. */
static inline void xfp_plane(float *p, const float *e, float c0, float c1, float c2, float off) {
    const float a0 = shz_dot6f(c0, c1, c2, e[0], e[1], e[2]);
    const float a1 = shz_dot6f(c0, c1, c2, e[3], e[4], e[5]);
    const float a2 = shz_dot6f(c0, c1, c2, e[6], e[7], e[8]);
    p[0] = a0; p[1] = a1; p[2] = a2;
    p[3] = shz_dot6f(c0, c1, c2, e[9], e[10], e[11]) - off;
    p[4] = shz_fabsf(a0); p[5] = shz_fabsf(a1); p[6] = shz_fabsf(a2); p[7] = 0.0f;
}

/* e: the view matrix, column major 3x4 (view_mat.elem). */
static inline void xf_planes_get(xf_planes_t *pl, const float *e, float kx, float ky, float gkx, float gky, float nz, float fz) {
    float key[16];
    for (int i = 0; i < 12; i++) key[i] = e[i];
    key[12] = kx; key[13] = ky; key[14] = nz; key[15] = fz;
    if (pl->valid) {
        const uint32_t *a = (const uint32_t *)key, *b = (const uint32_t *)pl->key;
        int same = 1;
        for (int i = 0; i < 16; i++) same &= a[i] == b[i];
        if (same && gkx == GUARD * kx && gky == GUARD * ky) return;
    }
    for (int i = 0; i < 16; i++) pl->key[i] = key[i];
    xfp_plane(pl->a[XFP_NEAR], e, 0, 0, 1, nz);        /* z - nz        < 0: bit 0 */
    xfp_plane(pl->a[XFP_FAR], e, 0, 0, -1, -fz);       /* fz - z        < 0: bit 1 */
    xfp_plane(pl->a[XFP_L], e, 1, 0, kx, 0);           /* x + kx z      < 0: bit 2 */
    xfp_plane(pl->a[XFP_R], e, -1, 0, kx, 0);          /* kx z - x      < 0: bit 3 */
    xfp_plane(pl->a[XFP_B], e, 0, 1, ky, 0);           /* y + ky z      < 0: bit 4 */
    xfp_plane(pl->a[XFP_T], e, 0, -1, ky, 0);          /* ky z - y      < 0: bit 5 */
    xfp_plane(pl->a[XFP_GL], e, 1, 0, gkx, 0);         /* |x| > gkx z   : x + gkx z < 0 ... */
    xfp_plane(pl->a[XFP_GR], e, -1, 0, gkx, 0);
    xfp_plane(pl->a[XFP_GB], e, 0, 1, gky, 0);
    xfp_plane(pl->a[XFP_GT], e, 0, -1, gky, 0);
    pl->valid = 1;
}

static inline int xfp_clear(const float *p, const float *c, const float *h) {   /* every point of the box is at least XFP_MARGIN inside the plane */
    return shz_dot8f(p[0], p[1], p[2], p[3], c[0], c[1], c[2], 1.0f) - shz_vec3_dot(shz_vec3_init(p[4], p[5], p[6]), shz_vec3_init(h[0], h[1], h[2])) >= XFP_MARGIN;
}

/* 0: no vertex of the box has any outcode bit; 1: only the four side bits are possible; 2: any bit is possible. */
static inline int xf_classify(const xf_planes_t *pl, const float lo[3], const float hi[3]) {
    const float c[3] = { (lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f };
    const float h[3] = { (hi[0] - lo[0]) * 0.5f + 0.01f, (hi[1] - lo[1]) * 0.5f + 0.01f, (hi[2] - lo[2]) * 0.5f + 0.01f };
    if (!(pl->key[14] > 0.0f)) return 2;   /* the guard band argument below needs a positive near plane */
    if (!xfp_clear(pl->a[XFP_NEAR], c, h) || !xfp_clear(pl->a[XFP_FAR], c, h)) return 2;
    if (xfp_clear(pl->a[XFP_L], c, h) && xfp_clear(pl->a[XFP_R], c, h) && xfp_clear(pl->a[XFP_B], c, h) && xfp_clear(pl->a[XFP_T], c, h))
        return 0;   /* inside the view planes, so inside the wider guard band (z >= near > 0) */
    if (xfp_clear(pl->a[XFP_GL], c, h) && xfp_clear(pl->a[XFP_GR], c, h) && xfp_clear(pl->a[XFP_GB], c, h) && xfp_clear(pl->a[XFP_GT], c, h))
        return 1;
    return 2;
}

/* ---- positions -----------------------------------------------------------------------------------------------------------------------
 * xf[i] = x y z u v of vertex i (r g b are left to the colour pass), xf_out[i] = outcode. Returns the OR of the outcodes (the colour pass and
 * the caller learn from it whether any triangle of the chunk can reach clip_emit). cls from xf_classify. The matrix is already in XMTRX. */
typedef uint32_t __attribute__((may_alias)) xf_u32;
static inline __attribute__((always_inline)) uint32_t xfp_loop(float *__restrict o, uint8_t *__restrict oc, const bsp_vertex *__restrict s, uint32_t n,
                                                               const int cls, float kx, float ky, float gkx, float gky, float nz, float fz) {
    /* SH4 float loads and stores have no displacement form (only @(R0,Rn), @Rn+ and @-Rn), so the vertex is read with post increments, xyz is
     * stored with pre decrements, and u v (integers, which do have displacements) are copied through integer registers. */
    uint32_t any = 0;
    const float *sp = (const float *)s;
    for (uint32_t i = 0; i < n; i++, o += XF_STRIDE) {
        SHZ_PREFETCH(sp + 16);
        shz_dcache_alloc_line(o);   /* the colour pass (or the lazy skip) leaves 5..7 alone: the line is allocated, not fetched */
        const float x = *sp++, y = *sp++, z = *sp++;
        const xf_u32 *su = (const xf_u32 *)sp;
        const uint32_t u = su[0], v = su[1];
        sp += 5;
        const shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(x, y, z));
        xf_u32 *ou = (xf_u32 *)o;
        ou[3] = u; ou[4] = v;
        float *q = o + 3;
        *--q = p.z; *--q = p.y; *--q = p.x;
        uint32_t code = 0;
        if (cls == 2) code = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz);
        else if (cls == 1) code = outcode_sides(p.x, p.y, p.z, kx, ky);
        oc[i] = (uint8_t)code;
        any |= code;
    }
    return any;
}

/* ---- colours -------------------------------------------------------------------------------------------------------------------------
 * Baked colour at brightness 1, no flashlight sample or beam: the submitted colour is the baked bytes, unless the ambient floor lifts them
 * (the brightest channel under 26: FLASHLIGHT_FLOOR 0.1 x 255). The floats r g b are not written (the caller proved no clip_emit reads them). */
static inline __attribute__((always_inline)) uint32_t pack_rgb(uint32_t alpha, float r, float g, float b) {
    r = r > 1 ? 1 : r; g = g > 1 ? 1 : g; b = b > 1 ? 1 : b;
    return alpha | ((uint32_t)(r * 255.0f) << 16) | ((uint32_t)(g * 255.0f) << 8) | (uint32_t)(b * 255.0f);
}

/* 1 when all three channels are 25 or less (the old test: max < 26), by one add per lane: a lane at 26 or more carries into its flag bit. */
static inline __attribute__((always_inline)) int xf_dark(uint32_t argb) {
    const uint32_t rb = argb & 0x00ff00ffu, g = (argb >> 8) & 0xffu;
    return !(((rb + 0x00e600e6u) | (g + 0xe6u)) & 0x01000100u);
}

static inline __attribute__((always_inline)) uint32_t xf_dark_argb(uint32_t alpha, uint32_t bytes, float bk) {
    float r = ((bytes >> 16) & 255) * bk, g = ((bytes >> 8) & 255) * bk, b = (bytes & 255) * bk;
    flashlight_floor(&r, &g, &b);
    return pack_rgb(alpha, r, g, b);
}

static inline void xf_argb_exact(const bsp_vertex *__restrict s, uint32_t *__restrict out, uint32_t n, uint32_t alpha, int floor_on, float bk) {
    if (!floor_on) {
        for (uint32_t i = 0; i < n; i++)
            out[i] = alpha | (s[i].argb & 0x00ffffffu);
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t bytes = s[i].argb;
        out[i] = xf_dark(bytes) ? xf_dark_argb(alpha, bytes, bk) : alpha | (bytes & 0x00ffffffu);
    }
}

#endif
