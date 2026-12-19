/* Far match characters with fully rigid triangles use one KOSMOS mesh per bone. */
#ifndef DCE_BONE_MESH_H
#define DCE_BONE_MESH_H

#if DCE_MULTIPLAYER && DCE_MESH_DRAW

#include <ksma_mesh.h>
#include <ksma_skin.h>
#include <stdlib.h>
#include <stdint.h>
#include "bone_mesh_partition.h"

#define BONE_MESH_MAX_PARTS 2048u
#define BONE_MESH_HASH_EMPTY 0xffffu

_Static_assert(BONE_MESH_SKIN_SOLO == KSMA_SKIN_SOLO, "skin solo cut changed");

typedef struct bone_mesh_group {
    ksma_mesh_t mesh;
    ksma_mesh_vtx_t *rec;
    float (*nrm)[4];
    void *storage;
    uint32_t storage_bytes;
    uint8_t node;
    uint8_t cull;
} bone_mesh_group_t;

typedef struct bone_mesh_part {
    const model_t *model;
    const uint8_t *part;
    bone_mesh_group_t *groups;
    uint16_t group_count;
    uint16_t group_capacity;
    uint8_t ready;
} bone_mesh_part_t;

static bone_mesh_part_t *bone_mesh_parts;
static uint16_t *bone_mesh_hash;
static uint32_t bone_mesh_part_count;
static uint32_t bone_mesh_hash_count;
static uint32_t bone_mesh_bytes;
static uint32_t bone_mesh_budget;

static void bone_mesh_entry_clear(bone_mesh_part_t *entry) {
    for (uint32_t q = 0; q < entry->group_count; q++) {
        bone_mesh_group_t *group = &entry->groups[q];
        if (group->storage) {
            bone_mesh_budget_rollback(&bone_mesh_bytes, group->storage_bytes);
            free(group->storage);
        }
    }
    if (entry->groups) {
        bone_mesh_budget_rollback(&bone_mesh_bytes,
                                  entry->group_capacity * sizeof(*entry->groups));
        free(entry->groups);
    }
    entry->groups = NULL;
    entry->group_count = 0;
    entry->group_capacity = 0;
    entry->ready = 0;
}

static uint32_t bone_mesh_hash_key(const model_t *m, const uint8_t *part) {
    uintptr_t a = (uintptr_t)m >> 4;
    uintptr_t b = (uintptr_t)part >> 4;
    return (uint32_t)(a ^ (b * 0x9e3779b1u));
}

static void bone_mesh_free(void) {
    for (uint32_t i = 0; i < bone_mesh_part_count; i++) {
        bone_mesh_part_t *entry = &bone_mesh_parts[i];
        bone_mesh_entry_clear(entry);
    }
    free(bone_mesh_parts);
    free(bone_mesh_hash);
    bone_mesh_parts = NULL;
    bone_mesh_hash = NULL;
    bone_mesh_part_count = 0;
    bone_mesh_hash_count = 0;
    bone_mesh_bytes = 0;
    bone_mesh_budget = 0;
}

static uint16_t bone_mesh_lookup(const model_t *m, const uint8_t *part) {
    if (!bone_mesh_hash_count)
        return BONE_MESH_HASH_EMPTY;
    const uint32_t mask = bone_mesh_hash_count - 1u;
    uint32_t slot = bone_mesh_hash_key(m, part) & mask;
    for (uint32_t n = 0; n < bone_mesh_hash_count; n++) {
        const uint16_t index = bone_mesh_hash[slot];
        if (index == BONE_MESH_HASH_EMPTY)
            return index;
        const bone_mesh_part_t *entry = &bone_mesh_parts[index];
        if (entry->model == m && entry->part == part)
            return index;
        slot = (slot + 1u) & mask;
    }
    return BONE_MESH_HASH_EMPTY;
}

static int bone_mesh_part_rigid(const prop_info_t *info, unsigned nodes,
                                uint16_t *counts) {
    return bone_mesh_partition_scan(info->vertices, info->vertex_count, info->indices,
                                    info->index_count, nodes, counts);
}

static int bone_mesh_bake_group(bone_mesh_group_t *out, const model_t *m,
                                const prop_info_t *source, unsigned node,
                                const uint16_t *indices, uint32_t index_count, int cull) {
    prop_info_t info = *source;
    uint32_t entries;
    uint32_t vertex_count;
    info.indices = indices;
    info.index_count = index_count;
    uint16_t *list = prop_part_strips(&info, cull, &entries, &vertex_count);
    if (!list)
        return 0;
    const uint32_t bytes = prop_cost(vertex_count, entries);
    if (!bone_mesh_budget_add(&bone_mesh_bytes, bone_mesh_budget, bytes)) {
        free(list);
        return 0;
    }
    void *storage = memalign(PROP_LINE, bytes);
    ksma_mesh_vtx_t *src = memalign(PROP_LINE,
                                    info.vertex_count * sizeof(ksma_mesh_vtx_t));
    if (!storage || !src) {
        free(storage);
        free(src);
        free(list);
        bone_mesh_budget_rollback(&bone_mesh_bytes, bytes);
        return 0;
    }
    prop_convert(src, m, &info);
    ksma_mesh_vtx_t *rec = (ksma_mesh_vtx_t *)storage;
    uint16_t *strips = (uint16_t *)((uint8_t *)storage +
                                    vertex_count * sizeof(ksma_mesh_vtx_t));
    float (*nrm)[4] = (float (*)[4])((uint8_t *)strips + prop_round(entries * 2u));
    const ksma_mesh_src_t from = { src, info.vertex_count, list, entries };
    const int ok = ksma_mesh_bake(&out->mesh, rec, vertex_count, strips, entries, &from,
                                  KSMA_MESH_STRIPS, &PROP_BLANK_HDR);
    if (ok) {
        prop_normals(nrm, &info, list, entries);
        out->rec = rec;
        out->nrm = nrm;
        out->storage = storage;
        out->storage_bytes = bytes;
        out->node = (uint8_t)node;
        out->cull = (uint8_t)(cull != 0);
    } else {
        free(storage);
        bone_mesh_budget_rollback(&bone_mesh_bytes, bytes);
    }
    free(src);
    free(list);
    return ok;
}

static int bone_mesh_build_entry(bone_mesh_part_t *entry, const model_t *m,
                                 const uint8_t *part, int cull) {
    prop_info_t info;
    uint16_t counts[ANIM_MAX_NODES] = { 0 };
    if (m->nodes == 0 || m->nodes > ANIM_MAX_NODES ||
        !prop_part_ok(m, part) || !prop_part_info(m, part, &info) ||
        !bone_mesh_part_rigid(&info, m->nodes, counts))
        return 0;
    uint32_t groups = 0;
    for (unsigned n = 0; n < m->nodes; n++)
        groups += counts[n] != 0;
    if (!groups)
        return 0;
    entry->groups = calloc(groups, sizeof(*entry->groups));
    if (!entry->groups)
        return 0;
    const uint32_t group_bytes = groups * sizeof(*entry->groups);
    if (!bone_mesh_budget_add(&bone_mesh_bytes, bone_mesh_budget, group_bytes)) {
        free(entry->groups);
        entry->groups = NULL;
        return 0;
    }
    entry->group_capacity = (uint16_t)groups;
    for (unsigned n = 0; n < m->nodes; n++) {
        if (!counts[n])
            continue;
        const uint32_t cap = (uint32_t)counts[n] * 3u;
        uint16_t *indices = malloc(cap * sizeof(uint16_t));
        if (!indices) {
            bone_mesh_entry_clear(entry);
            return 0;
        }
        uint32_t used = 0;
        const int emitted = bone_mesh_partition_emit(info.vertices, info.indices,
                                                     info.index_count, m->nodes, n,
                                                     indices, cap, &used);
        const int ok = emitted && used == cap &&
                       bone_mesh_bake_group(&entry->groups[entry->group_count], m,
                                            &info, n, indices, used, cull);
        free(indices);
        if (!ok) {
            bone_mesh_entry_clear(entry);
            return 0;
        }
        entry->group_count++;
    }
    return 1;
}

static void bone_mesh_bake_map(uint32_t budget) {
    bone_mesh_free();
    bone_mesh_budget = budget;
    uint32_t max_parts = 0;
    for (uint32_t i = 0; i < model_count; i++)
        if (models[i].character && models[i].data)
            max_parts += models[i].parts;
#if DCE_MULTIPLAYER
    if (mp_female_mesh)
        max_parts += mp_female_mesh->parts;
    if (mp_h2_body_mesh)
        max_parts += mp_h2_body_mesh->parts;
#endif
    if (!max_parts || max_parts >= BONE_MESH_MAX_PARTS)
        return;
    uint32_t hash_count = 1;
    while (hash_count < max_parts * 2u)
        hash_count <<= 1;
    bone_mesh_parts = calloc(max_parts, sizeof(*bone_mesh_parts));
    bone_mesh_hash = malloc(hash_count * sizeof(*bone_mesh_hash));
    if (!bone_mesh_parts || !bone_mesh_hash) {
        bone_mesh_free();
        return;
    }
    bone_mesh_hash_count = hash_count;
    const uint32_t meta_bytes = max_parts * sizeof(*bone_mesh_parts) +
                                hash_count * sizeof(*bone_mesh_hash);
    if (!bone_mesh_budget_add(&bone_mesh_bytes, bone_mesh_budget, meta_bytes)) {
        bone_mesh_free();
        return;
    }
    for (uint32_t i = 0; i < hash_count; i++)
        bone_mesh_hash[i] = BONE_MESH_HASH_EMPTY;
    const model_t *extra[2] = { NULL, NULL };
#if DCE_MULTIPLAYER
    extra[0] = mp_h2_body_mesh;
    extra[1] = mp_female_mesh;
#endif
    for (uint32_t stage = 0; stage < 3u; stage++) {
        const uint32_t count = stage == 0u ? 2u : model_count;
        for (uint32_t i = 0; i < count; i++) {
            const model_t *m = stage == 0u ? extra[i] : &models[i];
            if (!m || !m->character || !m->data)
                continue;
            if (stage == 1u && !m->chief)
                continue;
            if (stage == 2u && m->chief)
                continue;
            for (uint32_t q = 0; q < m->parts; q++) {
                const uint8_t *part = prop_part_at(m, q);
                const uint32_t at = bone_mesh_part_count++;
                bone_mesh_part_t *entry = &bone_mesh_parts[at];
                entry->model = m;
                entry->part = part;
                entry->ready = (uint8_t)bone_mesh_build_entry(entry, m, part,
                                                             prop_part_cull(m, part));
                uint32_t slot = bone_mesh_hash_key(m, part) & (hash_count - 1u);
                while (bone_mesh_hash[slot] != BONE_MESH_HASH_EMPTY)
                    slot = (slot + 1u) & (hash_count - 1u);
                bone_mesh_hash[slot] = (uint16_t)at;
            }
        }
    }
}

static const bone_mesh_part_t *bone_mesh_part_get(const model_t *m, const uint8_t *part) {
    const uint16_t at = bone_mesh_lookup(m, part);
    if (at == BONE_MESH_HASH_EMPTY || !bone_mesh_parts[at].ready)
        return NULL;
    return &bone_mesh_parts[at];
}

static uint32_t bone_mesh_used_bytes(void) {
    return bone_mesh_bytes;
}

#endif
#endif
