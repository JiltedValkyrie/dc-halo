#ifndef DCE_PROP_MESH_INDEXED_H
#define DCE_PROP_MESH_INDEXED_H

static uint32_t prop_indexed_form(uint32_t strip_vertices, uint32_t source_vertices,
                                  int multiplayer) {
    if (multiplayer || strip_vertices <= source_vertices)
        return KSMA_MESH_STRIPS;
    return KSMA_MESH_INDEXED;
}

static void prop_normals_indexed(float (*nrm)[4], const prop_info_t *info) {
    for (uint32_t i = 0; i < info->vertex_count; i++) {
        const int8_t *n = (const int8_t *)(info->vertices + i * PROP_VERTEX_BYTES +
                                           PROP_NORMAL_AT);
        nrm[i][0] = (float)n[0];
        nrm[i][1] = (float)n[1];
        nrm[i][2] = (float)n[2];
        nrm[i][3] = 0.0f;
    }
}

#endif
