/* Baked meshes for a Halo 2 arena's opaque world chunks (KOSMOS Maths ksma_mesh, strip form).
   A chunk that is baked here is drawn by one ksma_mesh_draw call instead of the view-space
   transform and the strip walk, whenever its colours are the file's own. Multiplayer only;
   included by level.c before bsp_ksma_strips.h, whose ks_frame calls mesh_frame. */
#ifndef DCE_BSP_MESH_H
#define DCE_BSP_MESH_H

#if DCE_MULTIPLAYER && __has_include(<ksma_mesh.h>)
#include <ksma_mesh.h>
#define DCE_MESH_DRAW 1
#else
#define DCE_MESH_DRAW 0
#endif

#if DCE_MESH_DRAW

#include <stdlib.h>

#define MESH_NONE 0xffffu                /* mesh_of: this chunk has no baked mesh */
#define MESH_RAM_SLACK (64u * 1024u)     /* heap left over after the arena, for the allocator */
#define MESH_BYTES_KB 1024u
#define MESH_CULL_SHIFT 27u              /* the polygon header's cull mode: mode1 bits 27 and 28 */

/* The most KB of baked meshes a map may hold. A map not listed bakes nothing. */
static const struct {
    const char *id;
    uint16_t cap_kb;
} mesh_cap_table[] = {
    { "gemini", 2300 },
};

_Static_assert(sizeof(ksma_mesh_vtx_t) % 32u == 0u, "records are whole cache lines");

static uint8_t *mesh_arena;              /* every baked record and strip list of this map */
static uint32_t mesh_arena_used;
static ksma_mesh_t *mesh_table;          /* one per baked chunk */
static uint16_t *mesh_of;                /* per chunk: its index in mesh_table, or MESH_NONE */
static uint32_t mesh_count;
/* The header the bake is given (32-aligned, lives for the program); every draw points the
 * mesh at its own. */
static ksma_mesh_hdr_t mesh_blank_hdr;
static uint8_t mesh_ab_off;              /* PARITYTEST: path off this CPERF window */
static uint32_t mesh_stat_drawn;         /* eligible chunks drawn by mesh this CPERF window */
static uint32_t mesh_stat_detail;        /* of those, inside the detail reach (transformed twice) */
static uint32_t mesh_stat_old;           /* chunks that took the old path this CPERF window */
static uint32_t mesh_stat_models;        /* opaque-pass models drawn this CPERF window */
#if SERIAL_VERBOSE
static void mesh_note_model(void);
#else
#define mesh_note_model() (mesh_stat_models++)
#define mesh_kind_tick(kind, bot) ((void)0)
#define mesh_kind_end() ((void)0)
#endif
static unsigned mesh_map = ~0u;          /* the map mesh_of was built for */
static ksma_mesh_view_t mesh_view;       /* this frame's projection, rebuilt on a camera move */
static ksma_mesh_scratch_t mesh_scratch; /* the clipping path's work area, for the largest chunk */
static float mesh_view_key[7];           /* the camera values mesh_view was built from */
static int mesh_lamp_on;                 /* the lamp bake was on when the colours were baked */

static int lamp_bake_is_on(void);        /* level.c: the lamp bake rewrote the vertex colours */

/* Why a chunk with a mesh took the old path, counted per CPERF window. */
enum {
    MESH_WHY_LIGHT,    /* a live light, brightness or the ambient floor changes the colours */
    MESH_WHY_PASS,     /* a pass that reads the view-space copy (detail, env, lm, surf) */
    MESH_WHY_HEADER,   /* the header is a two-volume one */
    MESH_WHY_VIEW,     /* the view's pixels are not square */
    MESH_WHY_ROOM,     /* the vertex budget was too small for a mesh wholly in view */
    MESH_WHY_ROOM_CLIP, /* the budget held the mesh but not the worst case of its clipping path */
    MESH_WHY_REFUSED,  /* the library refused the mesh (counts or scratch) */
    MESH_WHY_COUNT
};
static uint32_t mesh_why[MESH_WHY_COUNT];

static const bsp_vertex *bsp_chunk_src(const bsp_chunk *c);
static const ksma_mesh_t *mesh_of_chunk(const bsp_chunk *c);

static uint32_t mesh_cap_bytes(void) {
    const map_info_t *mi = map_info(map_current());
    const unsigned rows = sizeof(mesh_cap_table) / sizeof(mesh_cap_table[0]);
    for (unsigned i = 0; mi && mi->id && i < rows; i++) {
        if (!strcmp(mi->id, mesh_cap_table[i].id))
            return (uint32_t)mesh_cap_table[i].cap_kb * MESH_BYTES_KB;
    }
    return 0;
}

/* A chunk whose base pass is the file's own colours: opaque, no water, surf or texture
   animation, and a texture of its own. */
static int mesh_chunk_static(const bsp_chunk *c) {
    if (!c->index_count || materials[c->material].kind != 0)
        return 0;
    if (materials[c->material].base == 0xFFFFFFFFu || material_texture[c->material] < 0)
        return 0;
    if (water_row(c->material) || surf_row(c->material))
        return 0;
    if (lm_layer_on() && lm_texture[c->material] >= 0)   /* drawn white, lit per pixel */
        return 0;
    if (bsp_texanim_of && bsp_texanim_of[c->material] != TEXANIM_NONE)
        return 0;
    return 1;
}

/* Biggest chunks first: the larger the chunk, the more the transform costs. */
static int mesh_by_size(const void *a, const void *b) {
    const uint32_t x = chunks[*(const uint16_t *)a].index_count;
    const uint32_t y = chunks[*(const uint16_t *)b].index_count;
    return x < y ? 1 : x > y ? -1 : 0;
}

/* The chunk's vertices in the mesh record layout, with the file's colour and opaque alpha. */
static void mesh_convert(ksma_mesh_vtx_t *dst, const bsp_vertex *src, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        dst[i].x = src[i].x;
        dst[i].y = src[i].y;
        dst[i].z = src[i].z;
        dst[i].u = src[i].u;
        dst[i].v = src[i].v;
        dst[i].argb = 0xff000000u | (src[i].argb & 0x00ffffffu);
        dst[i].cmd = 0;
        dst[i].spare = 0;
    }
}

/* Bake one chunk into the arena. Returns 1 when it fit. */
static int mesh_bake_chunk(const bsp_chunk *c, ksma_mesh_vtx_t *tmp, uint32_t cap) {
    ksma_mesh_src_t src;
    uint32_t vtx_n;
    uint32_t strips_n;
    mesh_convert(tmp, bsp_chunk_src(c), c->vertex_count);
    src.vtx = tmp;
    src.vtx_count = c->vertex_count;
    src.strips = &indices[c->first_index];
    src.strips_len = c->index_count;
    if (!ksma_mesh_bake_size(&src, KSMA_MESH_STRIPS, &vtx_n, &strips_n))
        return 0;
    const uint32_t vtx_bytes = vtx_n * (uint32_t)sizeof(ksma_mesh_vtx_t);
    const uint32_t strip_bytes = (strips_n * 2u + 31u) & ~31u;
    if (mesh_arena_used + vtx_bytes + strip_bytes > cap)
        return 0;
    ksma_mesh_vtx_t *vtx = (ksma_mesh_vtx_t *)(mesh_arena + mesh_arena_used);
    uint16_t *strips = (uint16_t *)(mesh_arena + mesh_arena_used + vtx_bytes);
    ksma_mesh_t *mesh = &mesh_table[mesh_count];
    if (!ksma_mesh_bake(mesh, vtx, vtx_n, strips, strips_n, &src, KSMA_MESH_STRIPS,
                        &mesh_blank_hdr))
        return 0;
    mesh_arena_used += vtx_bytes + strip_bytes;
    mesh_of[c - chunks] = (uint16_t)mesh_count++;
    return 1;
}

static void mesh_free(void) {
    free(mesh_arena);
    free(mesh_table);
    free(mesh_of);
    free(mesh_scratch.xf);
    free(mesh_scratch.codes);
    free(mesh_scratch.argb);
    mesh_scratch.xf = NULL;
    mesh_scratch.codes = NULL;
    mesh_scratch.argb = NULL;
    mesh_scratch.cap = 0;
    mesh_arena = NULL;
    mesh_table = NULL;
    mesh_of = NULL;
    mesh_arena_used = 0;
    mesh_count = 0;
}

/* What the bake holds besides the arena: the mesh table, the chunk index, the sort order and
   the conversion buffer (the last two only while it runs). */
static uint32_t mesh_max_indices(void) {
    uint32_t most = 0;
    for (uint32_t i = 0; i < counts[2]; i++) {
        if (chunks[i].index_count > most)
            most = chunks[i].index_count;
    }
    return most;
}

/* The clipping path's work area holds, for each record a chunk's mesh sends (fewer than the
   chunk's indices), a view-space copy of 32 bytes, a clip code and a colour word. */
static uint32_t mesh_scratch_bytes(void) {
    return mesh_max_indices() * (32u + 1u + 4u);
}

static uint32_t mesh_table_bytes(uint32_t chunk_total) {
    const uint32_t per_chunk = (uint32_t)sizeof(ksma_mesh_t) + 2u * (uint32_t)sizeof(uint16_t);
    return chunk_total * per_chunk + max_chunk_vertices * (uint32_t)sizeof(ksma_mesh_vtx_t)
           + mesh_scratch_bytes();
}

/* The arena size for this map: its table cap less the tables, held so the free RAM after the
   bake stays at the match floor plus the slack. */
static uint32_t mesh_arena_bytes(uint32_t chunk_total) {
    const uint32_t tables = mesh_table_bytes(chunk_total);
    const uint32_t cap = mesh_cap_bytes();
    const size_t free_ram = sys_free_ram();
    const size_t keep = (size_t)RAM_FLOOR_MATCH + MESH_RAM_SLACK + tables;
    const size_t room = free_ram > keep ? free_ram - keep : 0;
    const uint32_t cap_room = cap > tables ? cap - tables : 0;
    return cap_room < room ? cap_room : (uint32_t)room;
}

/* Bake the map's static chunks, biggest first, into one arena. One serial row. */
static void mesh_bake_map(void) {
    const uint32_t chunk_total = counts[2];
    const uint32_t cap = mesh_arena_bytes(chunk_total);
    if (!cap || !bsp_strips || vpack || !chunk_total || chunk_total >= MESH_NONE)
        return;
    const uint64_t t0 = timer_us_gettime64();
    mesh_lamp_on = lamp_bake_is_on();
    uint16_t *order = malloc(chunk_total * sizeof(uint16_t));
    ksma_mesh_vtx_t *tmp = memalign(32, max_chunk_vertices * sizeof(ksma_mesh_vtx_t));
    mesh_arena = memalign(32, cap);
    mesh_table = memalign(32, chunk_total * sizeof(ksma_mesh_t));
    mesh_of = malloc(chunk_total * sizeof(uint16_t));
    mesh_scratch.cap = mesh_max_indices();
    mesh_scratch.xf = memalign(32, mesh_scratch.cap * 32u);
    mesh_scratch.codes = malloc(mesh_scratch.cap);
    mesh_scratch.argb = malloc(mesh_scratch.cap * sizeof(uint32_t));
    if (!order || !tmp || !mesh_arena || !mesh_table || !mesh_of || !mesh_scratch.xf
        || !mesh_scratch.codes || !mesh_scratch.argb) {
        free(order);
        free(tmp);
        mesh_free();
        return;
    }
    for (uint32_t i = 0; i < chunk_total; i++)
        mesh_of[i] = MESH_NONE;
    uint32_t eligible = 0;
    for (uint32_t i = 0; i < chunk_total; i++) {
        if (mesh_chunk_static(&chunks[i]))
            order[eligible++] = (uint16_t)i;
    }
    qsort(order, eligible, sizeof(uint16_t), mesh_by_size);
    uint32_t send = 0;
    for (uint32_t k = 0; k < eligible; k++) {
        const bsp_chunk *c = &chunks[order[k]];
        if (c->vertex_count > max_chunk_vertices)
            continue;
        if (mesh_bake_chunk(c, tmp, cap))
            send += mesh_table[mesh_count - 1].send_count;
    }
    free(order);
    free(tmp);
    printf("MESH BAKE: %u of %u static chunks, %lu send vertices, %lu KB of %lu KB arena,"
           " %lu KB tables, %lu ms\n",
           (unsigned)mesh_count, (unsigned)eligible, (unsigned long)send,
           (unsigned long)(mesh_arena_used / MESH_BYTES_KB), (unsigned long)(cap / MESH_BYTES_KB),
           (unsigned long)(mesh_table_bytes(chunk_total) / MESH_BYTES_KB),
           (unsigned long)((timer_us_gettime64() - t0) / 1000u));
}

/* 1 when the camera values the view was built from have changed. */
static int mesh_view_stale(const float now[7]) {
    for (unsigned i = 0; i < 7u; i++) {
        if (mesh_view_key[i] != now[i])
            return 1;
    }
    return 0;
}

/* The projection of this frame, rebuilt only when a camera value moved. */
static void mesh_view_refresh(void) {
    const float now[7] = { scr_sx, scr_cx, scr_cy, frustum_x, frustum_y, near_z, frame_far_z };
    if (!mesh_view_stale(now))
        return;
    mesh_view.sx = scr_sx;
    mesh_view.sy = scr_sy;
    mesh_view.cx = scr_cx;
    mesh_view.cy = scr_cy;
    mesh_view.clip.kx = frustum_x;
    mesh_view.clip.ky = frustum_y;
    mesh_view.clip.gkx = GUARD * frustum_x;
    mesh_view.clip.gky = GUARD * frustum_y;
    mesh_view.clip.near_z = near_z;
    mesh_view.clip.far_z = frame_far_z;
    mesh_view.scale = 1.0f;   /* the view matrix is a turn and a move */
    ksma_mesh_view_set(&mesh_view);
    for (unsigned i = 0; i < 7u; i++)
        mesh_view_key[i] = now[i];
}

/* Why this chunk cannot take the mesh path now, or -1. Each rule is one the colour transform
   (xform_chunk) or a later pass of draw_chunk would otherwise apply or read back. */
static int mesh_blocked(void) {
    if (!use_lighting || brightness != 1.0f || flash.power > 0.0f)
        return MESH_WHY_LIGHT;
    if (lamp_bake_is_on() != mesh_lamp_on)   /* the baked colours no longer match the file's */
        return MESH_WHY_LIGHT;
    if (dyn_lights_on || weapon_world_on || head_simple_on || ambient_floor_active())
        return MESH_WHY_LIGHT;
    if (detail_mode || detail_offset_n > 0.0f || world_env_mode)
        return MESH_WHY_PASS;
#if TORCH_BUMP
    if (torch_bump_vertex)
        return MESH_WHY_PASS;
#endif
    if (surf_xf_chunk || glass_tint_on || draw_alpha != 255 || bsd_list || lm_layer_on())
        return MESH_WHY_PASS;
    if (scr_sx != scr_sy)
        return MESH_WHY_VIEW;
    if (emit_z_scale != strip_z_scale)   /* a clipped triangle would take the other scale */
        return MESH_WHY_PASS;
    return -1;
}

/* The header for the mesh: this frame's world header, with the tile accelerator's cull mode
   set where the file's strips are wound for culling. */
static const pvr_poly_hdr_t *mesh_header(const bsp_chunk *c, const pvr_poly_hdr_t *header,
                                         pvr_poly_hdr_t *fogged, pvr_poly_hdr_t *culled,
                                         uint8_t *mod2) {
    const pvr_poly_hdr_t *h = world_header(header, fogged, mod2);
    if (!bsp_wound || materials[c->material].two_sided)
        return h;
    *culled = *h;
    culled->mode1 = (culled->mode1 & ~(3u << MESH_CULL_SHIFT))
                    | ((uint32_t)PVR_CULLING_CW << MESH_CULL_SHIFT);
    return culled;
}

/* The world depth rung draw_chunk_ranked gives this chunk's material. */
static float mesh_depth_scale(const bsp_chunk *c) {
    const int ranked = mat_zs && !cinema_mode && c->material < counts[0];
    return ranked ? strip_z_scale * mat_zs[c->material] : strip_z_scale;
}

static void mesh_refuse(int why) {
    mesh_why[why]++;
    mesh_stat_old++;
}

/* 1 when the chunk's material has a detail layer for the detail pass to draw. */
static int mesh_has_detail(const bsp_chunk *c) {
    if (!material_detail_texture)
        return 0;
    const int *layer = material_detail_texture[c->material];
    return layer[0] >= 0 || layer[1] >= 0;
}

#if SERIAL_VERBOSE
#define MESH_SAMPLE_EVERY 16u
static uint32_t mesh_sample_tick;
static uint32_t mesh_stat_send;          /* send vertices the mesh path submitted this window */
static uint32_t mesh_stat_sample_send;   /* send vertices of the sampled chunks */
static uint32_t mesh_stat_sample_back;   /* of those, the old path's back-face drops */

/* The share of a chunk's triangles that face away from the eye, by the old path's own test. */
static void mesh_sample_cull(const bsp_chunk *c, const ksma_mesh_t *mesh) {
    if (!bsp_wound || materials[c->material].two_sided)
        return;
    const bsp_vertex *src = bsp_chunk_src(c);
    const uint16_t *idx = &indices[c->first_index];
    uint32_t tris = 0;
    uint32_t back = 0;
    for (uint32_t at = 0; at < c->index_count;) {
        const uint32_t n = idx[at++];
        for (uint32_t k = 0; k + 2u < n; k++) {
            const uint32_t flip = k & 1u;
            const bsp_vertex *v[3] = { &src[idx[at + k]], &src[idx[at + k + 1u + flip]],
                                       &src[idx[at + k + 2u - flip]] };
            float p[3][3];
            for (unsigned i = 0; i < 3u; i++) {
                p[i][0] = v[i]->x - cam[0];
                p[i][1] = v[i]->y - cam[1];
                p[i][2] = v[i]->z - cam[2];
            }
            back += (uint32_t)back_facing(p[0], p[1], p[2]);
            tris++;
        }
        at += n;
    }
    if (!tris)
        return;
    mesh_stat_sample_send += mesh->send_count;
    mesh_stat_sample_back += (uint32_t)((uint64_t)mesh->send_count * back / tris);
}

static void mesh_sample(const bsp_chunk *c, const ksma_mesh_t *mesh) {
    mesh_stat_send += mesh->send_count;
    if (++mesh_sample_tick % MESH_SAMPLE_EVERY == 0u)
        mesh_sample_cull(c, mesh);
}
#else
#define mesh_sample(c, mesh) ((void)0)
#endif

/* Which kind of "no room" the library gave: a budget below the send count, a budget that held
   the send count but not the clipping path's worst case, or a refusal. */
static int mesh_room_why(const ksma_mesh_t *mesh, int path) {
    if (path == KSMA_MESH_REFUSED)
        return MESH_WHY_REFUSED;
    return verts_left < mesh->send_count ? MESH_WHY_ROOM : MESH_WHY_ROOM_CLIP;
}

/* Draw the chunk by its mesh when it has one and nothing needs its view-space copy. Returns 1
   when the chunk is done (drawn, or wholly out of view), 0 when the caller draws it as before. */
static int mesh_draw_chunk(const bsp_chunk *c, float flash_d, const pvr_poly_hdr_t *header) {
    ksma_mesh_t *mesh = (ksma_mesh_t *)mesh_of_chunk(c);
    if (!mesh)
        return 0;
    const int why = mesh_blocked();
    if (why >= 0) {
        mesh_refuse(why);
        return 0;
    }
    pvr_poly_hdr_t fogged;
    pvr_poly_hdr_t culled;
    uint8_t mod2;
    const pvr_poly_hdr_t *h = mesh_header(c, header, &fogged, &culled, &mod2);
    if (mod2) {
        mesh_refuse(MESH_WHY_HEADER);
        return 0;
    }
    mesh_view_refresh();
    mesh_view.zs = mesh_depth_scale(c);
    mesh_view.oargb = bump_parameters;
    mesh->hdr = (const uint32_t *)h;   /* h outlives the draw below; 32-aligned pvr_poly_hdr_t */
    shz_xmtrx_load_3x4(&view_mat);
    uint32_t sq = ksma_sqsend_begin();
    const uint32_t before = verts_left;
    const int path = ksma_mesh_draw(mesh, &mesh_view, &mesh_scratch, &sq, &verts_left);
    ksma_sqsend_end(sq);
    mesh->hdr = (const uint32_t *)&mesh_blank_hdr;   /* no pointer left at a stack header */
    if (path == KSMA_MESH_NO_ROOM || path == KSMA_MESH_REFUSED) {
        mesh_refuse(mesh_room_why(mesh, path));
        return 0;
    }
    ta_mod2 = 0;
    mesh_stat_drawn++;
    if (path != KSMA_MESH_CULLED)
        mesh_sample(c, mesh);
    if (mesh_has_detail(c) && flash_d <= detail_pool_sq())
        mesh_stat_detail++;   /* the detail pass transforms this chunk again */
    frame_vertices += before - verts_left;
    if (path != KSMA_MESH_CULLED)
        frame_triangles += mesh->send_count - 2u * mesh->strip_count;
    return 1;
}

/* The baked mesh of a chunk, or NULL: it has none, or the mesh path is off. */
static const ksma_mesh_t *mesh_of_chunk(const bsp_chunk *c) {
    if (!mesh_of || mesh_ab_off)
        return NULL;
    const uint16_t at = mesh_of[c - chunks];
    return at == MESH_NONE ? NULL : &mesh_table[at];
}

/* Once a frame (ks_frame): a new map gets its meshes. */
static void mesh_frame(int arena) {
    const unsigned map = map_current();
    if (map == mesh_map)
        return;
    mesh_map = map;
    mesh_free();
    if (arena)
        mesh_bake_map();
}

#if SERIAL_VERBOSE
#define MESH_DEG_PER_RAD 57.29578f

/* Placement kinds the models column is split by (the .pl kind numbers: 0 scenery, 1 biped,
   2 vehicle, 3 equipment, 4 weapon). */
enum {
    MESH_KIND_SCENERY,
    MESH_KIND_BOT,
    MESH_KIND_PICKUP,
    MESH_KIND_VEHICLE,
    MESH_KIND_OTHER,
    MESH_KIND_COUNT
};
static uint32_t mesh_kind_us[MESH_KIND_COUNT];
static uint32_t mesh_kind_n[MESH_KIND_COUNT];
static uint32_t mesh_kind_drawn[MESH_KIND_COUNT];   /* placements that reached the draw */
static uint32_t mesh_kind_xf[MESH_KIND_COUNT];      /* vertices transformed for them */
static uint32_t mesh_kind_sent[MESH_KIND_COUNT];    /* vertices sent for them */
static uint32_t mesh_kind_xf0;
static uint32_t mesh_kind_sent0;
static uint64_t mesh_kind_t0;
static int mesh_kind_cur = -1;

static int mesh_kind_class(unsigned kind, unsigned bot) {
    if (bot || kind == 1u)
        return MESH_KIND_BOT;
    if (kind == 0u)
        return MESH_KIND_SCENERY;
    if (kind == 2u)
        return MESH_KIND_VEHICLE;
    if (kind == 3u || kind == 4u)
        return MESH_KIND_PICKUP;
    return MESH_KIND_OTHER;
}

/* Each placement of the model loop is charged the time to the next one, skips included. */
static void mesh_kind_tick(unsigned kind, unsigned bot) {
    const uint64_t now = timer_us_gettime64();
    if (mesh_kind_cur >= 0) {
        mesh_kind_us[mesh_kind_cur] += (uint32_t)(now - mesh_kind_t0);
        mesh_kind_xf[mesh_kind_cur] += frame_transforms - mesh_kind_xf0;
        mesh_kind_sent[mesh_kind_cur] += frame_vertices - mesh_kind_sent0;
    }
    mesh_kind_cur = mesh_kind_class(kind, bot);
    mesh_kind_n[mesh_kind_cur]++;
    mesh_kind_t0 = now;
    mesh_kind_xf0 = frame_transforms;
    mesh_kind_sent0 = frame_vertices;
}

/* The placement being visited reached its draw. */
static void mesh_note_model(void) {
    mesh_stat_models++;
    if (mesh_kind_cur >= 0)
        mesh_kind_drawn[mesh_kind_cur]++;
}

static void mesh_kind_end(void) {
    if (mesh_kind_cur >= 0) {
        mesh_kind_us[mesh_kind_cur] += (uint32_t)(timer_us_gettime64() - mesh_kind_t0);
        mesh_kind_xf[mesh_kind_cur] += frame_transforms - mesh_kind_xf0;
        mesh_kind_sent[mesh_kind_cur] += frame_vertices - mesh_kind_sent0;
    }
    mesh_kind_cur = -1;
}
/* One kind: placements visited, drawn, vertices transformed and sent, microseconds a drawn one. */
static void mesh_print_kind(const char *name, int kind) {
    const uint32_t drawn = mesh_kind_drawn[kind];
    printf(" %s visited %lu drawn %lu xf %lu sent %lu us/drawn %lu;", name,
           (unsigned long)mesh_kind_n[kind], (unsigned long)drawn,
           (unsigned long)mesh_kind_xf[kind], (unsigned long)mesh_kind_sent[kind],
           (unsigned long)(drawn ? mesh_kind_us[kind] / drawn : 0u));
}

static void mesh_print_kind_detail(void) {
    printf("MESH AB kind detail (whole window):");
    mesh_print_kind("scenery", MESH_KIND_SCENERY);
    mesh_print_kind("pickups", MESH_KIND_PICKUP);
    mesh_print_kind("bots", MESH_KIND_BOT);
    printf("\n");
}

/* A CPERF window ended: print its counters and swap the mesh path for the next one. */
static void mesh_ab_window(void) {
    if (!mesh_of)
        return;
    printf("MESH AB: window %s, chunks by mesh %lu (%lu with a detail layer in reach),"
           " on the old path %lu (light %lu, pass %lu, header %lu, view %lu, room %lu,"
           " room for clipping %lu, refused %lu)\n",
           mesh_ab_off ? "OFF" : "ON", (unsigned long)mesh_stat_drawn,
           (unsigned long)mesh_stat_detail, (unsigned long)mesh_stat_old,
           (unsigned long)mesh_why[MESH_WHY_LIGHT],
           (unsigned long)mesh_why[MESH_WHY_PASS],
           (unsigned long)mesh_why[MESH_WHY_HEADER], (unsigned long)mesh_why[MESH_WHY_VIEW],
           (unsigned long)mesh_why[MESH_WHY_ROOM],
           (unsigned long)mesh_why[MESH_WHY_ROOM_CLIP],
           (unsigned long)mesh_why[MESH_WHY_REFUSED]);
    printf("MESH AB at: camera %.1f %.1f %.1f yaw %.0f deg, models drawn %lu (whole window)\n",
           (double)cam[0], (double)cam[1], (double)cam[2], (double)(yaw * MESH_DEG_PER_RAD),
           (unsigned long)mesh_stat_models);
    printf("MESH AB cull: sent %lu send vertices; sampled %lu, of which %lu face away"
           " (old path would drop about %lu%% of sent, back faces only, not out of view)\n",
           (unsigned long)mesh_stat_send, (unsigned long)mesh_stat_sample_send,
           (unsigned long)mesh_stat_sample_back,
           (unsigned long)(mesh_stat_sample_send ? 100ull * mesh_stat_sample_back
                                                   / mesh_stat_sample_send : 0ull));
    printf("MESH AB models by kind (whole window, both passes, ms / placements visited):"
           " scenery %lu / %lu, bots %lu / %lu, pickups %lu / %lu, vehicles %lu / %lu,"
           " other %lu / %lu\n",
           (unsigned long)(mesh_kind_us[MESH_KIND_SCENERY] / 1000u),
           (unsigned long)mesh_kind_n[MESH_KIND_SCENERY],
           (unsigned long)(mesh_kind_us[MESH_KIND_BOT] / 1000u),
           (unsigned long)mesh_kind_n[MESH_KIND_BOT],
           (unsigned long)(mesh_kind_us[MESH_KIND_PICKUP] / 1000u),
           (unsigned long)mesh_kind_n[MESH_KIND_PICKUP],
           (unsigned long)(mesh_kind_us[MESH_KIND_VEHICLE] / 1000u),
           (unsigned long)mesh_kind_n[MESH_KIND_VEHICLE],
           (unsigned long)(mesh_kind_us[MESH_KIND_OTHER] / 1000u),
           (unsigned long)mesh_kind_n[MESH_KIND_OTHER]);
    mesh_print_kind_detail();
    dce_memset(mesh_kind_us, 0, sizeof(mesh_kind_us));
    dce_memset(mesh_kind_drawn, 0, sizeof(mesh_kind_drawn));
    dce_memset(mesh_kind_xf, 0, sizeof(mesh_kind_xf));
    dce_memset(mesh_kind_sent, 0, sizeof(mesh_kind_sent));
    dce_memset(mesh_kind_n, 0, sizeof(mesh_kind_n));
    mesh_stat_send = mesh_stat_sample_send = mesh_stat_sample_back = 0;
    mesh_stat_drawn = mesh_stat_detail = mesh_stat_old = mesh_stat_models = 0;
    dce_memset(mesh_why, 0, sizeof(mesh_why));
    mesh_ab_off ^= 1u;
}
#endif

#else

static void mesh_frame(int arena) { (void)arena; }
static void mesh_ab_window(void) {}
#define mesh_note_model() ((void)0)
#define mesh_kind_tick(kind, bot) ((void)0)
#define mesh_kind_end() ((void)0)
#define mesh_draw_chunk(c, flash_d, header) 0

#endif

#endif
