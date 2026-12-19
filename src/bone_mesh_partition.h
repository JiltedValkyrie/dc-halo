#ifndef DCE_BONE_MESH_PARTITION_H
#define DCE_BONE_MESH_PARTITION_H

#include <stdint.h>

#define BONE_MESH_SKIN_SOLO 32735u

static int bone_mesh_partition_scan(const uint8_t *vertices, uint32_t vertex_count,
                                    const uint16_t *indices, uint32_t index_count,
                                    unsigned nodes, uint16_t *counts) {
    if (!vertices || !indices || !counts || !nodes || index_count % 3u)
        return 0;
    for (uint32_t i = 0; i < index_count; i += 3u) {
        const uint32_t a = indices[i];
        const uint32_t b = indices[i + 1u];
        const uint32_t c = indices[i + 2u];
        if (a >= vertex_count || b >= vertex_count || c >= vertex_count)
            return 0;
        if (a == b || b == c || a == c)
            continue;
        const uint8_t *va = vertices + a * 24u;
        const uint8_t *vb = vertices + b * 24u;
        const uint8_t *vc = vertices + c * 24u;
        const unsigned na = va[20] < nodes ? va[20] : 0u;
        const unsigned nb = vb[20] < nodes ? vb[20] : 0u;
        const unsigned nc = vc[20] < nodes ? vc[20] : 0u;
        const unsigned qa = (unsigned)va[22] | ((unsigned)va[23] << 8);
        const unsigned qb = (unsigned)vb[22] | ((unsigned)vb[23] << 8);
        const unsigned qc = (unsigned)vc[22] | ((unsigned)vc[23] << 8);
        if (na != nb || na != nc || qa < BONE_MESH_SKIN_SOLO ||
            qb < BONE_MESH_SKIN_SOLO || qc < BONE_MESH_SKIN_SOLO)
            return 0;
        if (counts[na] == UINT16_MAX)
            return 0;
        counts[na]++;
    }
    return 1;
}

static int bone_mesh_partition_emit(const uint8_t *vertices, const uint16_t *indices,
                                    uint32_t index_count, unsigned nodes, unsigned node,
                                    uint16_t *out, uint32_t out_cap, uint32_t *out_count) {
    uint32_t used = 0;
    if (!vertices || !indices || !out || !out_count || node >= nodes || index_count % 3u)
        return 0;
    for (uint32_t i = 0; i < index_count; i += 3u) {
        const uint32_t a = indices[i];
        const uint8_t *v = vertices + a * 24u;
        if (a == indices[i + 1u] || a == indices[i + 2u] ||
            indices[i + 1u] == indices[i + 2u])
            continue;
        const unsigned owner = v[20] < nodes ? v[20] : 0u;
        if (owner != node)
            continue;
        if (used + 3u > out_cap)
            return 0;
        out[used++] = indices[i];
        out[used++] = indices[i + 1u];
        out[used++] = indices[i + 2u];
    }
    *out_count = used;
    return 1;
}

static int bone_mesh_budget_add(uint32_t *used, uint32_t budget, uint32_t bytes) {
    if (!used || bytes > budget || *used > budget - bytes)
        return 0;
    *used += bytes;
    return 1;
}

static void bone_mesh_budget_rollback(uint32_t *used, uint32_t bytes) {
    if (used)
        *used = *used >= bytes ? *used - bytes : 0;
}

#endif
