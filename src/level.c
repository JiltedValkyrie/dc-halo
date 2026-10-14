/* a10 BSP viewer: CPU transform, PVR rasteriser. Formats are documented in tools/assets/convert_bsp.py and convert_bitmaps.py. */
#include <kos.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level.h"
#include "audio.h"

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
static uint32_t max_chunk_vertices;
static uint8_t visible[256];

static float cam[3], yaw, pitch, focal = 320.0f / 0.70020753821f;   /* tan(35 degrees) horizontal half fov */
static float right_axis[3], up_axis[3], fwd_axis[3];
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
    xf = malloc((size_t)max_chunk_vertices * XF_STRIDE * sizeof(float));
    return xf ? 0 : -1;
}

static void unload_assets(void) {
    if (textures)
        for (uint32_t i = 0; i < entry_count; i++)
            if (textures[i].mem)
                pvr_mem_free(textures[i].mem);
    if (pak)
        fclose(pak);
    free(bsp); free(entries); free(textures); free(material_texture); free(xf);
    bsp = NULL; entries = NULL; textures = NULL; material_texture = NULL; xf = NULL;
    pak = NULL; max_chunk_vertices = 0;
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
            o[5] = ((src[i].argb >> 16) & 255) * (1.0f / 255.0f);
            o[6] = ((src[i].argb >> 8) & 255) * (1.0f / 255.0f);
            o[7] = (src[i].argb & 255) * (1.0f / 255.0f);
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
}

static void render(void) {
    set_camera();
    compute_visibility();
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    draw_list(0);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    draw_list(1);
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
    if (load_assets(name) < 0) {
        unload_assets();
        pvr_shutdown();
        pvr_init_defaults();
        return -1;
    }
    cam[0] = start_pos[0]; cam[1] = start_pos[1]; cam[2] = start_pos[2];
    yaw = start_pos[3]; pitch = 0;
    uint64_t last = timer_ms_gettime64();
    unsigned previous = 0;
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? maple_dev_status(dev) : NULL;
        uint64_t now = timer_ms_gettime64();
        float dt = (now - last) * 0.001f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (st) {
            if ((st->buttons & CONT_START) && !(previous & CONT_START))
                break;
            if ((st->buttons & CONT_X) && !(previous & CONT_X))
                use_lighting ^= 1;
            float speed = (st->ltrig > 64 ? 12.0f : 3.0f) * dt;   /* world units / s: 1 wu is ~3 m */
            float turn = -deadzone(st->joyx) * 1.8f * dt;
            yaw += turn;
            if (st->buttons & CONT_DPAD_LEFT) yaw += 1.8f * dt;
            if (st->buttons & CONT_DPAD_RIGHT) yaw -= 1.8f * dt;
            if (st->buttons & CONT_DPAD_UP) pitch += 1.0f * dt;
            if (st->buttons & CONT_DPAD_DOWN) pitch -= 1.0f * dt;
            if (pitch > 1.4f) pitch = 1.4f;
            if (pitch < -1.4f) pitch = -1.4f;
            float fwd = -deadzone(st->joyy) * speed;
            float lift = ((st->buttons & CONT_A) ? 1 : 0) - ((st->buttons & CONT_B) ? 1 : 0);
            set_camera();
            for (int k = 0; k < 3; k++)
                cam[k] += fwd_axis[k] * fwd;
            cam[2] += lift * speed;
            previous = st->buttons;
        }
        audio_poll();
        render();
    }
    pvr_wait_ready();
    unload_assets();
    pvr_shutdown();
    pvr_init_defaults();
    return 0;
}
