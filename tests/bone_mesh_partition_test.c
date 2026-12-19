#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/bone_mesh_partition.h"

#define VERTEX_BYTES 24u
#define VERTEX_COUNT 6u
#define INDEX_COUNT 6u

static uint8_t vertices[VERTEX_COUNT * VERTEX_BYTES];

static void set_skin(unsigned index, uint8_t node, uint16_t weight) {
    uint8_t *v = vertices + index * VERTEX_BYTES;
    v[20] = node;
    v[21] = node;
    v[22] = (uint8_t)weight;
    v[23] = (uint8_t)(weight >> 8);
}

static void test_group_and_emit(void) {
    const uint16_t indices[9] = { 0, 1, 2, 3, 4, 5, 3, 3, 4 };
    uint16_t counts[4] = { 0 };
    uint16_t group[3] = { 0 };
    uint32_t used = 0;
    for (unsigned i = 0; i < VERTEX_COUNT; i++)
        set_skin(i, i < 3 ? 1 : 2, BONE_MESH_SKIN_SOLO);
    assert(bone_mesh_partition_scan(vertices, VERTEX_COUNT, indices, 9,
                                    4, counts));
    assert(counts[1] == 1 && counts[2] == 1);
    assert(bone_mesh_partition_emit(vertices, indices, 9, 4, 2,
                                    group, 3, &used));
    assert(used == 3);
    assert(group[0] == 3 && group[1] == 4 && group[2] == 5);
}

static void test_reject_mixed_and_weighted(void) {
    const uint16_t indices[INDEX_COUNT] = { 0, 1, 2, 3, 4, 5 };
    uint16_t counts[4] = { 0 };
    for (unsigned i = 0; i < VERTEX_COUNT; i++)
        set_skin(i, 1, BONE_MESH_SKIN_SOLO);
    set_skin(2, 2, BONE_MESH_SKIN_SOLO);
    assert(!bone_mesh_partition_scan(vertices, VERTEX_COUNT, indices, INDEX_COUNT,
                                     4, counts));
    set_skin(2, 1, BONE_MESH_SKIN_SOLO - 1u);
    assert(!bone_mesh_partition_scan(vertices, VERTEX_COUNT, indices, 3, 4, counts));
}

static void test_bad_indices_and_budget_rollback(void) {
    const uint16_t bad[3] = { 0, 1, 9 };
    uint16_t counts[4] = { 0 };
    assert(!bone_mesh_partition_scan(vertices, VERTEX_COUNT, bad, 3, 4, counts));
    uint32_t used = 24;
    assert(bone_mesh_budget_add(&used, 64, 32));
    assert(used == 56);
    assert(!bone_mesh_budget_add(&used, 64, 16));
    bone_mesh_budget_rollback(&used, 32);
    assert(used == 24);
}

int main(void) {
    test_group_and_emit();
    test_reject_mixed_and_weighted();
    test_bad_indices_and_budget_rollback();
    puts("bone mesh partition: ok");
    return 0;
}
