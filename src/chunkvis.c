#include "chunkvis.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "finite_f32.h"

#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio */

void chunkvis_free(chunkvis_t *v) {
    free(v->owned);
    dce_memset(v, 0, sizeof(*v));
}

int chunkvis_parse(chunkvis_t *v, const uint8_t *d, size_t size, uint32_t chunks) {
    dce_memset(v, 0, sizeof(*v));
    if (!d || size < CHUNKVIS_HEADER_BYTES || memcmp(d, "DCVS", 4)) return -1;
    uint32_t version, nchunks, nx, ny, cells;
    float cell, ox, oy;
    dce_memcpy(&version, d + 4, 4);
    dce_memcpy(&nchunks, d + 8, 4);
    dce_memcpy(&cell, d + 12, 4);
    dce_memcpy(&ox, d + 16, 4);
    dce_memcpy(&oy, d + 20, 4);
    dce_memcpy(&nx, d + 24, 4);
    dce_memcpy(&ny, d + 28, 4);
    dce_memcpy(&cells, d + 32, 4);
    if (version != CHUNKVIS_VERSION) return -2;
    if (nchunks != chunks || nchunks == 0) return -3;   /* built for another BSP build: no data */
    if (!finite_f32(cell) || !finite_f32(ox) || !finite_f32(oy) || cell < 0.5f || nx == 0 || ny == 0 || (uint64_t)nx * ny > CHUNKVIS_MAX_COLUMNS || cells > CHUNKVIS_MAX_CELLS) return -4;
    const uint32_t words = (nchunks + 31) / 32;
    const size_t cols = (size_t)nx * ny + 1;
    const size_t need = CHUNKVIS_HEADER_BYTES + cols * 4 + (size_t)cells * 8 + (size_t)cells * words * 4;
    if (need != size) return -5;
    const uint8_t *p = d + CHUNKVIS_HEADER_BYTES;
    if ((uintptr_t)p % 4) return -6;
    v->column = (const uint32_t *)(const void *)p;
    p += cols * 4;
    v->band = (const float *)(const void *)p;
    p += (size_t)cells * 8;
    v->bits = (const uint32_t *)(const void *)p;
    /* every column offset in range and non-decreasing, every band finite with z_lo < z_hi and disjoint ascending inside its column */
    if (v->column[0] != 0 || v->column[cols - 1] != cells) { dce_memset(v, 0,
        sizeof(*v)); return -7; }
    for (size_t k = 0; k + 1 < cols; k++) {
        if (v->column[k + 1] < v->column[k] || v->column[k + 1] > cells) { dce_memset(v, 0, sizeof(*v)); return -7; }
        for (uint32_t c = v->column[k]; c < v->column[k + 1]; c++) {
            const float lo = v->band[2 * c], hi = v->band[2 * c + 1];
            if (!finite_f32(lo) || !finite_f32(hi) || !(lo < hi) || (c > v->column[k] && lo < v->band[2 * c - 1])) { dce_memset(v, 0, sizeof(*v)); return -8; }
        }
    }
    v->chunk_count = nchunks; v->nx = nx; v->ny = ny; v->cell_count = cells; v->words = words;
    v->cell = cell; v->ox = ox; v->oy = oy;
    return 0;
}

int chunkvis_load(chunkvis_t *v, const char *path, uint32_t chunks) {
    dce_memset(v, 0, sizeof(*v));
    FILE *f = fopen(path, "rb");
    if (!f) return -9;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < CHUNKVIS_HEADER_BYTES || size > 4 * 1024 * 1024) { fclose(f); return -10; }
    uint8_t *buf = malloc((size_t)size + 4);
    if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size) { free(buf); fclose(f); return -11; }
    fclose(f);
    int r = chunkvis_parse(v, buf, (size_t)size, chunks);
    if (r < 0) { free(buf); return r; }
    v->owned = buf;
    return 0;
}

const uint32_t *chunkvis_cell(const chunkvis_t *v, const float eye[3]) {
    if (!v->bits) return NULL;
    const float fx = (eye[0] - v->ox) / v->cell, fy = (eye[1] - v->oy) / v->cell;
    if (!(fx >= 0.0f) || !(fy >= 0.0f) || !(fx < (float)v->nx) || !(fy < (float)v->ny)) return NULL;   /* also a NaN or an infinity: range checked before the conversion */
    const uint32_t ix = (uint32_t)fx, iy = (uint32_t)fy;
    const uint32_t k = iy * v->nx + ix;
    for (uint32_t c = v->column[k]; c < v->column[k + 1]; c++)
        if (eye[2] >= v->band[2 * c] && eye[2] <= v->band[2 * c + 1]) return v->bits + (size_t)c * v->words;
    return NULL;
}
