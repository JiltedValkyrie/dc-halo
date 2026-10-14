/* a10 BSP viewer: CPU transform, PVR rasteriser. Formats are documented in tools/assets/convert_bsp.py and convert_bitmaps.py. */
#include <kos.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level.h"
#include "audio.h"
#include "sfx.h"
#include "vmu.h"

#define NEAR_Z 0.1f
#define FAR_Z 90.0f
#define XF_STRIDE 8                /* transformed vertex: x y z u v r g b */
#define LIST_VERTEX_BUDGET 30000   /* 32-byte vertices per list; the 2 MB vertex buffer is 1 MB per list */

/* The default PVR setup has no punch-through list and only a 512 KB vertex buffer (about 5k triangles). */
static const pvr_init_params_t level_pvr = {
    .opb_sizes = { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_0 },
    .vertex_buf_size = 2 * 1024 * 1024,
    .opb_overflow_count = 3,
    .vbuf_doublebuf_disabled = 1
};
static uint32_t verts_left;

typedef struct { float x, y, z, u, v, lu, lv; uint32_t argb; } bsp_vertex;
typedef struct { uint32_t shader; int16_t lightmap; uint16_t flags; uint32_t base; uint16_t kind, pad; } bsp_material;
typedef struct { uint32_t first_chunk, chunk_count, first_portal, portal_count; int16_t sky, fog, sound_env, bg_sound; uint32_t pad[2]; } bsp_cluster;
typedef struct {
    uint16_t cluster, material;
    uint32_t first_index, index_count, first_vertex, vertex_count;
    float lo[3], hi[3];
    uint32_t pad;
} bsp_chunk;
typedef struct { int16_t front, back; uint32_t first_vert, vert_count; float centroid[3]; uint32_t pad; } bsp_portal;
typedef struct {
    uint32_t tag, offset, size;
    uint16_t w, h, side;
    uint8_t fmt, flags, mips, data_index;
    uint8_t pad[10];
} pak_texture;

typedef struct {
    pvr_ptr_t mem;
    pvr_poly_hdr_t op, tr;
    int tried;
} gpu_texture;

static uint8_t *bsp;
static uint32_t counts[7], offsets[7];
static float start_pos[4];
static bsp_material *materials;
static bsp_cluster *clusters;
static bsp_chunk *chunks;
static bsp_vertex *vertices;
static uint16_t *indices;
static bsp_portal *portals;
static float cluster_lo[256][3], cluster_hi[256][3];

static FILE *pak;
static pak_texture *entries;
static uint32_t entry_count;
static gpu_texture *textures;          /* per pak entry */
static int *material_texture;   /* pak entry index, -1 none */
static float *xf;                       /* transformed chunk vertices: x y z u v */
static uint32_t max_chunk_vertices, max_part_vertices;
static uint8_t visible[256];

static float cam[3], yaw, pitch, focal = 320.0f / 0.70020753821f;   /* tan(35 degrees) horizontal half fov */
static float right_axis[3], up_axis[3], fwd_axis[3];
static float brightness = 1.0f;   /* multiplies baked vertex colours */
static int walk_mode = 0, show_stats = 1;
static uint32_t frame_triangles, visible_clusters;
static float fps_shown;
static int use_lighting = 1;   /* baked vertex colours (X toggles) */

static int read_at(FILE *f, uint32_t off, void *dst, size_t n) {
    return fseek(f, (long)off, SEEK_SET) == 0 && fread(dst, 1, n, f) == n;
}

static pvr_ptr_t upload_texture(const pak_texture *e) {
    void *tmp = memalign(32, (e->size + 31) & ~31u);
    if (!tmp)
        return NULL;
    pvr_ptr_t mem = NULL;
    if (read_at(pak, e->offset, tmp, e->size) && (mem = pvr_mem_malloc((e->size + 31) & ~31u)))
        pvr_txr_load(tmp, mem, (e->size + 31) & ~31u);
    free(tmp);
    return mem;
}

static uint32_t pvr_format(const pak_texture *e) {
    static const uint32_t colour[3] = { PVR_TXRFMT_ARGB1555, PVR_TXRFMT_RGB565, PVR_TXRFMT_ARGB4444 };
    uint32_t f = colour[e->fmt > 2 ? 2 : e->fmt];
    f |= (e->flags & 1) ? PVR_TXRFMT_TWIDDLED : PVR_TXRFMT_NONTWIDDLED;
    if (e->flags & 2)
        f |= PVR_TXRFMT_VQ_ENABLE;
    return f;
}

static void make_headers(gpu_texture *t, const pak_texture *e) {
    pvr_poly_cxt_t c;
    int filter = PVR_FILTER_BILINEAR;
    uint32_t fmt = pvr_format(e);
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, fmt, e->side, e->side, t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(&t->op, &c);
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt, e->side, e->side, t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(&t->tr, &c);
}

static int find_entry(uint32_t tag, int data_index) {
    for (uint32_t i = 0; i < entry_count; i++)
        if (entries[i].tag == tag && entries[i].data_index == data_index)
            return (int)i;
    return -1;
}

static gpu_texture *texture_for(int entry) {
    if (entry < 0)
        return NULL;
    gpu_texture *t = &textures[entry];
    if (!t->tried) {
        t->tried = 1;
        t->mem = upload_texture(&entries[entry]);
        if (t->mem)
            make_headers(t, &entries[entry]);
    }
    return t->mem ? t : NULL;
}

static void load_models(const char *name);

static int load_assets(const char *name) {
    char path[96];
    snprintf(path, sizeof(path), "/cd/a10/bsp/%s.dcb", name);
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bsp = memalign(32, (size_t)n);
    if (!bsp || fread(bsp, 1, (size_t)n, f) != (size_t)n || memcmp(bsp, "DCBS", 4) || *(uint32_t *)(bsp + 4) != 2) {
        fclose(f);
        return -1;
    }
    fclose(f);
    memcpy(counts, bsp + 8, sizeof(counts));
    memcpy(offsets, bsp + 64, sizeof(offsets));
    memcpy(start_pos, bsp + 92, sizeof(start_pos));
    materials = (bsp_material *)(bsp + offsets[0]);
    clusters = (bsp_cluster *)(bsp + offsets[1]);
    chunks = (bsp_chunk *)(bsp + offsets[2]);
    vertices = (bsp_vertex *)(bsp + offsets[3]);
    indices = (uint16_t *)(bsp + offsets[4]);
    portals = (bsp_portal *)(bsp + offsets[5]);
    if (counts[1] > 256)
        return -1;

    pak = fopen("/cd/a10/bitmaps.pak", "rb");
    uint32_t head[2];
    if (!pak || !read_at(pak, 0, head, 8) || memcmp(head, "DCBM", 4))
        return -1;
    entry_count = head[1];
    entries = malloc(entry_count * sizeof(pak_texture));
    textures = calloc(entry_count, sizeof(gpu_texture));
    if (!entries || !textures || !read_at(pak, 8, entries, entry_count * sizeof(pak_texture)))
        return -1;

    material_texture = malloc(counts[0] * sizeof(int));
    for (uint32_t i = 0; i < counts[0]; i++) {
        material_texture[i] = materials[i].base == 0xFFFFFFFFu ? -1 : find_entry(materials[i].base, 0);
    }
    for (uint32_t c = 0; c < counts[1]; c++) {
        for (int k = 0; k < 3; k++) { cluster_lo[c][k] = 1e30f; cluster_hi[c][k] = -1e30f; }
    }
    for (uint32_t i = 0; i < counts[2]; i++) {
        if (chunks[i].vertex_count > max_chunk_vertices)
            max_chunk_vertices = chunks[i].vertex_count;
        if (chunks[i].cluster >= counts[1])
            continue;
        for (int k = 0; k < 3; k++) {
            if (chunks[i].lo[k] < cluster_lo[chunks[i].cluster][k]) cluster_lo[chunks[i].cluster][k] = chunks[i].lo[k];
            if (chunks[i].hi[k] > cluster_hi[chunks[i].cluster][k]) cluster_hi[chunks[i].cluster][k] = chunks[i].hi[k];
        }
    }
    load_models(name);
    if (max_part_vertices > max_chunk_vertices)
        max_chunk_vertices = max_part_vertices;
    xf = malloc((size_t)max_chunk_vertices * XF_STRIDE * sizeof(float));
    return xf ? 0 : -1;
}

static void unload_models(void);

static void unload_assets(void) {
    unload_models();
    if (textures)
        for (uint32_t i = 0; i < entry_count; i++)
            if (textures[i].mem)
                pvr_mem_free(textures[i].mem);
    if (pak)
        fclose(pak);
    free(bsp); free(entries); free(textures); free(material_texture); free(xf);
    bsp = NULL; entries = NULL; textures = NULL; material_texture = NULL; xf = NULL;
    pak = NULL; max_chunk_vertices = max_part_vertices = 0;
}

/* Which clusters to draw: the cluster containing the camera plus whatever portals reach within three hops
 * (no BSP node walk at runtime; cluster bounds from the chunks stand in for the leaf lookup). */
static void compute_visibility(void) {
    int home = -1;
    float best = 1e30f;
    for (uint32_t c = 0; c < counts[1]; c++) {
        int inside = 1;
        float vol = 1;
        for (int k = 0; k < 3; k++) {
            if (cam[k] < cluster_lo[c][k] || cam[k] > cluster_hi[c][k]) { inside = 0; break; }
            vol *= cluster_hi[c][k] - cluster_lo[c][k] + 0.01f;
        }
        if (inside && vol < best) { best = vol; home = (int)c; }
    }
    memset(visible, 0, sizeof(visible));
    if (home < 0) {
        for (uint32_t c = 0; c < counts[1]; c++) visible[c] = 1;
        return;
    }
    visible[home] = 1;
    for (int hop = 0; hop < 3; hop++) {
        uint8_t next[256];
        memcpy(next, visible, sizeof(next));
        for (uint32_t p = 0; p < counts[5]; p++) {
            int a = portals[p].front, b = portals[p].back;
            if (a < 0 || b < 0 || a >= 256 || b >= 256)
                continue;
            if (visible[a]) next[b] = 1;
            if (visible[b]) next[a] = 1;
        }
        memcpy(visible, next, sizeof(visible));
    }
}

static int chunk_in_view(const bsp_chunk *c) {
    /* View-space bounds of the AABB corners against near/far and the four side planes. */
    int out[6] = { 0 };
    for (int i = 0; i < 8; i++) {
        float p[3] = { (i & 1 ? c->hi[0] : c->lo[0]) - cam[0], (i & 2 ? c->hi[1] : c->lo[1]) - cam[1], (i & 4 ? c->hi[2] : c->lo[2]) - cam[2] };
        float x = p[0] * right_axis[0] + p[1] * right_axis[1] + p[2] * right_axis[2];
        float y = p[0] * up_axis[0] + p[1] * up_axis[1] + p[2] * up_axis[2];
        float z = p[0] * fwd_axis[0] + p[1] * fwd_axis[1] + p[2] * fwd_axis[2];
        float limit_x = z * (320.0f / focal), limit_y = z * (240.0f / focal);
        out[0] += z < NEAR_Z; out[1] += z > FAR_Z;
        out[2] += x < -limit_x; out[3] += x > limit_x;
        out[4] += y < -limit_y; out[5] += y > limit_y;
    }
    for (int k = 0; k < 6; k++)
        if (out[k] == 8)
            return 0;
    return 1;
}

static uint32_t pack_color(const float *v) {
    float r = v[5] > 1 ? 1 : v[5], g = v[6] > 1 ? 1 : v[6], b = v[7] > 1 ? 1 : v[7];
    return 0xff000000u | ((uint32_t)(r * 255.0f) << 16) | ((uint32_t)(g * 255.0f) << 8) | (uint32_t)(b * 255.0f);
}

static void emit(const float *a, const float *b, const float *c) {
    const float *v[3] = { a, b, c };
    pvr_vertex_t out;
    out.oargb = 0;
    for (int i = 0; i < 3; i++) {
        float inv = 1.0f / v[i][2];
        out.flags = i == 2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out.argb = pack_color(v[i]);
        out.x = 320.0f + v[i][0] * inv * focal;
        out.y = 240.0f - v[i][1] * inv * focal;
        out.z = inv;
        out.u = v[i][3];
        out.v = v[i][4];
        pvr_prim(&out, sizeof(out));
    }
    verts_left = verts_left > 3 ? verts_left - 3 : 0;
    frame_triangles++;
}

static void clip_emit(const float *p0, const float *p1, const float *p2) {
    const float *in[3] = { p0, p1, p2 };
    float poly[4][XF_STRIDE];
    int count = 0;
    const float *last = in[2];
    for (int j = 0; j < 3; j++) {
        const float *cur = in[j];
        int last_in = last[2] >= NEAR_Z, cur_in = cur[2] >= NEAR_Z;
        if (last_in != cur_in) {
            float t = (NEAR_Z - last[2]) / (cur[2] - last[2]);
            for (int k = 0; k < XF_STRIDE; k++)
                poly[count][k] = last[k] + (cur[k] - last[k]) * t;
            poly[count][2] = NEAR_Z;
            count++;
        }
        if (cur_in)
            memcpy(poly[count++], cur, XF_STRIDE * sizeof(float));
        last = cur;
    }
    if (count >= 3)
        emit(poly[0], poly[1], poly[2]);
    if (count == 4)
        emit(poly[0], poly[2], poly[3]);
}

/* Transform one chunk into view space and submit its triangles; vertex colour = baked lighting. */
static void draw_chunk(const bsp_chunk *c) {
    const bsp_vertex *src = &vertices[c->first_vertex];
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        float p[3] = { src[i].x - cam[0], src[i].y - cam[1], src[i].z - cam[2] };
        float *o = &xf[i * XF_STRIDE];
        o[0] = p[0] * right_axis[0] + p[1] * right_axis[1] + p[2] * right_axis[2];
        o[1] = p[0] * up_axis[0] + p[1] * up_axis[1] + p[2] * up_axis[2];
        o[2] = p[0] * fwd_axis[0] + p[1] * fwd_axis[1] + p[2] * fwd_axis[2];
        o[3] = src[i].u;
        o[4] = src[i].v;
        if (use_lighting) {
            o[5] = ((src[i].argb >> 16) & 255) * (brightness / 255.0f);
            o[6] = ((src[i].argb >> 8) & 255) * (brightness / 255.0f);
            o[7] = (src[i].argb & 255) * (brightness / 255.0f);
        } else {
            o[5] = o[6] = o[7] = 1.0f;
        }
    }
    const uint16_t *idx = &indices[c->first_index];
    for (uint32_t i = 0; i + 2 < c->index_count && verts_left > 6; i += 3) {
        const float *a = &xf[idx[i] * XF_STRIDE], *b = &xf[idx[i + 1] * XF_STRIDE], *d = &xf[idx[i + 2] * XF_STRIDE];
        if (a[2] < NEAR_Z && b[2] < NEAR_Z && d[2] < NEAR_Z)
            continue;
        if (a[2] > FAR_Z && b[2] > FAR_Z && d[2] > FAR_Z)
            continue;
        clip_emit(a, b, d);
    }
}

static void set_camera(void) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    fwd_axis[0] = cp * cy; fwd_axis[1] = cp * sy; fwd_axis[2] = sp;
    right_axis[0] = sy; right_axis[1] = -cy; right_axis[2] = 0;
    up_axis[0] = -sp * cy; up_axis[1] = -sp * sy; up_axis[2] = cp;
}


/* ---- placed models, rest pose (tools/assets/convert_models.py, convert_placements.py) ---- */
#define MODEL_FAR 40.0f
#define MODEL_LOD_NEAR 14.0f

typedef struct {
    uint8_t *data;
    uint16_t nodes, markers, regions, perms, shaders, geoms, parts;
    uint32_t off[9];            /* nodes, regions, perms, markers, shaders, geoms, parts, vertices, indices */
    float uscale, vscale, radius;
    int *tex;                   /* pak entry per shader, -1 none */
    uint8_t *kind;              /* per shader: 0 opaque, else blended */
} model_t;
typedef struct { uint16_t model; float pos[3], r[9]; } placement_t;

static model_t *models;
static uint32_t model_count;
static placement_t *placements;
static uint32_t placement_count;

static void unload_models(void) {
    for (uint32_t i = 0; i < model_count; i++) {
        free(models[i].data); free(models[i].tex); free(models[i].kind);
    }
    free(models); free(placements);
    models = NULL; placements = NULL; model_count = placement_count = 0;
}

static void rotation(float yaw, float pitch, float roll, float *r) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    /* Rz(yaw) * Ry(pitch) * Rx(roll) */
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

static int load_model(model_t *m, FILE *pakf, uint32_t offset, uint32_t size) {
    m->data = memalign(32, (size + 31) & ~31u);
    if (!m->data || !read_at(pakf, offset, m->data, size) || memcmp(m->data, "DCMD", 4))
        return -1;
    const uint8_t *d = m->data;
    uint16_t h[8];
    memcpy(h, d + 4, sizeof(h));
    m->nodes = h[0]; m->markers = h[1]; m->regions = h[2]; m->perms = h[3]; m->shaders = h[4]; m->geoms = h[5]; m->parts = h[6];
    uint32_t vcount;
    memcpy(&vcount, d + 20, 4);
    memcpy(&m->uscale, d + 28, 4);
    memcpy(&m->vscale, d + 32, 4);
    memcpy(m->off, d + 36, sizeof(m->off));
    m->tex = malloc((m->shaders ? m->shaders : 1) * sizeof(int));
    m->kind = calloc(m->shaders ? m->shaders : 1, 1);
    if (!m->tex || !m->kind)
        return -1;
    for (unsigned i = 0; i < m->shaders; i++) {
        const uint8_t *sh = d + m->off[4] + i * 16;
        uint16_t kind;
        uint32_t base;
        memcpy(&kind, sh + 6, 2);
        memcpy(&base, sh + 8, 4);
        m->kind[i] = kind != 0;
        m->tex[i] = base == 0xFFFFFFFFu ? -1 : find_entry(base, 0);
    }
    m->radius = 0.1f;
    for (uint32_t i = 0; i < vcount; i++) {
        const float *v = (const float *)(d + m->off[7] + i * 24);
        float r = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (r > m->radius) m->radius = r;
    }
    for (unsigned g = 0; g < m->parts; g++) {
        uint32_t n;
        memcpy(&n, d + m->off[6] + g * 40 + 8, 4);
        if (n > max_part_vertices) max_part_vertices = n;
    }
    return 0;
}

static void load_models(const char *name) {
    char path[96];
    snprintf(path, sizeof(path), "/cd/a10/bsp/%s.pl", name);
    FILE *pl = fopen(path, "rb");
    FILE *pakf = fopen("/cd/a10/models.pak", "rb");
    uint32_t head[2], pak_head[2];
    if (!pl || !pakf || !read_at(pl, 0, head, 8) || memcmp(head, "DCPL", 4) ||
        !read_at(pakf, 0, pak_head, 8) || memcmp(pak_head, "DCMP", 4) || head[1] > 4096 || pak_head[1] > 1024)
        goto done;
    uint32_t pcount = head[1], mcount = pak_head[1];
    uint8_t *rows = malloc(pcount * 32 + 1);
    uint32_t *table = malloc(mcount * 12 + 4);
    models = calloc(mcount ? mcount : 1, sizeof(model_t));
    placements = calloc(pcount ? pcount : 1, sizeof(placement_t));
    int16_t *loaded_as = malloc((mcount ? mcount : 1) * sizeof(int16_t));   /* pak slot -> models[] index */
    if (!rows || !table || !models || !placements || !loaded_as || !read_at(pl, 8, rows, pcount * 32) ||
        !read_at(pakf, 8, table, mcount * 12))
        goto fail;
    for (uint32_t i = 0; i < mcount; i++) loaded_as[i] = -1;
    for (uint32_t i = 0; i < pcount; i++) {
        const uint8_t *r = rows + i * 32;
        uint32_t tag;
        float f[6];
        memcpy(&tag, r, 4);
        memcpy(f, r + 4, sizeof(f));
        uint32_t slot = mcount;
        for (uint32_t k = 0; k < mcount; k++)
            if (table[k * 3] == tag) { slot = k; break; }
        if (slot == mcount)
            continue;
        if (loaded_as[slot] < 0) {
            if (load_model(&models[model_count], pakf, table[slot * 3 + 1], table[slot * 3 + 2]) < 0) {
                free(models[model_count].data); free(models[model_count].tex); free(models[model_count].kind);
                memset(&models[model_count], 0, sizeof(model_t));
                continue;
            }
            loaded_as[slot] = (int16_t)model_count++;
        }
        placement_t *p = &placements[placement_count++];
        p->model = (uint16_t)loaded_as[slot];
        memcpy(p->pos, f, 12);
        rotation(f[3], f[4], f[5], p->r);
    }
fail:
    free(rows); free(table); free(loaded_as);
done:
    if (pl) fclose(pl);
    if (pakf) fclose(pakf);
}

static void draw_part(const model_t *m, const placement_t *pl, const uint8_t *part, int use_nrm) {
    uint32_t first_vertex, vertex_count, first_index, index_count;
    memcpy(&first_vertex, part + 4, 4);
    memcpy(&vertex_count, part + 8, 4);
    memcpy(&first_index, part + 12, 4);
    memcpy(&index_count, part + 16, 4);
    static const float light[3] = { -0.30f, -0.40f, 0.86f };
    const uint8_t *src = m->data + m->off[7] + first_vertex * 24;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const float *v = (const float *)(src + i * 24);
        const int8_t *n = (const int8_t *)(src + i * 24 + 12);
        const int16_t *uv = (const int16_t *)(src + i * 24 + 16);
        float wx = pl->r[0] * v[0] + pl->r[1] * v[1] + pl->r[2] * v[2] + pl->pos[0] - cam[0];
        float wy = pl->r[3] * v[0] + pl->r[4] * v[1] + pl->r[5] * v[2] + pl->pos[1] - cam[1];
        float wz = pl->r[6] * v[0] + pl->r[7] * v[1] + pl->r[8] * v[2] + pl->pos[2] - cam[2];
        float *o = &xf[i * XF_STRIDE];
        o[0] = wx * right_axis[0] + wy * right_axis[1] + wz * right_axis[2];
        o[1] = wx * up_axis[0] + wy * up_axis[1] + wz * up_axis[2];
        o[2] = wx * fwd_axis[0] + wy * fwd_axis[1] + wz * fwd_axis[2];
        o[3] = uv[0] * (m->uscale / 32767.0f);
        o[4] = uv[1] * (m->vscale / 32767.0f);
        float shade = 1.0f;
        if (use_nrm) {
            float nx = n[0] / 127.0f, ny = n[1] / 127.0f, nz = n[2] / 127.0f;
            float lx = pl->r[0] * nx + pl->r[1] * ny + pl->r[2] * nz;
            float ly = pl->r[3] * nx + pl->r[4] * ny + pl->r[5] * nz;
            float lz = pl->r[6] * nx + pl->r[7] * ny + pl->r[8] * nz;
            float d = lx * light[0] + ly * light[1] + lz * light[2];
            shade = (0.45f + 0.55f * (d > 0 ? d : 0)) * brightness;
        }
        o[5] = o[6] = o[7] = shade;
    }
    const uint16_t *idx = (const uint16_t *)(m->data + m->off[8]) + first_index;
    for (uint32_t i = 0; i + 2 < index_count && verts_left > 6; i += 3) {
        if (idx[i] >= vertex_count || idx[i + 1] >= vertex_count || idx[i + 2] >= vertex_count)
            continue;
        const float *a = &xf[idx[i] * XF_STRIDE], *b = &xf[idx[i + 1] * XF_STRIDE], *d = &xf[idx[i + 2] * XF_STRIDE];
        if (a[2] < NEAR_Z && b[2] < NEAR_Z && d[2] < NEAR_Z)
            continue;
        clip_emit(a, b, d);
    }
}

static void draw_models(int translucent) {
    for (uint32_t k = 0; k < placement_count && verts_left > 60; k++) {
        const placement_t *pl = &placements[k];
        const model_t *m = &models[pl->model];
        float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], dz = pl->pos[2] - cam[2];
        float dist2 = dx * dx + dy * dy + dz * dz;
        if (dist2 > MODEL_FAR * MODEL_FAR)
            continue;
        float z = dx * fwd_axis[0] + dy * fwd_axis[1] + dz * fwd_axis[2];
        float x = dx * right_axis[0] + dy * right_axis[1] + dz * right_axis[2];
        float y = dx * up_axis[0] + dy * up_axis[1] + dz * up_axis[2];
        float rad = m->radius;
        if (z < -rad || (x > (z + rad) * (320.0f / focal) + rad) || (x < -(z + rad) * (320.0f / focal) - rad) ||
            (y > (z + rad) * (240.0f / focal) + rad) || (y < -(z + rad) * (240.0f / focal) - rad))
            continue;
        int lod = dist2 < MODEL_LOD_NEAR * MODEL_LOD_NEAR ? 0 : 1;
        for (unsigned r = 0; r < m->regions; r++) {
            uint16_t first_perm, perm_count;
            memcpy(&first_perm, m->data + m->off[1] + r * 40 + 32, 2);
            memcpy(&perm_count, m->data + m->off[1] + r * 40 + 34, 2);
            if (!perm_count || first_perm >= m->perms)
                continue;
            int16_t geom[2];
            memcpy(geom, m->data + m->off[2] + first_perm * 48 + 32, 4);
            int16_t g = geom[lod] >= 0 ? geom[lod] : geom[1 - lod];
            if (g < 0 || g >= m->geoms)
                continue;
            uint16_t first_part, part_count;
            memcpy(&first_part, m->data + m->off[5] + g * 8, 2);
            memcpy(&part_count, m->data + m->off[5] + g * 8 + 2, 2);
            for (unsigned q = 0; q < part_count && first_part + q < m->parts; q++) {
                const uint8_t *part = m->data + m->off[6] + (first_part + q) * 40;
                int16_t shader;
                memcpy(&shader, part, 2);
                if (shader < 0 || shader >= m->shaders || (m->kind[shader] != 0) != translucent)
                    continue;
                gpu_texture *t = texture_for(m->tex[shader]);
                if (!t)
                    continue;
                pvr_prim(translucent ? &t->tr : &t->op, sizeof(t->op));
                draw_part(m, pl, part, use_lighting);
            }
        }
    }
}

/* list 0: opaque, 1: alpha (kind 1, and kind 3 alpha-tested drawn blended: no punch-through list in this PVR setup) */
static void draw_list(int translucent) {
    verts_left = LIST_VERTEX_BUDGET;
    for (uint32_t i = 0; i < counts[2]; i++) {
        const bsp_chunk *c = &chunks[i];
        if (!visible[c->cluster] || (materials[c->material].kind != 0) != translucent || !chunk_in_view(c))
            continue;
        gpu_texture *t = texture_for(material_texture[c->material]);
        if (!t)
            continue;
        pvr_prim(translucent ? &t->tr : &t->op, sizeof(t->op));
        draw_chunk(c);
    }
    draw_models(translucent);
}

/* ---- on-screen stats: seven-segment digits from flat quads (no font texture needed) ---- */
static pvr_poly_hdr_t flat_header;

static void rect(float x, float y, float w, float h, uint32_t argb) {
    pvr_vertex_t v = { 0 };
    v.argb = argb;
    v.z = 1000.0f;
    pvr_prim(&flat_header, sizeof(flat_header));
    v.flags = PVR_CMD_VERTEX; v.x = x; v.y = y; pvr_prim(&v, sizeof(v));
    v.x = x + w; pvr_prim(&v, sizeof(v));
    v.x = x; v.y = y + h; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = x + w; pvr_prim(&v, sizeof(v));
}

static void digit(float x, float y, int d, uint32_t argb) {
    /* bit order a..g = top, upper right, lower right, bottom, lower left, upper left, middle */
    static const uint8_t m[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    const float w = 10, h = 18, t = 2;
    uint8_t b = m[d];
    if (b & 1)  rect(x, y, w, t, argb);
    if (b & 2)  rect(x + w - t, y, t, h / 2, argb);
    if (b & 4)  rect(x + w - t, y + h / 2, t, h / 2, argb);
    if (b & 8)  rect(x, y + h - t, w, t, argb);
    if (b & 16) rect(x, y + h / 2, t, h / 2, argb);
    if (b & 32) rect(x, y, t, h / 2, argb);
    if (b & 64) rect(x, y + h / 2 - t / 2, w, t, argb);
}

static void number(float x, float y, unsigned value, int width, uint32_t argb) {
    for (int i = width - 1; i >= 0; i--) {
        digit(x + i * 14, y, value % 10, argb);
        value /= 10;
    }
}

static void draw_stats(void) {
    rect(8, 8, 150, 90, 0x90000000);
    rect(14, 88, 134.0f * sfx_resident_bytes() / SFX_BUDGET_BYTES, 4, 0xffff8040);   /* AICA RAM used by effects */
    number(14, 14, (unsigned)(fps_shown + 0.5f), 2, 0xffffffff);          /* fps */
    number(14, 38, frame_triangles, 5, 0xff80ff80);                       /* triangles submitted */
    number(14, 62, visible_clusters, 2, 0xff80c0ff);                      /* clusters drawn */
    number(100, 62, (unsigned)(brightness * 10 + 0.5f), 2, 0xffffc060);   /* brightness x10 */
    rect(100, 14, 12, 18, walk_mode ? 0xff40ff40 : 0xffff4040);           /* green = walk, red = fly */
}

/* Highest surface below zmax under (x, y) among the visible chunks, or -1e30. The decimated render triangles stand in
 * for collision (the real collision BSP is in tags.pak but is not used yet). */
static float floor_below(float x, float y, float zmax) {
    float best = -1e30f;
    for (uint32_t i = 0; i < counts[2]; i++) {
        const bsp_chunk *c = &chunks[i];
        if (!visible[c->cluster] || x < c->lo[0] || x > c->hi[0] || y < c->lo[1] || y > c->hi[1] || c->lo[2] > zmax)
            continue;
        const bsp_vertex *v = &vertices[c->first_vertex];
        const uint16_t *idx = &indices[c->first_index];
        for (uint32_t k = 0; k + 2 < c->index_count; k += 3) {
            const bsp_vertex *a = &v[idx[k]], *b = &v[idx[k + 1]], *d = &v[idx[k + 2]];
            float den = (b->y - d->y) * (a->x - d->x) + (d->x - b->x) * (a->y - d->y);
            if (fabsf(den) < 1e-8f)
                continue;
            float l0 = ((b->y - d->y) * (x - d->x) + (d->x - b->x) * (y - d->y)) / den;
            float l1 = ((d->y - a->y) * (x - d->x) + (a->x - d->x) * (y - d->y)) / den;
            if (l0 < 0 || l1 < 0 || l0 + l1 > 1)
                continue;
            float z = l0 * a->z + l1 * b->z + (1 - l0 - l1) * d->z;
            if (z <= zmax && z > best)
                best = z;
        }
    }
    return best;
}

static void render(void) {
    set_camera();
    compute_visibility();
    visible_clusters = 0;
    for (uint32_t c = 0; c < counts[1]; c++)
        visible_clusters += visible[c];
    frame_triangles = 0;
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    draw_list(0);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    draw_list(1);
    if (show_stats)
        draw_stats();
    pvr_list_finish();
    pvr_scene_finish();
}

static float deadzone(int v) {
    float f = v / 128.0f;
    return fabsf(f) < 0.15f ? 0 : f;
}

int level_view(const char *name) {
    pvr_shutdown();
    pvr_init(&level_pvr);
    {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&flat_header, &c);
    }
    if (load_assets(name) < 0) {
        unload_assets();
        pvr_shutdown();
        pvr_init_defaults();
        return -1;
    }
    vmu_icon_show();
    cam[0] = start_pos[0]; cam[1] = start_pos[1]; cam[2] = start_pos[2];
    yaw = start_pos[3]; pitch = 0;
    if (sfx_init() == 0)   /* missing sfx files just mean silence */
        sfx_enter_area(name);
    uint64_t last = timer_ms_gettime64();
    unsigned previous = 0;
    uint32_t debug_rng = 7;
    float fall_speed = 0, fps_acc = 0;
    int fps_frames = 0;
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? maple_dev_status(dev) : NULL;
        uint64_t now = timer_ms_gettime64();
        float dt = (now - last) * 0.001f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        fps_acc += dt; fps_frames++;
        if (fps_acc >= 0.5f) { fps_shown = fps_frames / fps_acc; fps_acc = 0; fps_frames = 0; }
        if (st) {
            if ((st->buttons & CONT_START) && !(previous & CONT_START))
                break;
            if ((st->buttons & CONT_X) && !(previous & CONT_X))
                use_lighting ^= 1;
            if ((st->buttons & CONT_Y) && !(previous & CONT_Y))
                walk_mode ^= 1;
            if (st->rtrig > 64) {   /* right trigger + D-pad: up/down brightness, left toggles the stats box, A plays a random effect */
                if ((st->buttons & CONT_A) && !(previous & CONT_A) && sfx_entry_count()) {
                    debug_rng = debug_rng * 1664525u + 1013904223u;
                    sfx_play_entry((debug_rng >> 8) % sfx_entry_count(), 200, 128);
                }
                if (st->buttons & CONT_DPAD_UP) brightness += 0.6f * dt;
                if (st->buttons & CONT_DPAD_DOWN) brightness -= 0.6f * dt;
                if (brightness < 0.3f) brightness = 0.3f;
                if (brightness > 3.0f) brightness = 3.0f;
                if ((st->buttons & CONT_DPAD_LEFT) && !(previous & CONT_DPAD_LEFT)) show_stats ^= 1;
            }
            float speed = (st->ltrig > 64 ? 12.0f : 3.0f) * dt;   /* world units / s: 1 wu is ~3 m */
            float turn = -deadzone(st->joyx) * 1.8f * dt;
            yaw += turn;
            if (st->rtrig <= 64) {
                if (st->buttons & CONT_DPAD_LEFT) yaw += 1.8f * dt;
                if (st->buttons & CONT_DPAD_RIGHT) yaw -= 1.8f * dt;
                if (st->buttons & CONT_DPAD_UP) pitch += 1.0f * dt;
                if (st->buttons & CONT_DPAD_DOWN) pitch -= 1.0f * dt;
            }
            if (pitch > 1.4f) pitch = 1.4f;
            if (pitch < -1.4f) pitch = -1.4f;
            float fwd = -deadzone(st->joyy) * speed;
            float lift = st->rtrig > 64 ? 0 : ((st->buttons & CONT_A) ? 1 : 0) - ((st->buttons & CONT_B) ? 1 : 0);
            set_camera();
            if (walk_mode) {
                /* eye 0.55 wu (~1.7 m) above the highest floor under the camera; falls at ~9.8 m/s^2 (3.2 wu/s^2) */
                float flat = sqrtf(fwd_axis[0] * fwd_axis[0] + fwd_axis[1] * fwd_axis[1]);
                if (flat > 0.01f) {
                    cam[0] += fwd_axis[0] / flat * fwd;
                    cam[1] += fwd_axis[1] / flat * fwd;
                }
                float floor_z = floor_below(cam[0], cam[1], cam[2] + 0.3f);
                if (floor_z > -1e29f) {
                    float target = floor_z + 0.55f;
                    fall_speed = cam[2] > target + 0.02f ? fall_speed + 3.2f * dt : 0;
                    cam[2] -= fall_speed * dt;
                    if (cam[2] < target) cam[2] = target;   /* also steps up stairs and ramps */
                }
            } else {
                for (int k = 0; k < 3; k++)
                    cam[k] += fwd_axis[k] * fwd;
                cam[2] += lift * speed;
                fall_speed = 0;
            }
            previous = st->buttons;
        }
        audio_poll();
        render();
    }
    pvr_wait_ready();
    vmu_icon_clear();
    sfx_shutdown();
    unload_assets();
    pvr_shutdown();
    pvr_init_defaults();
    return 0;
}
