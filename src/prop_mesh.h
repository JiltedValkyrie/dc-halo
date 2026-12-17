/* Baked meshes for the lit parts of a match map's rigid props (KOSMOS Maths ksma_mesh, strip
   form, lit by ksma_light2_pass). A part with a mesh is lit into its records, then sent by one
   ksma_mesh_send call, instead of the per-vertex transform, light and strip walk.
   Multiplayer only. Included by level.c after bsp_mesh.h and before draw_part. */
#ifndef DCE_PROP_MESH_H
#define DCE_PROP_MESH_H

#if DCE_MULTIPLAYER && DCE_MESH_DRAW

#include <ksma_light2_pass.h>
#include <stdlib.h>

#define PROP_CAP_BYTES (150u * 1024u)   /* most baked data a map may hold, normals included */
#define PROP_NO_SLOT 0xffffu            /* prop_slot: this part has no mesh */
#define PROP_NO_MODEL 0xffffffffu       /* prop_model_at: this model has no baked part */
#define PROP_NO_VERTEX 0xffffffffu
#define PROP_PART_BYTES 40u             /* one part record in the model blob */
#define PROP_VERTEX_BYTES 24u           /* one vertex record in the model blob */
#define PROP_NORMAL_AT 12u              /* the vertex's three signed byte normal */
#define PROP_UV_AT 16u                  /* the vertex's two 16-bit texture coordinates */
#define PROP_UV_SCALE (1.0f / 32767.0f)
#define PROP_MAX_VERTICES 0xffffu
#define PROP_LINE 32u                   /* cache line, the record and arena alignment */
#define PROP_NORMAL_BYTES 16u           /* one float[4] normal */
#define PROP_STRIP_ENTRIES_PER_TRI 4u   /* a strip list holds a count and three indices */
#define PROP_KIND_COUNT 3u

typedef struct prop_part {
    ksma_mesh_t mesh;
    ksma_mesh_vtx_t *rec;   /* the records, in send order */
    float (*nrm)[4];        /* one normal for each record */
    uint8_t cull;           /* the part's back-face cull flag the strips were wound for */
} prop_part_t;

typedef struct prop_plan {
    uint16_t model;
    uint16_t part;
} prop_plan_t;

typedef struct prop_cand {
    uint16_t model;
    uint32_t lit_vertices;
} prop_cand_t;

typedef struct prop_info {
    const uint8_t *vertices;   /* the part's first vertex record */
    const uint16_t *indices;   /* the part's triangle list */
    uint32_t vertex_count;
    uint32_t index_count;
} prop_info_t;

static prop_part_t *prop_parts;        /* the baked parts */
static uint16_t *prop_slot;            /* per baked model and part: index into prop_parts */
static uint32_t *prop_model_at;        /* per models[] entry: its first prop_slot or none */
static uint8_t *prop_arena;
static uint32_t prop_model_n;
static const pvr_poly_hdr_t *prop_hdr; /* the part's texture header while draw_regions draws it */
static ksma_mesh_view_t prop_view;
static float prop_view_key[7];

static void prop_free(void) {
    free(prop_arena);
    free(prop_parts);
    free(prop_slot);
    free(prop_model_at);
    prop_arena = NULL;
    prop_parts = NULL;
    prop_slot = NULL;
    prop_model_at = NULL;
    prop_model_n = 0;
}

static uint32_t prop_round(uint32_t n) {
    return (n + PROP_LINE - 1u) & ~(PROP_LINE - 1u);
}

/* Bytes one baked part takes: its records, its strip list and its normals. */
static uint32_t prop_cost(uint32_t vtx_n, uint32_t strips_n) {
    return vtx_n * (uint32_t)sizeof(ksma_mesh_vtx_t) + prop_round(strips_n * 2u)
           + prop_round(vtx_n * PROP_NORMAL_BYTES);
}

static int prop_kind_lit(unsigned kind) {
    return kind == 0u || kind == 1u || kind == 3u;
}

/* 1 when the model can be a rigid prop: one node, no animation, no special shading. */
static int prop_model_ok(const model_t *m) {
    if (!m->data || !m->parts || m->nodes > 1u)
        return 0;
    if (m->character || m->distant || m->ta || m->cortana || m->holo || m->machine)
        return 0;
    return 1;
}

/* 1 when the part is plain lit geometry the baked path can send. */
static int prop_part_ok(const model_t *m, const uint8_t *part) {
    uint16_t shader;
    uint16_t flags;
    dce_memcpy(&shader, part, 2);
    dce_memcpy(&flags, part + 2, 2);
    if (shader >= m->shaders || shader >= 32u)
        return 0;
    if (!prop_kind_lit(m->kind[shader]) || m->cc[shader])
        return 0;
    return !(flags & (PART_PAD_GLOW | PART_PAD_PACKED));
}

static int prop_part_info(const model_t *m, const uint8_t *part, prop_info_t *info) {
    uint32_t first_vertex;
    uint32_t first_index;
    dce_memcpy(&first_vertex, part + 4, 4);
    dce_memcpy(&info->vertex_count, part + 8, 4);
    dce_memcpy(&first_index, part + 12, 4);
    dce_memcpy(&info->index_count, part + 16, 4);
    info->vertices = m->data + m->off[7] + first_vertex * PROP_VERTEX_BYTES;
    info->indices = (const uint16_t *)(m->data + m->off[8]) + first_index;
    return info->vertex_count && info->vertex_count <= PROP_MAX_VERTICES && info->index_count >= 3u;
}

static const uint8_t *prop_part_at(const model_t *m, uint32_t q) {
    return m->data + m->off[6] + q * PROP_PART_BYTES;
}

/* The vertex a triangle (a, b, c) adds to a strip whose last two vertices are p and q, or
   PROP_NO_VERTEX. oriented: the strip must carry the triangle's winding, so the hardware's cull
   agrees with the CPU test. odd: the strip's next triangle is an odd one (it flips). */
static uint32_t prop_next_shared(uint32_t a, uint32_t b, uint32_t c, uint32_t p, uint32_t q) {
    const int has_a = a == p || a == q;
    const int has_b = b == p || b == q;
    const int has_c = c == p || c == q;
    if (has_a && has_b)
        return c;
    if (has_a && has_c)
        return b;
    if (has_b && has_c)
        return a;
    return PROP_NO_VERTEX;
}

static uint32_t prop_next_vertex(uint32_t a, uint32_t b, uint32_t c, uint32_t p, uint32_t q,
                                 int oriented, int odd) {
    if (!oriented)
        return prop_next_shared(a, b, c, p, q);
    const uint32_t x = odd ? q : p;
    const uint32_t y = odd ? p : q;
    if (a == x && b == y)
        return c;
    if (b == x && c == y)
        return a;
    if (c == x && a == y)
        return b;
    return PROP_NO_VERTEX;
}

/* Cuts a triangle list into strips in list order: each strip is its count, then its indices.
   Returns the entries written, or 0 when out has no room. */
static uint32_t prop_stripify(const prop_info_t *info, int oriented, uint16_t *out,
                              uint32_t out_cap) {
    uint32_t w = 0;
    uint32_t head = 0;
    uint32_t n = 0;
    uint32_t p = 0;
    uint32_t q = 0;
    uint32_t tris = 0;
    for (uint32_t i = 0; i + 2u < info->index_count; i += 3u) {
        const uint32_t a = info->indices[i];
        const uint32_t b = info->indices[i + 1u];
        const uint32_t c = info->indices[i + 2u];
        if (a >= info->vertex_count || b >= info->vertex_count || c >= info->vertex_count)
            continue;
        if (a == b || b == c || a == c)
            continue;
        const uint32_t next = n ? prop_next_vertex(a, b, c, p, q, oriented, (int)(tris & 1u))
                                : PROP_NO_VERTEX;
        if (next != PROP_NO_VERTEX) {
            if (w + 1u > out_cap)
                return 0;
            out[w++] = (uint16_t)next;
            n++;
            tris++;
            p = q;
            q = next;
            continue;
        }
        if (n)
            out[head] = (uint16_t)n;
        if (w + 4u > out_cap)
            return 0;
        head = w;
        out[w++] = 0;
        out[w++] = (uint16_t)a;
        out[w++] = (uint16_t)b;
        out[w++] = (uint16_t)c;
        n = 3;
        tris = 1;
        p = b;
        q = c;
    }
    if (n)
        out[head] = (uint16_t)n;
    return n ? w : 0;
}

static void prop_convert(ksma_mesh_vtx_t *dst, const model_t *m, const prop_info_t *info) {
    const float us = m->uscale * PROP_UV_SCALE;
    const float vs = m->vscale * PROP_UV_SCALE;
    for (uint32_t i = 0; i < info->vertex_count; i++) {
        const uint8_t *vb = info->vertices + i * PROP_VERTEX_BYTES;
        const float *pos = (const float *)vb;
        const int16_t *uv = (const int16_t *)(vb + PROP_UV_AT);
        dst[i].x = pos[0];
        dst[i].y = pos[1];
        dst[i].z = pos[2];
        dst[i].u = uv[0] * us;
        dst[i].v = uv[1] * vs;
        dst[i].argb = 0xffffffffu;
        dst[i].cmd = 0;
        dst[i].spare = 0;
    }
}

/* One normal for each record, in the order the bake lays the records down. */
static void prop_normals(float (*nrm)[4], const prop_info_t *info, const uint16_t *list,
                         uint32_t entries) {
    uint32_t out = 0;
    for (uint32_t at = 0; at < entries; at += list[at] + 1u) {
        for (uint32_t k = 1; k <= list[at]; k++) {
            const int8_t *n = (const int8_t *)(info->vertices + list[at + k] * PROP_VERTEX_BYTES
                                               + PROP_NORMAL_AT);
            nrm[out][0] = (float)n[0];
            nrm[out][1] = (float)n[1];
            nrm[out][2] = (float)n[2];
            nrm[out][3] = 0.0f;
            out++;
        }
    }
}

/* The strips of a part, in a buffer the caller frees. Sets *entries and *vtx_n. */
static uint16_t *prop_part_strips(const prop_info_t *info, int oriented, uint32_t *entries,
                                  uint32_t *vtx_n) {
    const uint32_t cap = info->index_count / 3u * PROP_STRIP_ENTRIES_PER_TRI + 1u;
    uint16_t *list = memalign(PROP_LINE, cap * sizeof(uint16_t));
    if (!list)
        return NULL;
    *entries = prop_stripify(info, oriented, list, cap);
    *vtx_n = 0;
    for (uint32_t at = 0; at < *entries; at += list[at] + 1u)
        *vtx_n += list[at];
    if (!*entries || *vtx_n > PROP_MAX_VERTICES) {
        free(list);
        return NULL;
    }
    return list;
}

/* Bytes this part would take baked, or 0 when it cannot be baked. */
static uint32_t prop_part_bytes(const model_t *m, const uint8_t *part, int cull) {
    prop_info_t info;
    uint32_t entries;
    uint32_t vtx_n;
    if (!prop_part_info(m, part, &info))
        return 0;
    uint16_t *list = prop_part_strips(&info, cull, &entries, &vtx_n);
    if (!list)
        return 0;
    free(list);
    return prop_cost(vtx_n, entries);
}

/* Bakes one part into the arena at *at, and moves *at on. */
static int prop_bake_part(prop_part_t *out, const model_t *m, const uint8_t *part, int cull,
                          uint8_t **at) {
    prop_info_t info;
    uint32_t entries;
    uint32_t vtx_n;
    if (!prop_part_info(m, part, &info))
        return 0;
    uint16_t *list = prop_part_strips(&info, cull, &entries, &vtx_n);
    ksma_mesh_vtx_t *src = memalign(PROP_LINE, info.vertex_count * sizeof(ksma_mesh_vtx_t));
    if (!list || !src) {
        free(list);
        free(src);
        return 0;
    }
    prop_convert(src, m, &info);
    const ksma_mesh_src_t from = { src, info.vertex_count, list, entries };
    ksma_mesh_vtx_t *rec = (ksma_mesh_vtx_t *)*at;
    uint16_t *strips = (uint16_t *)(*at + vtx_n * sizeof(ksma_mesh_vtx_t));
    float (*nrm)[4] = (float (*)[4])((uint8_t *)strips + prop_round(entries * 2u));
    const int ok = ksma_mesh_bake(&out->mesh, rec, vtx_n, strips, entries, &from,
                                  KSMA_MESH_STRIPS, &mesh_blank_hdr);
    if (ok) {
        prop_normals(nrm, &info, list, entries);
        out->rec = rec;
        out->nrm = nrm;
        out->cull = (uint8_t)(cull != 0);
        *at += prop_cost(vtx_n, entries);
    }
    free(list);
    free(src);
    return ok;
}

static uint32_t prop_lit_vertices(const model_t *m) {
    uint32_t total = 0;
    for (uint32_t q = 0; q < m->parts; q++) {
        prop_info_t info;
        const uint8_t *part = prop_part_at(m, q);
        if (prop_part_ok(m, part) && prop_part_info(m, part, &info))
            total += info.vertex_count;
    }
    return total;
}

static int prop_part_cull(const model_t *m, const uint8_t *part) {
    uint16_t shader;
    dce_memcpy(&shader, part, 2);
    return m->cull[shader] != 0;
}

/* The placed models that can bake, heaviest first. Returns how many. */
static uint32_t prop_candidates(prop_cand_t *cand) {
    uint8_t *used = calloc(model_count ? model_count : 1u, 1);
    if (!used)
        return 0;
    for (uint32_t i = 0; i < (uint32_t)placement_count; i++) {
        const placement_t *pl = &placements[i];
        if (!pl->hidden && !pl->nodraw && !pl->absent && pl->model < model_count)
            used[pl->model] = 1;
    }
    uint32_t n = 0;
    for (uint32_t mi = 0; mi < model_count; mi++) {
        if (!used[mi] || !prop_model_ok(&models[mi]))
            continue;
        const uint32_t lit = prop_lit_vertices(&models[mi]);
        if (!lit)
            continue;
        uint32_t k = n++;
        while (k && cand[k - 1].lit_vertices < lit) {
            cand[k] = cand[k - 1];
            k--;
        }
        cand[k].model = (uint16_t)mi;
        cand[k].lit_vertices = lit;
    }
    free(used);
    return n;
}

/* Walks the candidates heaviest first and plans every part that still fits under cap. Stops
   at the first part that does not. Returns the parts planned; *left is the candidates not
   wholly planned and *bytes the arena they take. */
static uint32_t prop_plan_parts(const prop_cand_t *cand, uint32_t cand_n, uint32_t cap,
                                prop_plan_t *plan, uint32_t *bytes, uint32_t *left) {
    uint32_t n = 0;
    uint32_t used = 0;
    uint32_t done = 0;
    int full = 0;
    for (uint32_t c = 0; c < cand_n && !full; c++) {
        const model_t *m = &models[cand[c].model];
        const uint32_t first = n;
        for (uint32_t q = 0; q < m->parts && !full; q++) {
            const uint8_t *part = prop_part_at(m, q);
            if (!prop_part_ok(m, part))
                continue;
            const uint32_t cost = prop_part_bytes(m, part, prop_part_cull(m, part));
            if (!cost)
                continue;
            if (used + cost > cap) {
                full = 1;
                break;
            }
            plan[n].model = cand[c].model;
            plan[n].part = (uint16_t)q;
            n++;
            used += cost;
        }
        done += !full && n > first;
    }
    *bytes = used;
    *left = cand_n - done;
    return n;
}

/* The bytes a map may give the props: the cap, less what keeps the free RAM at the match
   floor. */
static uint32_t prop_room(void) {
    const size_t free_ram = sys_free_ram();
    const size_t keep = (size_t)RAM_FLOOR_MATCH + MESH_RAM_SLACK;
    const uint32_t room = free_ram > keep ? (uint32_t)(free_ram - keep) : 0;
    return room < PROP_CAP_BYTES ? room : PROP_CAP_BYTES;
}

static int prop_alloc(uint32_t plan_n, uint32_t bytes, const prop_plan_t *plan) {
    uint32_t slots = 0;
    prop_model_at = malloc(model_count * sizeof(uint32_t));
    if (!prop_model_at)
        return 0;
    for (uint32_t i = 0; i < model_count; i++)
        prop_model_at[i] = PROP_NO_MODEL;
    for (uint32_t i = 0; i < plan_n; i++) {
        if (prop_model_at[plan[i].model] == PROP_NO_MODEL) {
            prop_model_at[plan[i].model] = slots;
            slots += models[plan[i].model].parts;
        }
    }
    prop_slot = malloc(slots * sizeof(uint16_t));
    prop_parts = memalign(PROP_LINE, plan_n * sizeof(prop_part_t));
    prop_arena = memalign(PROP_LINE, bytes);
    if (!prop_slot || !prop_parts || !prop_arena)
        return 0;
    for (uint32_t i = 0; i < slots; i++)
        prop_slot[i] = PROP_NO_SLOT;
    prop_model_n = model_count;
    return 1;
}

/* After the models load: bake the map's lit rigid props, heaviest first, up to the cap.
   One serial row. */
static void prop_bake_map(void) {
    prop_free();
    if (!mp_mode || !models || !model_count || model_count >= PROP_NO_SLOT)
        return;
    const uint32_t cap = prop_room();
    if (!cap)
        return;
    const uint64_t t0 = timer_us_gettime64();
    prop_cand_t *cand = malloc(model_count * sizeof(prop_cand_t));
    uint32_t cand_n = cand ? prop_candidates(cand) : 0;
    uint32_t parts = 0;
    for (uint32_t c = 0; c < cand_n; c++)
        parts += models[cand[c].model].parts;
    prop_plan_t *plan = malloc((parts ? parts : 1u) * sizeof(prop_plan_t));
    uint32_t bytes = 0;
    uint32_t left = cand_n;
    const uint32_t plan_n = plan ? prop_plan_parts(cand, cand_n, cap, plan, &bytes, &left) : 0;
    uint32_t baked = 0;
    if (plan_n && prop_alloc(plan_n, bytes, plan)) {
        uint8_t *at = prop_arena;
        for (uint32_t i = 0; i < plan_n; i++) {
            const model_t *m = &models[plan[i].model];
            const uint8_t *part = prop_part_at(m, plan[i].part);
            if (!prop_bake_part(&prop_parts[baked], m, part, prop_part_cull(m, part), &at))
                continue;
            prop_slot[prop_model_at[plan[i].model] + plan[i].part] = (uint16_t)baked++;
        }
    }
    if (plan_n && !baked)
        prop_free();
    printf("PROP BAKE: %u parts of %u models, %lu KB of %lu KB, %u models left on the old path,"
           " %lu ms\n",
           (unsigned)baked, (unsigned)cand_n, (unsigned long)(bytes / 1024u),
           (unsigned long)(PROP_CAP_BYTES / 1024u), (unsigned)left,
           (unsigned long)((timer_us_gettime64() - t0) / 1000u));
    free(plan);
    free(cand);
}

/* The baked mesh of this part, or NULL. */
static const prop_part_t *prop_of(const model_t *m, const uint8_t *part) {
    if (!prop_model_at || m < models || m >= models + prop_model_n)
        return NULL;
    const uint32_t at = prop_model_at[m - models];
    if (at == PROP_NO_MODEL)
        return NULL;
    const uint32_t q = (uint32_t)(part - prop_part_at(m, 0)) / PROP_PART_BYTES;
    if (q >= m->parts)
        return NULL;
    const uint16_t slot = prop_slot[at + q];
    return slot == PROP_NO_SLOT ? NULL : &prop_parts[slot];
}

/* The projection of this frame, rebuilt only when a camera value moved. */
static void prop_view_refresh(void) {
    const float now[7] = { scr_sx, scr_cx, scr_cy, frustum_x, frustum_y, near_z, frame_far_z };
    int stale = 0;
    for (unsigned i = 0; i < 7u; i++)
        stale |= prop_view_key[i] != now[i];
    if (!stale)
        return;
    prop_view.sx = scr_sx;
    prop_view.sy = scr_sy;
    prop_view.cx = scr_cx;
    prop_view.cy = scr_cy;
    prop_view.clip.kx = frustum_x;
    prop_view.clip.ky = frustum_y;
    prop_view.clip.gkx = GUARD * frustum_x;
    prop_view.clip.gky = GUARD * frustum_y;
    prop_view.clip.near_z = near_z;
    prop_view.clip.far_z = frame_far_z;
    prop_view.scale = 0.0f;   /* a placement may scale its model: bound it from the matrix */
    ksma_mesh_view_set(&prop_view);
    for (unsigned i = 0; i < 7u; i++)
        prop_view_key[i] = now[i];
}

/* This part's header with the hardware cull on, for a part whose back faces the CPU path
   drops. NULL when the part's own header cannot be rebuilt. */
static const pvr_poly_hdr_t *prop_cull_header(pvr_poly_hdr_t *fogged, pvr_poly_hdr_t *culled) {
    uint8_t mod2;
    if (!prop_hdr)
        return NULL;
    const pvr_poly_hdr_t *h = world_header(prop_hdr, fogged, &mod2);
    if (mod2)
        return NULL;
    *culled = *h;
    culled->mode1 = (culled->mode1 & ~(3u << MESH_CULL_SHIFT))
                    | ((uint32_t)PVR_CULLING_CW << MESH_CULL_SHIFT);
    return culled;
}

/* Light the part's records from the object's lights, in the model's space. */
static void prop_light(const prop_part_t *pp, uint32_t alpha) {
    const draw_ctx_t *c = &draw_ctx;
    ksma_mesh_light2_t light;
    ksma_mesh_light2_make(&light, c->light[0], c->light1[0], 1.0f, c->amb, c->c0, c->c1, alpha);
    ksma_light2_pass(&pp->rec->argb, sizeof(ksma_mesh_vtx_t), pp->nrm, &light,
                     pp->mesh.vtx_count);
}

/* Draw the part by its mesh. Returns 1 when it is done (sent, or wholly out of view) and 0 when
   the caller draws it as before: the mesh crosses the near plane or the guard band, or the
   list has no room. XMTRX ends holding the node matrix. */
static int prop_part_draw(const prop_part_t *pp, int cull, uint32_t alpha) {
    const ksma_mesh_t *mesh = &pp->mesh;
    if (cull != pp->cull || scr_sx != scr_sy || verts_left < mesh->send_count)
        return 0;
    prop_view_refresh();
    prop_view.zs = 1.0f;
    prop_view.oargb = ship_fog_oargb;
    shz_xmtrx_load_3x4(&draw_ctx.node[0]);
    const int path = ksma_mesh_classify(mesh, &prop_view, 0.0f);
    if (path == KSMA_MESH_CULLED)
        return 1;
    if (path != KSMA_MESH_FAST)
        return 0;
    pvr_poly_hdr_t fogged;
    pvr_poly_hdr_t culled;
    const pvr_poly_hdr_t *hdr = pp->cull ? prop_cull_header(&fogged, &culled) : NULL;
    if (pp->cull && !hdr)
        return 0;
    prop_light(pp, alpha);
    shz_xmtrx_load_3x4(&draw_ctx.node[0]);
    uint32_t sq = ksma_sqsend_begin();
    if (hdr)
        sq = ksma_sqsend_hdr(sq, hdr);
    uintptr_t addr = sq;
    ksma_mesh_send(mesh, &prop_view, &addr);
    ksma_sqsend_end((uint32_t)addr);
    verts_left -= mesh->send_count;
    frame_vertices += mesh->send_count;
    frame_triangles += mesh->send_count - 2u * mesh->strip_count;
    return 1;
}

#else   /* not a match build, or no KOSMOS Maths mesh header */

static void prop_free(void) {}
static void prop_bake_map(void) {}

#endif
#endif
