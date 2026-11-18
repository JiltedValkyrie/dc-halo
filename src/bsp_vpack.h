/* F-BSP-VPACK (#138, her go 2026-11-08): a packed render BSP (DCBS version 8, tools/assets/pack_bsp.py) keeps 20 B a vertex instead of 32 B, and
 * level.c unpacks one chunk at a time into the float bsp_vertex its draw loops read (bsp_chunk_src). DEPARTURE (RAM): OpenCE keeps float rasterizer
 * vertices; the a50 interiors were under the 2 MB gate (muster 3,580,920 B -> 2,453,616 B). Collision is its own file, untouched.
 * Decode = pack_bsp.unpack, bit for bit (tests/test_bsp_vpack.py): every product below is exact in float but the normal's, which rounds once on
 * both sides, so -ffp-contract cannot change a bit. A position shared by two chunks decodes to the same bits in both: one lattice, as every
 * origin is a multiple of 256 units of 1/1024 wu and a wide chunk's step 2^sx (sx <= 2, 1/256 wu) divides it. */
#ifndef BSP_VPACK_H
#define BSP_VPACK_H
#include <stdint.h>
#include <stddef.h>
#include <sh4zam/shz_sh4zam.h>
#include "bsp_xform.h"
#include "../third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_vertex.h"   /* shz_dce_vertex20_unpack. By path from src/, not -I: the host tests and tools that include this header build it with their own flags */

#define BSP_VPACK_VERSION 8u
#define BSP_VPACK_BYTES 20u
typedef struct { uint16_t q[5]; int16_t n[2]; uint16_t pad; uint32_t argb; } bsp_vpack_t;   /* x y z u v on the chunk's grid, oct normal snorm16 */
typedef struct { float u0, v0; uint8_t eu, ev, sx, pad; uint32_t pad2; } bsp_cpack_t;          /* per chunk: uv base, uv step 2^-eu / 2^-ev, xyz step 2^sx / 1024 */
_Static_assert(sizeof(bsp_vpack_t) == BSP_VPACK_BYTES, "pack_bsp.VQ");
_Static_assert(sizeof(bsp_cpack_t) == 16, "pack_bsp.CHUNK_ROW");

static inline float bsp_vpack_pow2(int e) {   /* 2^e, -126 <= e <= 127, as its float bits (exact) */
    union { uint32_t u; float f; } b = { (uint32_t)(127 + e) << 23 };
    return b.f;
}

/* The chunk's grid origin from its box (pack_bsp._org): floor(lo * 1024) less one 256 cell, rounded down to 256. */
static inline int32_t bsp_vpack_org(float lo) { return ((int32_t)shz_floorf(lo * 1024.0f) - 256) & ~255; }

#ifndef BSP_UNPACK_DCE
#define BSP_UNPACK_DCE 1   /* 1: bsp_unpack runs SH4ZAM-DCE's shz_dce_vertex20_unpack; 0: the plain loop below (the rollback; the host byte compare runs either) */
#endif
/* The same bytes as the routine's types: a packed record is shz_dce_vertex20_t (five 16 bit grid values, two normal components, the unused pad, the colour), an unpacked one shz_dce_vertex32_t (x y z u v, two normal
 * components, the colour). A compile error here, not a wrong picture. */
_Static_assert(sizeof(bsp_vpack_t) == sizeof(shz_dce_vertex20_t) && sizeof(bsp_vertex) == sizeof(shz_dce_vertex32_t), "bsp_vpack.h: the DCE vertex records are 20 and 32 B");
_Static_assert(offsetof(bsp_vpack_t, argb) == offsetof(shz_dce_vertex20_t, f.argb) && offsetof(bsp_vpack_t, n) == offsetof(shz_dce_vertex20_t, f.n) && offsetof(bsp_vpack_t, q) == offsetof(shz_dce_vertex20_t, f.q), "bsp_vpack.h: the DCE packed record layout");
_Static_assert(offsetof(bsp_vertex, lu) == offsetof(shz_dce_vertex32_t, nu) && offsetof(bsp_vertex, lv) == offsetof(shz_dce_vertex32_t, nv) && offsetof(bsp_vertex, argb) == offsetof(shz_dce_vertex32_t, argb) && offsetof(bsp_vertex, u) == offsetof(shz_dce_vertex32_t, u), "bsp_vpack.h: the DCE float record layout");
/* No SH4ZAM routine dequantises 16-bit integers: SH4ZAM-DCE's (lord-sh4zam, bit-identical to the loop below; MOVCA on a 32 aligned output, pair stores on 8, the plain form on 4; the input must be on a multiple of 4: level.c checks the
 * file's vertex section at load), else a hand loop (int -> float, one multiply or fmac each). */
static inline void bsp_unpack(bsp_vertex *__restrict o, const bsp_vpack_t *__restrict s, uint32_t n, const bsp_cpack_t *r, const float lo[3]) {
    const int32_t ox = bsp_vpack_org(lo[0]), oy = bsp_vpack_org(lo[1]), oz = bsp_vpack_org(lo[2]);
    const int sx = r->sx;
#if BSP_UNPACK_DCE
    const shz_dce_vertex20_grid_t grid = { { ox, oy, oz }, (uint32_t)sx, 1.0f / 1024.0f, bsp_vpack_pow2(-(int)r->eu), r->u0, bsp_vpack_pow2(-(int)r->ev), r->v0, 1.0f / 32767.0f };
    shz_dce_vertex20_unpack((shz_dce_vertex32_t *)o, (const shz_dce_vertex20_t *)s, n, &grid);
#else
    const int alloc = !((uintptr_t)o & 31u);   /* the 32 B stride keeps it: movca on a line not wholly written (a stack temp) would garble its neighbours */
    const float g = 1.0f / 1024.0f, su = bsp_vpack_pow2(-(int)r->eu), sv = bsp_vpack_pow2(-(int)r->ev), u0 = r->u0, v0 = r->v0, k = 1.0f / 32767.0f;
    for (uint32_t i = 0; i < n; i++, s++, o++) {
        if (i + 3 < n) SHZ_PREFETCH(s + 3);   /* never past the chunk (the last chunk ends the section) */
        if (alloc) shz_dcache_alloc_line(o);   /* the whole 32 B line is written: allocated, not fetched */
        o->x = (float)(ox + ((int32_t)s->q[0] << sx)) * g;
        o->y = (float)(oy + ((int32_t)s->q[1] << sx)) * g;
        o->z = (float)(oz + ((int32_t)s->q[2] << sx)) * g;
        o->u = shz_fmaf((float)s->q[3], su, u0);
        o->v = shz_fmaf((float)s->q[4], sv, v0);
        o->lu = (float)s->n[0] * k;
        o->lv = (float)s->n[1] * k;
        o->argb = s->argb;
    }
#endif
}
#endif
