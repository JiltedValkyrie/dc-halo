/* Fast draw for cached rigid-bone character parts. */
#ifndef DCE_BONE_MESH_DRAW_H
#define DCE_BONE_MESH_DRAW_H

#if DCE_MULTIPLAYER && DCE_MESH_DRAW
#include <ksma_light2_pass.h>
#include "bone_mesh.h"

static int bone_mesh_part_draw(const model_t *m, const uint8_t *part, int cull,
                               uint32_t alpha, int sun, float sh_base, float sh_mul) {
    const bone_mesh_part_t *bp;
    pvr_poly_hdr_t fogged;
    pvr_poly_hdr_t culled;
    const pvr_poly_hdr_t *hdr = NULL;
    uint8_t paths[ANIM_MAX_NODES];
    uint32_t total = 0;
    uint32_t sq;
    int visible = 0;

    if (!prop_hdr || scr_sx != scr_sy)
        return 0;
    bp = bone_mesh_part_get(m, part);
    if (!bp || !bp->group_count || bp->group_count > ANIM_MAX_NODES || !bp->groups)
        return 0;
    if (verts_left < 1u)
        return 0;
    prop_view_refresh();
    prop_view.zs = 1.0f;
    prop_view.oargb = ship_fog_oargb;
    for (unsigned i = 0; i < bp->group_count; i++) {
        const bone_mesh_group_t *g = &bp->groups[i];
        int classify;
        if (g->node >= m->nodes || g->cull != (uint8_t)(cull != 0) ||
            !g->mesh.send_count || !g->rec || !g->nrm)
            return 0;
        shz_xmtrx_load_3x4(&draw_ctx.node[g->node]);
        classify = ksma_mesh_classify(&g->mesh, &prop_view, 0.0f);
        if (classify != KSMA_MESH_CULLED && classify != KSMA_MESH_FAST)
            return 0;
        paths[i] = (uint8_t)classify;
        visible |= classify == KSMA_MESH_FAST;
        if (classify == KSMA_MESH_FAST)
            total += g->mesh.send_count;
    }
    if (!visible)
        return 1;
    if (verts_left < total)
        return 0;
    if (cull) {
        hdr = prop_cull_header(&fogged, &culled);
        if (!hdr)
            return 0;
    }
    sq = ksma_sqsend_begin();
    if (hdr)
        sq = ksma_sqsend_hdr(sq, hdr);
    for (unsigned i = 0; i < bp->group_count; i++) {
        const bone_mesh_group_t *g = &bp->groups[i];
        uintptr_t addr;
        ksma_mesh_light2_t light;
        const float zero[3] = { 0.0f, 0.0f, 0.0f };
        const float amb[3] = {
            sun ? sh_base : draw_ctx.amb[0],
            sun ? sh_base : draw_ctx.amb[1],
            sun ? sh_base : draw_ctx.amb[2]
        };
        const float c0[3] = {
            sun ? sh_mul : draw_ctx.c0[0],
            sun ? sh_mul : draw_ctx.c0[1],
            sun ? sh_mul : draw_ctx.c0[2]
        };
        if (paths[i] != KSMA_MESH_FAST)
            continue;
        ksma_mesh_light2_make(&light, draw_ctx.light[g->node], shz_vec3_init(0, 0, 0),
                              1.0f, amb, c0, zero, alpha);
        ksma_light2_pass(&g->rec->argb, sizeof(ksma_mesh_vtx_t), g->nrm, &light,
                         g->mesh.vtx_count);
        shz_xmtrx_load_3x4(&draw_ctx.node[g->node]);
        addr = sq;
        ksma_mesh_send(&g->mesh, &prop_view, &addr);
        sq = (uint32_t)addr;
        verts_left -= g->mesh.send_count;
        frame_vertices += g->mesh.send_count;
        frame_triangles += g->mesh.send_count - 2u * g->mesh.strip_count;
    }
    ksma_sqsend_end(sq);
    return 1;
}
#endif

#endif
