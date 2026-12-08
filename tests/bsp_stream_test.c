/* BSP vertex-pipeline differential driver (host). Driven by tests/test_bsp_stream.py, which builds it twice: the generated LEVEL_PART holds
 * the functions it extracted from OLD (git HEAD) or NEW (the working tree) src/level.c. Nothing here is Dreamcast code: the TA is the stub in
 * bsp_stream_funcs/shim.h that hashes (or dumps) every 32 byte word the engine would send.
 *
 * What a frame is: pose + camera/screen constants + lighting/fog/budget switches picked by a seeded RNG (identical for OLD and NEW),
 * then the same sequence render_world/draw_list run for the BSP: build_chunk_order, the opaque list (kind 0), the translucent list
 * (kinds 1..5, water/surf/glass rows when env rows are on), the detail pass (ab / 2ab / bump layers). Per phase it prints the byte count and a
 * 128 bit hash of the stream; --dump-frame writes the raw stream so the python side can show the first differing vertex.
 *
 * usage: bsp_stream_test <bsp path without extension> [--seed N] [--frames N] [--first N] [--dump-frame N file] [--bench REPS] [--only PHASE]
 * output (text): "F <i> <cfg...>", "P <phase> <bytes> <hash of all words> <vertex word bytes> <hash of the vertex words only>", "S xf=.. vtx=.. tri=.. left=.. clip=.. order=..", "E" (end of frame). */
#include "bsp_stream_funcs/shim.h"
#include LEVEL_PART
#ifdef HOOK_FILE
#include HOOK_FILE
#else
static void hook_setup(void) {}   /* once after the BSP is loaded: allocate whatever the NEW code keeps besides xf / xf_out / xf_argb */
static void hook_frame(void) {}   /* every frame after the camera and screen constants are set, before build_chunk_order */
#endif
#ifdef _WIN32
#include <windows.h>
static double now_us(void) { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1e6 / (double)f.QuadPart; }
#else
#include <time.h>
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec * 1e-3; }
#endif

/* ---- the TA stub ---- */
uint8_t *bsp_stream;
size_t bsp_stream_len, bsp_stream_cap;
uint32_t bsp_stream_hash_a, bsp_stream_hash_b;
uint64_t bsp_stream_hash64;
static uint64_t hash_a = 0xcbf29ce484222325ull, hash_b = 0x9e3779b97f4a7c15ull;
static uint64_t vhash_a = 0xcbf29ce484222325ull, vhash_b = 0x9e3779b97f4a7c15ull;   /* the same over the vertex words only (flags >> 29 == 7) */
static size_t phase_bytes, phase_vbytes;
static int keep_stream, bench_mode;
static uint8_t bench_ring[32 * 256];
static unsigned bench_pos;

void bsp_stream_push(const void *p, size_t n) {
    if (bench_mode) {   /* what the store queue costs: a 32 byte copy */
        memcpy(bench_ring + 32 * (bench_pos++ & 255u), p, n);
        return;
    }
    const uint8_t *b = p;
    uint32_t flags;
    memcpy(&flags, b, 4);
    const int is_vertex = n == 32 && (flags >> 29) == 7u;   /* PVR_CMD_VERTEX 0xe0000000 / _EOL 0xf0000000; the polygon headers are 0x8.. 0x9.. */
    phase_bytes += n;
    if (is_vertex) phase_vbytes += n;
    for (size_t i = 0; i < n; i += 8) {
        uint64_t w;
        memcpy(&w, b + i, 8);
        hash_a = (hash_a ^ w) * 0x100000001b3ull;
        hash_a ^= hash_a >> 29;
        hash_b = (hash_b + w) * 0xff51afd7ed558ccdull;
        hash_b ^= hash_b >> 32;
        if (is_vertex) {
            vhash_a = (vhash_a ^ w) * 0x100000001b3ull;
            vhash_a ^= vhash_a >> 29;
            vhash_b = (vhash_b + w) * 0xff51afd7ed558ccdull;
            vhash_b ^= vhash_b >> 32;
        }
    }
    if (keep_stream) {
        if (bsp_stream_len + n > bsp_stream_cap) {
            bsp_stream_cap = bsp_stream_cap ? bsp_stream_cap * 2 : 1u << 20;
            bsp_stream = realloc(bsp_stream, bsp_stream_cap);
        }
        memcpy(bsp_stream + bsp_stream_len, p, n);
        bsp_stream_len += n;
    }
}

/* ---- data ---- */
static uint64_t rng_state;
static uint64_t rnd(void) {
    rng_state ^= rng_state >> 12; rng_state ^= rng_state << 25; rng_state ^= rng_state >> 27;
    return rng_state * 0x2545F4914F6CDD1Dull;
}
static float rndf(void) { return (float)(rnd() >> 40) * (1.0f / 16777216.0f); }
static float rndr(float a, float b) { return a + (b - a) * rndf(); }
static int rndi(int n) { return (int)(rnd() % (uint64_t)n); }

static uint8_t *file_data(const char *base, const char *ext, size_t *size) {
    char path[512];
    snprintf(path, sizeof(path), "%s%s", base, ext);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n + 64);
    if (fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return NULL; }
    fclose(f);
    if (size) *size = (size_t)n;
    return d;
}

/* Values that must not depend on how many chunks came before (the own-box cull drops chunks, so a running rndf() or the position k in
 * chunk_order would move): a hash of the chunk INDEX and the frame. */
static uint64_t frame_salt;
static float chunk_rndf(uint32_t chunk_index, uint32_t which) {
    uint64_t x = frame_salt ^ ((uint64_t)chunk_index * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)which * 0xD6E8FEB86659FD93ull);
    x ^= x >> 31; x *= 0x7fb5d329728ea185ull; x ^= x >> 27; x *= 0x81dadef4bc2dd44dull; x ^= x >> 33;
    return (float)(x >> 40) * (1.0f / 16777216.0f);
}

static void *align32(size_t n) { uint8_t *p = malloc(n + 64); return (void *)(((uintptr_t)p + 31) & ~(uintptr_t)31); }   /* never freed: a short lived test */
static uint32_t *pvs_rows, pvs_n, pvs_w;
static float cl_lo[256][3], cl_hi[256][3];
static uint8_t *dcb;
static uint32_t chunk_vmax;

static int load_bsp(const char *base) {
    size_t n;
    dcb = file_data(base, ".dcb", &n);
    if (!dcb || memcmp(dcb, "DCBS", 4)) return -1;
    uint32_t ver = *(uint32_t *)(dcb + 4);
    bsp_wound = ver >= 3;
    bsp_strips = ver >= 4;
    memcpy(counts, dcb + 8, sizeof(counts));
    memcpy(offsets, dcb + 64, sizeof(offsets));
    materials = (bsp_material *)(dcb + offsets[0]);
    chunks = (bsp_chunk *)(dcb + offsets[2]);
    vertices = (bsp_vertex *)(dcb + offsets[3]);
    indices = (uint16_t *)(dcb + offsets[4]);
    if (counts[1] > 256) return -1;
    for (uint32_t c = 0; c < counts[1]; c++)
        for (int k = 0; k < 3; k++) { cl_lo[c][k] = 1e30f; cl_hi[c][k] = -1e30f; }
    for (uint32_t i = 0; i < counts[2]; i++) {
        if (chunks[i].vertex_count > chunk_vmax) chunk_vmax = chunks[i].vertex_count;
        if (chunks[i].cluster >= counts[1]) continue;
        for (int k = 0; k < 3; k++) {
            if (chunks[i].lo[k] < cl_lo[chunks[i].cluster][k]) cl_lo[chunks[i].cluster][k] = chunks[i].lo[k];
            if (chunks[i].hi[k] > cl_hi[chunks[i].cluster][k]) cl_hi[chunks[i].cluster][k] = chunks[i].hi[k];
        }
    }
    uint8_t *pv = file_data(base, ".dcv", NULL);
    if (pv && !memcmp(pv, "DCPV", 4)) { pvs_n = ((uint32_t *)pv)[1]; pvs_w = ((uint32_t *)pv)[2]; pvs_rows = (uint32_t *)(pv + 12); }
    uint8_t *ow = file_data(base, ".dco", NULL);
    if (ow && !memcmp(ow, "DCO2", 4) && ((uint32_t *)ow)[1] == counts[2]) chunk_owner = (uint32_t (*)[8])(ow + 8);
    uint8_t *cn = file_data(base, ".dcn", NULL);
    if (cn && !memcmp(cn, "DCNC", 4) && ((uint32_t *)cn)[1] == counts[2]) {
        chunk_cone = (float (*)[10])(cn + 8);
        chunk_group_first = malloc(counts[2] * sizeof(uint16_t));
        group_box = malloc(counts[2] * sizeof(*group_box));
        uint32_t first = 0;
        for (uint32_t i = 0; i < counts[2]; i++) {   /* load_assets, verbatim */
            if (i == 0 || chunk_cone[i][9] != chunk_cone[i - 1][9]) {
                first = i;
                memcpy(group_box[i], chunks[i].lo, 12); memcpy(group_box[i] + 3, chunks[i].hi, 12);
            }
            chunk_group_first[i] = (uint16_t)first;
            for (int k = 0; k < 3; k++) {
                if (chunks[i].lo[k] < group_box[first][k]) group_box[first][k] = chunks[i].lo[k];
                if (chunks[i].hi[k] > group_box[first][3 + k]) group_box[first][3 + k] = chunks[i].hi[k];
            }
        }
    }
    xf = align32((size_t)chunk_vmax * XF_STRIDE * sizeof(float));
    xf_out = malloc(chunk_vmax + 32);
    xf_argb = align32(((size_t)chunk_vmax + 8) * sizeof(uint32_t));
    chunk_order = malloc(counts[2] * sizeof(chunk_key_t));
    portal_rects_on = 0;   /* the portal rectangles are not part of the vertex path: the PVS decides the clusters */
    return 0;
}

/* ---- one frame ---- */
typedef struct {
    int chunk, cluster;
    float pos[3], yaw, pitch, fov_focal, xsq, znear, zfar, bright, flash_power, rscale, rscale_x;
    int lighting, floor_on, fog, budget, env_rows, detail, detail_far_i, bump, flash_on;
    uint8_t alpha_mode;
} cfg_t;

static void make_cfg(cfg_t *c) {
    c->chunk = rndi((int)counts[2]);
    c->cluster = chunks[c->chunk].cluster;
    const int whole = rndi(3) == 0;   /* a point in the chunk's own box (right against its surfaces), else anywhere in its cluster */
    for (int k = 0; k < 3; k++) {
        float lo = whole ? chunks[c->chunk].lo[k] : cl_lo[c->cluster][k], hi = whole ? chunks[c->chunk].hi[k] : cl_hi[c->cluster][k];
        c->pos[k] = rndr(lo, hi);
    }
    c->yaw = rndr(0.0f, 6.2831853f);
    c->pitch = rndi(6) == 0 ? rndr(-1.45f, 1.45f) : rndr(-0.5f, 0.5f);
    static const float focals[4] = { 320.0f / 0.70020753821f, 320.0f / 0.70020753821f, 320.0f / 0.46630766f, 320.0f / 0.9f };
    c->fov_focal = focals[rndi(4)];
    c->xsq = rndi(2) ? 1.0f : 0.75f;
    static const float nears[5] = { 0.0625f, 0.0625f, 0.0117f, 0.01f, 0.2f };
    c->znear = nears[rndi(5)];
    static const float fars[6] = { 90.0f, 90.0f, 40.0f, 150.0f, 2048.0f, 12.0f };
    c->zfar = fars[rndi(6)];
    static const float brights[5] = { 1.0f, 1.0f, 1.0f, 0.6f, 1.3f };
    c->bright = brights[rndi(5)];
    c->lighting = rndi(8) != 0;
    c->floor_on = rndi(2);
    c->flash_power = rndi(3) == 0 ? rndr(0.2f, 1.0f) : 0.0f;
    c->rscale = rndi(4) == 0 ? 0.5f : 1.0f;
    c->rscale_x = c->rscale * (rndi(6) == 0 ? 0.5f : 1.0f);
    c->fog = rndi(2);
    c->budget = rndi(6) == 0 ? 300 + rndi(3000) : 30000;
    c->env_rows = rndi(3) == 0;
    c->detail = rndi(2);
    c->detail_far_i = 6 + rndi(40);
    c->bump = rndi(3) == 0;
    c->flash_on = c->flash_power > 0.0f;
    c->alpha_mode = (uint8_t)rndi(3);
}

static void set_view(const cfg_t *c) {
    cam[0] = c->pos[0]; cam[1] = c->pos[1]; cam[2] = c->pos[2];
    yaw = c->yaw; pitch = c->pitch; focal = c->fov_focal; xsq = c->xsq;
    near_z = c->znear; frame_far_z = c->zfar;
    rscale = c->rscale; rscale_x = c->rscale_x;
    scr_off = 0.0f;   /* level.c video_apply, a non-wide frame (shim.h) */
    scr_mid = 320.0f * rscale_x + scr_off;
    view_half_w = scr_mid / rscale_x;
    /* level.c set_camera, no roll and no shake */
    frustum_x = 320.0f * shz_invf_fsrra(focal * xsq);
    frustum_y = 240.0f * shz_invf_fsrra(focal);
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch);
    float cy = y.cos, sy = y.sin, cp = p.cos, sp = p.sin;
    shz_vec3_t eye = shz_vec3_init(cam[0], cam[1], cam[2]);
    shz_vec3_t vr = shz_vec3_init(sy, -cy, 0), vu = shz_vec3_init(-sp * cy, -sp * sy, cp), vf = shz_vec3_init(cp * cy, cp * sy, sp);
    float beam = FLASHLIGHT_RADIUS + 0.01f, nr = FLASHLIGHT_NEAR + 0.01f;
    flash_beam_sq = beam * beam;
    flash_sample_sq = nr * nr;
    float *e = view_mat.elem;
    e[0] = vr.x; e[1] = vu.x; e[2] = vf.x;
    e[3] = vr.y; e[4] = vu.y; e[5] = vf.y;
    e[6] = vr.z; e[7] = vu.z; e[8] = vf.z;
    shz_vec3_t shift = shz_vec3_neg(shz_vec3_dot3(eye, vr, vu, vf));
    e[9] = shift.x; e[10] = shift.y; e[11] = shift.z;
}

static void set_visible(const cfg_t *c) {
    memset(visible, 0, sizeof(visible));
    memset(vis_bits, 0, sizeof(vis_bits));
    memset(vis_pvs_bits, 0, sizeof(vis_pvs_bits));
    if (pvs_rows && (uint32_t)c->cluster < pvs_n) {
        visible[c->cluster] = 1;
        for (uint32_t o = 0; o < pvs_n; o++)
            if (pvs_rows[c->cluster * pvs_w + (o >> 5)] >> (o & 31) & 1) visible[o] = 1;
    } else
        for (uint32_t k = 0; k < counts[1]; k++) visible[k] = 1;
    for (uint32_t k = 0; k < counts[1]; k++)
        if (visible[k]) { vis_bits[k >> 5] |= 1u << (k & 31); vis_pvs_bits[k >> 5] |= 1u << (k & 31); }
}

static pvr_poly_hdr_t hdr_op = { 0x80840012u, 0x92800000u, 0x8a000000u, 0x100u, 1, 2, 3, 4 };      /* arbitrary words: the headers are only passed through */
static pvr_poly_hdr_t hdr_tr = { 0x80840012u, 0x92800000u, ((uint32_t)PVR_BLEND_SRCALPHA << 29) | ((uint32_t)PVR_BLEND_INVSRCALPHA << 26) | 0x5Au, 0x101u, 5, 6, 7, 8 };
static pvr_poly_hdr_t hdr_add = { 0x80840012u, 0x92800000u, ((uint32_t)PVR_BLEND_SRCALPHA << 29) | ((uint32_t)PVR_BLEND_ONE << 26) | 0x5Bu, 0x102u, 9, 10, 11, 12 };
static pvr_poly_hdr_t hdr_mul = { 0x80840012u, 0x92800000u, ((uint32_t)PVR_BLEND_DESTCOLOR << 29) | ((uint32_t)PVR_BLEND_ZERO << 26) | 0x5Cu, 0x103u, 13, 14, 15, 16 };
static pvr_poly_hdr_t hdr_eng = { 0x80840012u, 0x92800000u, ((uint32_t)PVR_BLEND_ONE << 29) | ((uint32_t)PVR_BLEND_ONE << 26) | 0x5Du, 0x105u, 21, 22, 23, 24 };
static pvr_poly_hdr_t hdr_det = { 0x80840012u, 0x92800000u, 0x8a000011u, 0x104u, 17, 18, 19, 20 };

static bsp_world_env *env_rows;
static void make_env_rows(int on) {
    if (!on) { world_env = NULL; return; }
    if (!env_rows) env_rows = calloc(counts[0], sizeof(*env_rows));
    for (uint32_t i = 0; i < counts[0]; i++) {
        bsp_world_env *r = &env_rows[i];
        memset(r, 0, sizeof(*r));
        switch (i % 9) {
        case 3: if (getenv("BSP_STREAM_NO_WATER")) break;   /* the pre-merge pin: XF_WATER changed by intent after it (2026-10-22, alpha blended body colour) */
                r->flags = WATER_ROW | (0xc8a060u << 8); r->perp[0] = .3f; r->perp[1] = .5f; r->perp[2] = .7f; r->para[0] = .9f; r->para[1] = .8f;
                r->para[2] = .6f; r->perp_brightness = .25f; r->para_brightness = .8f; break;
        case 5: r->flags = SURF_ROW; r->perp[0] = .05f; r->perp[1] = -.03f; r->perp[2] = .04f; r->para[0] = .02f; break;
        default: r->flags = 0;
        }
    }
    world_env = env_rows;
}

typedef struct { uint32_t xf, vtx, tri, left, clip, order, lum_n; float lum; } stats_t;
static stats_t stat_phase[3];
static size_t phase_len[3];
static uint64_t phase_ha[3], phase_hb[3], phase_vha[3], phase_vhb[3];
static size_t phase_vlen[3];

static void phase_begin(void) {
    hash_a = vhash_a = 0xcbf29ce484222325ull; hash_b = vhash_b = 0x9e3779b97f4a7c15ull; phase_bytes = phase_vbytes = 0;
}
static void phase_end(int p) {
    phase_len[p] = phase_bytes; phase_ha[p] = hash_a; phase_hb[p] = hash_b;
    phase_vlen[p] = phase_vbytes; phase_vha[p] = vhash_a; phase_vhb[p] = vhash_b;
    stat_phase[p].xf = frame_transforms; stat_phase[p].vtx = frame_vertices; stat_phase[p].tri = frame_triangles;
    stat_phase[p].left = verts_left; stat_phase[p].clip = prof_clip_emit; stat_phase[p].order = chunk_order_count;
    stat_phase[p].lum = flash.lum_sum; stat_phase[p].lum_n = flash.lum_count;
}

static void reset_state(const cfg_t *c) {
    frame_transforms = frame_vertices = frame_triangles = 0;
    prof_clip_emit = 0; prof_cone_skipped = 0;
#ifndef NO_STRIP_END
    strip_open = 0;
#endif
    detail_mode = 0; detail_offset_n = 0.0f; bump_parameters = 0; detail_scroll_u = detail_scroll_v = 0.0f; detail_xf_chunk = NULL;
    glass_tint_on = 0; world_env_mode = 0; surf_xf_chunk = NULL; surf_u = surf_v = 0.0f; si_mode = 0; lm_uv_mode = 0; dyn_lights_on = 0;
    chunk_flash_d = 0.0f; draw_alpha = 255; draw_kind = 0;
    brightness = c->bright;
    use_lighting = c->lighting;
    h_floor_on = (uint32_t)c->floor_on;
    flash.power = c->flash_power;
    fog_on = c->fog;
    prim_mod_cmd = 0;
    light_frame++;
    flash.lum_sum = 0.0f; flash.lum_count = 0;
    space_engine_ready = 0; space_engine_shader = 0xFFFFFFFFu;
    if (c->env_rows) {   /* the engine exhaust shader on one material (XF_ENGINE) */
        space_engine_ready = 1;
        space_engine_shader = materials[(c->chunk * 7) % counts[0]].shader;
        engine_gain = 0.5f + (float)(c->chunk % 5) * 0.2f;
        fx_time = (float)(c->chunk % 97) * 0.37f;
    }
}

static void draw_list_like(int translucent, const cfg_t *c) {
    verts_left = (uint32_t)c->budget;
    for (uint32_t k = 0; k < chunk_order_count; k++) {
        const bsp_chunk *ch = &chunks[chunk_order[k].i];
        if ((materials[ch->material].kind != 0) != translucent) continue;
        uint8_t kind = (uint8_t)materials[ch->material].kind;
        const bsp_world_env *grow = NULL;
        (void)grow;
        draw_alpha = kind == 4 ? 72 : c->alpha_mode == 1 ? 200 : 255;
        const pvr_poly_hdr_t *h = !translucent ? &hdr_op : space_engine_ready && materials[ch->material].shader == space_engine_shader ? &hdr_eng : kind == 2 || water_row(ch->material) ? &hdr_add : kind == KIND_MULTIPLY ? &hdr_mul : &hdr_tr;
        prim_world(h);
        chunk_flash_d = chunk_order[k].d;
        const bsp_world_env *srow = translucent ? surf_row(ch->material) : NULL;
        if (srow) { surf_u = chunk_rndf(chunk_order[k].i, 0) * .3f; surf_v = chunk_rndf(chunk_order[k].i, 1) * .2f; surf_xf_chunk = NULL; }
        draw_chunk(ch);
        if (srow && verts_left > 6) {   /* layer B over A, no second transform */
            surf_u = chunk_rndf(chunk_order[k].i, 2) * .3f; surf_v = chunk_rndf(chunk_order[k].i, 3) * .2f;
            surf_xf_chunk = ch;
            prim_world(h);
            draw_chunk(ch);
        }
        surf_xf_chunk = NULL;
        surf_u = surf_v = 0.0f;
        chunk_flash_d = 0.0f;
        draw_alpha = 255;
    }
#ifndef NO_STRIP_END
    strip_end();
#endif
}

#ifdef DETAIL_DEPTH_TEST
static int detail_depth_env;   /* #460: env DETAIL_DEPTH_MODE (0 NORMAL .. 4 ALWAYS), read once in main */
#endif
static void detail_pass_like(const cfg_t *c) {
    verts_left = (uint32_t)(c->budget < 1200 ? c->budget : 1200 + (uint32_t)c->budget / 4);
    detail_mode = 1;
    draw_alpha = 255;
    draw_kind = 0;
    detail_xf_chunk = NULL;
    const float dfar = (float)c->detail_far_i, far_sq = dfar * dfar;
    for (uint32_t k = 0; k < chunk_order_count && verts_left > 6; k++) {
        float d = chunk_order[k].d;
        if (d > far_sq) break;
        const bsp_chunk *ch = &chunks[chunk_order[k].i];
        if (materials[ch->material].kind != 0) continue;
        for (int l = 0; l < 2 && verts_left > 6; l++) {
            const int is_bump = c->bump && l == 1;
            detail_su = l ? 21.0f : 9.5f; detail_sv = l ? 17.0f : 9.5f;
            detail_fade_p = detail_fade_init(dfar);
            detail_offset_n = is_bump ? 0.0f : l ? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2;
            bump_parameters = is_bump ? 0x80402010u + (uint32_t)chunk_order[k].i : 0;   /* the chunk index, not the position k: dropped chunks shift k */
#if defined DETAIL_DEPTH_TEST   /* #460 (tests/test_detail_depth_460.py): the world detail loop as draw_detail runs it, the spread on, the layer's lift (DETAIL_DEPTH_MODE, the row) */
            detail_spread_on = 1;
            detail_depth_mode = (uint8_t)detail_depth_env;
            { const pvr_poly_hdr_t *h = detail_depth_layer(&hdr_det, &detail_depth_hdr, l, is_bump); pvr_prim(h, sizeof(*h)); }
            draw_chunk_ranked(ch);
            detail_spread_on = 0;
#elif defined DETAIL_DEPTH_OLD   /* #460: the same loop in a level.c before DETAIL DEPTH (the old draw_detail: its header, draw_chunk_ranked, the spread on) */
            detail_spread_on = 1;
            pvr_prim(&hdr_det, sizeof(hdr_det));
            draw_chunk_ranked(ch);
            detail_spread_on = 0;
#else
            pvr_prim(&hdr_det, sizeof(hdr_det));
            draw_chunk(ch);
#endif
            bump_parameters = 0;
        }
    }
#ifndef NO_STRIP_END
    strip_end();
#endif
    detail_mode = 0;
    detail_offset_n = 0.0f;
}

static uint64_t run_frame(int index, int seed, const cfg_t *forced, double *t_order, double *t_draw, int phases_mask) {
    rng_state = 0x9E3779B97F4A7C15ull ^ ((uint64_t)(unsigned)seed * 0xD6E8FEB86659FD93ull) ^ ((uint64_t)(unsigned)index * 0xC2B2AE3D27D4EB4Full);
    for (int i = 0; i < 4; i++) rnd();
    frame_salt = rng_state;
    cfg_t cfg;
    make_cfg(&cfg);
    if (forced) cfg = *forced;
    set_view(&cfg);
    reset_state(&cfg);
    screen_consts();
    make_env_rows(cfg.env_rows);
    set_visible(&cfg);
    hook_frame();
    double t0 = bench_mode ? now_us() : 0.0;
    build_chunk_order();
    double t1 = bench_mode ? now_us() : 0.0;
    phase_begin();
    if (phases_mask & 1) draw_list_like(0, &cfg);
    phase_end(0);
    phase_begin();
    if (phases_mask & 2) draw_list_like(1, &cfg);
    phase_end(1);
    phase_begin();
    if ((phases_mask & 4) && cfg.detail) detail_pass_like(&cfg);
    phase_end(2);
    if (bench_mode) { double t2 = now_us(); *t_order += t1 - t0; *t_draw += t2 - t1; }
    if (!bench_mode) {
        printf("F %d chunk=%d cl=%d pos=%.3f,%.3f,%.3f yaw=%.3f pitch=%.3f focal=%.1f xsq=%.2f near=%.4f far=%.0f bright=%.2f light=%d floor=%d flash=%.2f rs=%.2f/%.2f "
               "fog=%d budget=%d env=%d detail=%d far_d=%d bump=%d alpha=%d\n",
               index, cfg.chunk, cfg.cluster, cfg.pos[0], cfg.pos[1], cfg.pos[2], cfg.yaw, cfg.pitch, cfg.fov_focal, cfg.xsq, cfg.znear, cfg.zfar, cfg.bright,
               cfg.lighting, cfg.floor_on, cfg.flash_power, cfg.rscale, cfg.rscale_x, cfg.fog, cfg.budget, cfg.env_rows, cfg.detail, cfg.detail_far_i, cfg.bump, cfg.alpha_mode);
        for (int p = 0; p < 3; p++)
            printf("P %d %zu %016llx%016llx %zu %016llx%016llx\n", p, phase_len[p], (unsigned long long)phase_ha[p], (unsigned long long)phase_hb[p],
                   phase_vlen[p], (unsigned long long)phase_vha[p], (unsigned long long)phase_vhb[p]);
        for (int p = 0; p < 3; p++)
            printf("S %d xf=%u vtx=%u tri=%u left=%u clip=%u order=%u lumn=%u lum=%08x\n", p, stat_phase[p].xf, stat_phase[p].vtx, stat_phase[p].tri, stat_phase[p].left,
                   stat_phase[p].clip, stat_phase[p].order, stat_phase[p].lum_n, *(unsigned *)&stat_phase[p].lum);
        printf("E\n");
    }
    return stat_phase[2].xf;   /* frame_transforms of the whole frame (cumulative) */
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <bsp base path> [--seed N] [--frames N] [--first N] [--dump-frame N file] [--bench REPS] [--only MASK]\n", argv[0]); return 2; }
    int seed = 1, frames = 200, first = 0, dump = -1, bench_reps = 0, mask = 7;
    const char *dump_path = NULL;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--first") && i + 1 < argc) first = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-frame") && i + 2 < argc) { dump = atoi(argv[++i]); dump_path = argv[++i]; }
        else if (!strcmp(argv[i], "--bench") && i + 1 < argc) bench_reps = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--only") && i + 1 < argc) mask = atoi(argv[++i]);
    }
#ifdef DETAIL_DEPTH_TEST
    if (getenv("DETAIL_DEPTH_MODE")) detail_depth_env = atoi(getenv("DETAIL_DEPTH_MODE"));
#endif
    if (load_bsp(argv[1]) < 0) { fprintf(stderr, "cannot load %s.dcb\n", argv[1]); return 3; }
    hook_setup();
    printf("B %s chunks=%u vertices=%u materials=%u clusters=%u wound=%d strips=%d cone=%d owner=%d pvs=%d\n", argv[1], counts[2], counts[3], counts[0], counts[1],
           bsp_wound, bsp_strips, chunk_cone != NULL, chunk_owner != NULL, pvs_rows != NULL);
    if (!counts[2])   /* a set without surfaces (d40_space, convert_bsp.py convert_set): no chunk to stand in or draw, nothing on the vertex path */
        return 0;
    if (bench_reps > 0) {
        bench_mode = 1;
        double best_order = 1e30, best_draw = 1e30;   /* the minimum over the repetitions: the least disturbed run */
        uint64_t transforms = 0, vtx = 0, tris = 0;
        for (int rep = 0; rep < bench_reps; rep++) {
            double t_order = 0, t_draw = 0;
            for (int i = 0; i < frames; i++) {
                run_frame(first + i, seed, NULL, &t_order, &t_draw, mask);
                if (rep == 0) { transforms += stat_phase[2].xf; vtx += stat_phase[2].vtx; tris += stat_phase[2].tri; }
            }
            if (t_order < best_order) best_order = t_order;
            if (t_draw < best_draw) best_draw = t_draw;
        }
        printf("BENCH frames=%d reps=%d transformed=%llu submitted=%llu triangles=%llu order_us=%.1f draw_us=%.1f us_per_transformed=%.4f us_per_submitted=%.4f (host x86, best of reps, not SH4)\n",
               frames, bench_reps, (unsigned long long)transforms, (unsigned long long)vtx, (unsigned long long)tris, best_order, best_draw,
               transforms ? best_draw / (double)transforms : 0.0, vtx ? best_draw / (double)vtx : 0.0);
        return 0;
    }
    double a = 0, b = 0;
    for (int i = 0; i < frames; i++) {
        int idx = first + i;
        keep_stream = idx == dump;
        bsp_stream_len = 0;
        run_frame(idx, seed, NULL, &a, &b, mask);
        if (idx == dump && dump_path) {
            FILE *f = fopen(dump_path, "wb");
            if (f) { fwrite(bsp_stream, 1, bsp_stream_len, f); fclose(f); }
        }
    }
    return 0;
}
