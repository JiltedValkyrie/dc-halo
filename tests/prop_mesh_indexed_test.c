#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include <ksma_mesh.h>

#define PROP_VERTEX_BYTES 24u
#define PROP_NORMAL_AT 12u

typedef struct prop_info {
    const uint8_t *vertices;
    const uint16_t *indices;
    uint32_t vertex_count;
    uint32_t index_count;
} prop_info_t;

#include "../src/prop_mesh_indexed.h"

static void test_indexed_records_and_normals(void) {
    uint8_t raw[4u * PROP_VERTEX_BYTES] = { 0 };
    ksma_mesh_vtx_t input[4] __attribute__((aligned(32)));
    ksma_mesh_vtx_t baked[4] __attribute__((aligned(32)));
    uint16_t strips[4] = { 3, 2, 0, 1 };
    uint16_t baked_strips[4];
    float normals[4][4] __attribute__((aligned(8)));
    ksma_mesh_t mesh;
    ksma_mesh_hdr_t hdr;
    prop_info_t info = { raw, NULL, 4, 0 };
    ksma_mesh_src_t src;
    uint32_t vtx_count;
    uint32_t strip_count;

    for (unsigned i = 0; i < 4; i++) {
        input[i].x = (float)(i + 10u);
        input[i].y = (float)(i + 20u);
        input[i].z = (float)(i + 30u);
        raw[i * PROP_VERTEX_BYTES + PROP_NORMAL_AT] = (uint8_t)(i + 1u);
        raw[i * PROP_VERTEX_BYTES + PROP_NORMAL_AT + 1u] = (uint8_t)(i + 11u);
        raw[i * PROP_VERTEX_BYTES + PROP_NORMAL_AT + 2u] = (uint8_t)(i + 21u);
    }
    src.vtx = input;
    src.vtx_count = 4;
    src.strips = strips;
    src.strips_len = 4;
    assert(prop_indexed_form(6, 4, 0) == KSMA_MESH_INDEXED);
    assert(prop_indexed_form(4, 4, 0) == KSMA_MESH_STRIPS);
    assert(prop_indexed_form(6, 4, 1) == KSMA_MESH_STRIPS);
    assert(ksma_mesh_bake_size(&src, KSMA_MESH_INDEXED, &vtx_count, &strip_count));
    assert(vtx_count == 4 && strip_count == 4);
    assert(ksma_mesh_bake(&mesh, baked, 4, baked_strips, 4, &src,
                          KSMA_MESH_INDEXED, &hdr));
    assert(mesh.vtx_count == 4 && mesh.send_count == 3);
    for (unsigned i = 0; i < 4; i++)
        assert(baked[i].x == input[i].x);
    for (unsigned i = 0; i < 4; i++)
        assert(baked_strips[i] == strips[i]);
    prop_normals_indexed(normals, &info);
    assert(normals[0][0] == 1.0f && normals[0][1] == 11.0f);
    assert(normals[1][0] == 2.0f && normals[1][1] == 12.0f);
    assert(normals[2][0] == 3.0f && normals[2][1] == 13.0f);
    assert(normals[3][0] == 4.0f && normals[3][1] == 14.0f);
}

int main(void) {
    test_indexed_records_and_normals();
    puts("prop indexed mesh: ok");
    return 0;
}
