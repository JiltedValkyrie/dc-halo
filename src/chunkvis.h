/* Baked chunk visibility (Halo: DCE DEPARTURE, PERF_PLAN / PERF_NOTES 2026-10-30 "a50 outdoors visibility"): for an outdoor BSP, a sidecar bsp/<name>.vis holds, per cell of
 * walkable space, which render chunks can be seen from anywhere sampled inside the cell. OpenCE has no such table (it draws every chunk its cluster flood reaches); the port drops
 * the chunks the terrain and buildings hide, which the flood cannot (docs: ~30 % of the portal-visible chunks of a50_exterior). Conservative (sampled, measured in PERF_NOTES 2026-10-30; a sliver between samples can pop):
 *   - a chunk is hidden only when no ray from any eye sample of the cell (a 3x3 grid in plan x 6 heights above each floor) reaches any surface sample of the chunk past the opaque
 *     triangles (export_chunk_vis.py); a cell with too few open eye samples, a steep cell, or a camera outside every cell has NO data and draws everything;
 *   - a missing / damaged file, cinema_mode, a vehicle or flying camera (above the band), or the VERBOSE toggle: no cull.
 * Portable C (no KOS), host tested by tests/chunkvis_test.c (tests/test_chunkvis.py).
 * File (little endian): 40 B header {"DCVS", version u32 1, chunk_count u32, cell f32, origin_x f32, origin_y f32, nx u32, ny u32, cell_count u32}, then (nx*ny + 1) u32 column offsets
 * (cells of column iy*nx+ix are [off[k], off[k+1])), cell_count x {z_lo f32, z_hi f32} sorted by z within a column and disjoint, then cell_count x ceil(chunk_count/32) u32 bit sets
 * (bit i set = chunk i is drawn). */
#ifndef CHUNKVIS_H
#define CHUNKVIS_H

#include <stddef.h>
#include <stdint.h>

#define CHUNKVIS_VERSION 1
#define CHUNKVIS_HEADER_BYTES 40
#define CHUNKVIS_MAX_CELLS 20000
#define CHUNKVIS_MAX_COLUMNS 40000

typedef struct {
    uint8_t *owned;
    uint32_t chunk_count, nx, ny, cell_count, words;
    float cell, ox, oy;
    const uint32_t *column;     /* nx*ny + 1 offsets */
    const float *band;          /* cell_count x {z_lo, z_hi} */
    const uint32_t *bits;       /* cell_count x words */
} chunkvis_t;

/* 0 on success; a negative code (and *v empty) for damage. The set points into data, which dynamic_load keeps (chunkvis_load owns its buffer). chunks: the BSP's chunk count, must match. */
int chunkvis_parse(chunkvis_t *v, const uint8_t *data, size_t size, uint32_t chunks);
int chunkvis_load(chunkvis_t *v, const char *path, uint32_t chunks);
void chunkvis_free(chunkvis_t *v);
/* The bit set of the cell holding the eye position, NULL when no cell does (no data: draw everything). */
const uint32_t *chunkvis_cell(const chunkvis_t *v, const float eye[3]);
static inline int chunkvis_drawn(const uint32_t *cell, uint32_t chunk) { return (cell[chunk >> 5] >> (chunk & 31)) & 1u; }

#endif
