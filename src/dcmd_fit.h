/* DCMD bounds for the sky loaders (level.c load_sky_mesh, gsky_load): every table the loaders walk must lie inside the blob, and each part's
 * vertex and index ranges inside their tables. A blob that fails is refused (counted in sky_dcmd_refused, one serial row), never read past its end.
 * Layout (convert_models.py): @4 u16 h[8] (h[2] regions 40 B, h[3] permutations 48 B, h[4] shaders 16 B, h[5] geometries 8 B, h[6] parts 40 B),
 * @20 vertex count (24 B each), @24 index count (u16 each), @36 u32 off[9] (off[1] regions, off[2] permutations, off[4] shaders, off[5] geometries,
 * off[6] parts, off[7] vertices, off[8] indices). 64 bit sums: no u32 wrap. */
#ifndef DCMD_FIT_H
#define DCMD_FIT_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define DCMD_FIT_HEADER 72u

static inline int dcmd_table_fits(uint32_t off, uint64_t count, uint32_t stride, uint32_t size) {
    return (uint64_t)off + count * stride <= size;
}

/* 1: the header and the seven tables fit the blob's size. */
static inline int dcmd_tables_fit(const uint8_t *d, uint32_t size) {
    if (size < DCMD_FIT_HEADER || memcmp(d, "DCMD", 4)) return 0;
    uint16_t h[8];
    uint32_t vcount, icount, off[9];
    dce_memcpy(h, d + 4, 16); dce_memcpy(&vcount, d + 20, 4); dce_memcpy(&icount, d + 24, 4); dce_memcpy(off, d + 36, 36);
    for (int i = 1; i < 9; i++) if (i != 3 && (off[i] & 3u)) return 0;   /* the loaders read the vertex floats and the u16 indices through typed pointers: a table off a 4 byte boundary (a garbage blob; all 1488 built blobs are aligned) is an address error on the SH-4 */
    return dcmd_table_fits(off[1], h[2], 40, size) && dcmd_table_fits(off[2], h[3], 48, size) && dcmd_table_fits(off[4], h[4], 16, size) &&
           dcmd_table_fits(off[5], h[5], 8, size) && dcmd_table_fits(off[6], h[6], 40, size) && dcmd_table_fits(off[7], vcount, 24, size) &&
           dcmd_table_fits(off[8], icount, 2, size);
}

/* 1: a part's vertices (p[0] first, p[1] count) and indices (p[2] first, p[3] count) lie inside the tables (vcount, icount). */
static inline int dcmd_part_fits(const uint32_t p[4], uint32_t vcount, uint32_t icount) {
    return (uint64_t)p[0] + p[1] <= vcount && (uint64_t)p[2] + p[3] <= icount;
}

#endif
