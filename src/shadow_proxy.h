/* The WORLD SERIES shadow proxy rows (tools/assets/shadow_proxy.py, shadow_proxy.pak): per biped the hand built low polygon humanoid of dc-halo-4a retargeted onto its skeleton,
 * as bind pose vertices each owned by ONE skeleton node, and triangles. level.c ws_capture skins the vertices with the node matrices (78 of them, one matrix load per node: the rows
 * are sorted by node) and hands the triangles to shadow_mesh.h, in place of walking and clustering the far mesh. Portable, no KOS, host tested by tests/shadow_proxy_test.c.
 *
 * The pak (DCSP): 'DCSP', u32 version 1, u32 count, then count x { u32 model tag, u32 offset, u32 size }, the rows 32 B aligned.
 * A row: u16 vertex count, u16 triangle count, then per vertex { f32 x, y, z (the bind pose, model space), u8 node, 3 pad } (16 B) and per triangle { u16 a, b, c, u16 pad } (8 B), the
 * winding the engine's models have ((b - a) x (c - a) points INTO the solid, level.c back_facing / shadow_mesh.c sm_light). */
#ifndef DCE_SHADOW_PROXY_H
#define DCE_SHADOW_PROXY_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define SHADOW_PROXY_MAX_VERTS 160
#define SHADOW_PROXY_MAX_TRIS 320
#define SHADOW_PROXY_ROW_HEADER 4
#define SHADOW_PROXY_VERTEX_BYTES 16
#define SHADOW_PROXY_TRIANGLE_BYTES 8

typedef struct {
    uint16_t nv, nt;
    const uint8_t *verts, *tris;   /* into the row */
} shadow_proxy_t;

/* The row at `row` (size bytes) of a model with `nodes` skeleton nodes: 1 and *out filled when it is whole (counts inside the limits, every node and triangle index in range, the row
 * long enough), else 0 and *out zeroed. */
static inline int shadow_proxy_parse(const uint8_t *row, uint32_t size, uint32_t nodes, shadow_proxy_t *out) {
    dce_memset(out, 0, sizeof(*out));
    if (!row || size < SHADOW_PROXY_ROW_HEADER) return 0;
    uint16_t nv, nt;
    dce_memcpy(&nv, row, 2);
    dce_memcpy(&nt, row + 2, 2);
    if (!nv || !nt || nv > SHADOW_PROXY_MAX_VERTS || nt > SHADOW_PROXY_MAX_TRIS) return 0;
    const uint32_t need = SHADOW_PROXY_ROW_HEADER + (uint32_t)nv * SHADOW_PROXY_VERTEX_BYTES + (uint32_t)nt * SHADOW_PROXY_TRIANGLE_BYTES;
    if (size < need) return 0;
    const uint8_t *verts = row + SHADOW_PROXY_ROW_HEADER, *tris = verts + (uint32_t)nv * SHADOW_PROXY_VERTEX_BYTES;
    for (unsigned i = 0; i < nv; i++) {
        if (verts[i * SHADOW_PROXY_VERTEX_BYTES + 12] >= nodes) return 0;
        float p[3];
        dce_memcpy(p, verts + i * SHADOW_PROXY_VERTEX_BYTES, 12);
        for (int k = 0; k < 3; k++)
            if (!(p[k] > -1000.0f && p[k] < 1000.0f)) return 0;   /* also NaN */
    }
    for (unsigned t = 0; t < nt; t++) {
        uint16_t idx[3];
        dce_memcpy(idx, tris + t * SHADOW_PROXY_TRIANGLE_BYTES, 6);
        if (idx[0] >= nv || idx[1] >= nv || idx[2] >= nv) return 0;
    }
    out->nv = nv; out->nt = nt; out->verts = verts; out->tris = tris;
    return 1;
}

static inline void shadow_proxy_vertex(const shadow_proxy_t *p, unsigned i, float pos[3], unsigned *node) {
    dce_memcpy(pos, p->verts + i * SHADOW_PROXY_VERTEX_BYTES, 12);
    *node = p->verts[i * SHADOW_PROXY_VERTEX_BYTES + 12];
}

static inline void shadow_proxy_triangle(const shadow_proxy_t *p, unsigned t, unsigned idx[3]) {
    uint16_t v[3];
    dce_memcpy(v, p->tris + t * SHADOW_PROXY_TRIANGLE_BYTES, 6);
    idx[0] = v[0]; idx[1] = v[1]; idx[2] = v[2];
}

/* The row of model `tag` in a DCSP pak held in memory: 1 with *row and *row_size set, 0 when the pak is not a good one or holds no such model. */
static inline int shadow_proxy_pak_find(const uint8_t *pak, uint32_t size, uint32_t tag, const uint8_t **row, uint32_t *row_size) {
    if (!pak || size < 12 || memcmp(pak, "DCSP", 4)) return 0;
    uint32_t version, count;
    dce_memcpy(&version, pak + 4, 4);
    dce_memcpy(&count, pak + 8, 4);
    if (version != 1 || count > 4096 || 12 + (uint64_t)count * 12 > size) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t r[3];
        dce_memcpy(r, pak + 12 + i * 12, 12);
        if (r[0] != tag) continue;
        if (r[1] > size || r[2] > size - r[1]) return 0;
        *row = pak + r[1];
        *row_size = r[2];
        return 1;
    }
    return 0;
}

#endif
