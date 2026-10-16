/* a10 BSP viewer: CPU transform, PVR rasteriser. Formats are documented in tools/assets/convert_bsp.py and convert_bitmaps.py. */
#include <kos.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <kos/mm.h>
#include <arch/stack.h>
#include <string.h>
#include "level.h"
#include "hud_game.h"
#include "aim_tags.h"
#include "controls_dc.h"
#include "frame_profile.h"
#include "audio.h"
#include "collision.h"
#include "sfx.h"
#include "assets.h"
#include "map.h"
#include "weapon.h"
#include "fx.h"
#include "anim.h"
#include "fp_weapon.h"
#include "campaign.h"
#include "gameplay.h"
#include "devices.h"
#include "objcoll.h"
#include "dialogue.h"
#include "hud.h"
#include "settings.h"
#include "cinematic.h"
#include "loading.h"
#include "impostor.h"
#include "flashlight.h"
#include "detail_fade.h"
#include <sh4zam/shz_sh4zam.h>
#include "vmu.h"
#include "rumble.h"

#define NEAR_Z_WORLD 0.0625f   /* rasterizer_global_defaults.near_clip_distance */
static float near_z = NEAR_Z_WORLD;   /* the first-person rig lowers it: it is built around the eye, parts are within 0.1 wu */
/* Exterior x10 shots span the ship and ring. Keep their distant geometry in
 * the frustum; the interior/gameplay limits still bound PVR list work. */
static float map_far = 90.0f;        /* map.bin far clip (an Alpha map's sky fog distance), else a10's 90 */
/* VIDEO draw distance (video_apply_options), Dreamcast fill/vertex option, not OpenCE: scales the gameplay far clip and the
 * object ranges (MODEL_FAR, CARD_FAR). 1.0, the default, is the behaviour before the option. Per-placement .pl cull distances
 * stay absolute (the map maker's choice). */
static float draw_scale = 1.0f;
static float far_gameplay = 90.0f;   /* map_far x draw_scale */
#define FAR_Z (cinema_mode ? (stats_scene == 0 && space_exterior ? 8192.0f : 2048.0f) : far_gameplay)
#define XF_STRIDE 8                /* transformed vertex: x y z u v r g b */
#define LIST_VERTEX_BUDGET 30000   /* 32-byte vertices per list; the 2 MB vertex buffer is 1 MB per list */

/* The default PVR setup has no punch-through list and only a 512 KB vertex buffer (about 5k triangles). */
static const pvr_init_params_t level_pvr = {
    /* opaque tiles hold 32 primitives: busy views overflowed 16 and dropped triangles. Translucent 16 -> 32 for the detail pass
     * (DETAIL_PASS): each ground tile gains up to two TR primitives per chunk. */
    .opb_sizes = { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0 },
    .vertex_buf_size = 2 * 1024 * 1024,
    .opb_overflow_count = 6,
    .vbuf_doublebuf_disabled = 1
};
static uint32_t verts_left;
static campaign_t campaign;
static gameplay_t gameplay;
static devices_t devices;
_Static_assert(DEVICE_NAMES==CAMPAIGN_MAX_OBJECTS,"devices and campaign object tables must match");
static weapon_t weapon;
static fx_t fx_pool;   /* cosmetic particles (muzzle flash, impacts, explosions): not part of checkpoints */
static unsigned particle_cap = FX_MAX;   /* VIDEO MORE particles (video_apply_options), re-applied after fx_init */
static int campaign_mode, cinema_mode, campaign_armed, loading_bsp;
static int god_mode;
/* A file of the current map: map_root()/rel. Several may be in use in one expression, so it rotates four buffers. */
static const char *map_file(const char *rel) {
    static char paths[4][96];
    static unsigned next;
    char *p = paths[next++ & 3];
    snprintf(p, sizeof(paths[0]), "%s/%s", map_root(), rel);
    return p;
}
static int campaign_valid, checkpoint_valid;
static char campaign_error[128];
static float death_timer, melee_timer;
static float player_head=COLL_HEAD,player_fall;
static int player_grounded;
static int tutorial_stage;
static float tutorial_time;
static float tutorial_origin[3];
static int loading_error;
static struct { uint32_t tag; int volume; } voice_queue[32];
static unsigned voice_read,voice_write;
static int voice_started;
static int controller_missing;
static int hud_trigger, hud_throw;   /* held fire / grenade controls for the HUD crosshair states (OpenCE unit control flags) */
/* OpenCE aim (aim.c): zoom, aim assist target, look acceleration and autocenter state. docs/HUD.md */
static int zoom_level = -1, aim_has;
static aim_target_t aim_cur;
static aim_tracker_t aim_track;
static float aim_yaw_accel, aim_pitch_held, aim_yaw_held, aim_autolevel_held;
static uint32_t last_hit_serial;   /* gameplay.player.hit_serial already shown to the HUD; resynced on level entry */
static int aim_mouse_last;         /* OpenCE halo_linux_mouse_aiming: the mouse moved after the look stick last did (sticky) */
#define MOUSE_RADIANS_PER_PIXEL 0.0022f   /* OpenCE port/linux/src/xinput_sdl.c halo_linux_mouse_look, at look speed 5 */
/* Script flags of the HUD (hud_game.h HUD_PIECE_*): what the a10 tutorial script switches on and off. Part of checkpoints. */
static uint8_t hud_hide, hud_blink;
static const controls_map_t *hud_controls;   /* the bindings of the scheme in use, for the help text */
static int tutorial_hud_started, motion_volume=-2;
#define TUTORIAL_HEALTH_TIME 3.0f   /* port stand-in for Cortana's health line; the script's own length is not played */
#define BASE_HALF_FOV 0.61086524f   /* 35 degrees: the horizontal half field of view, tan 0.70020753821 */
static uint32_t campaign_music=CAMPAIGN_NONE;
static int campaign_music_volume=255;
static struct {
    campaign_snapshot_t script;
    gameplay_t combat;
    devices_t doors;
    weapon_t weapon;
    float eye[3], yaw, pitch;
    int armed;
    uint32_t music;
    int music_volume;
    float head,fall;
    int grounded;
    uint8_t hud_hide,hud_blink;
    int tutorial_hud_started;
} checkpoint;

typedef struct { float x, y, z, u, v, lu, lv; uint32_t argb; } bsp_vertex;
typedef struct { uint32_t shader; int16_t lightmap; uint16_t flags; uint32_t base; uint16_t kind, two_sided; } bsp_material;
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
    uint16_t height;   /* 0: side x side; else side x height, a rectangle without mips (sky clouds keep their aspect) */
    uint8_t pad[8];
} pak_texture;

#define TEX_H(e) ((e)->height ? (e)->height : (e)->side)

typedef struct {
    pvr_ptr_t mem;
    pvr_poly_hdr_t op, tr, add, add_full;
    pvr_poly_hdr_t detail_mul2, detail_mul;   /* detail map layer: double biased multiply, multiply (make_headers) */
    int tried;
} gpu_texture;

/* ---- detail maps (docs/DETAIL_MAPS.md) ----
 * OpenCE rasterizer_xbox_environment.c _rasterizer_environment_diffuse_texture_draw: base x primary/secondary detail x micro
 * detail in one multitexture pass, DESTCOLOR/ZERO over the lightmap, ZFUNC EQUAL, no z write. Dreamcast adaptation: the PVR has
 * no multitexture, so each layer is its own TR-list pass over the chunk with the base pass's exact positions (same z). DCBS v5
 * side blob (convert_bsp.py): per material 2 layers, 0 = primary or secondary detail, 1 = micro detail. */
#define DETAIL_PASS 1                /* 0 drops the pass (A/B profiling) */
#define DETAIL_FAR 12.0f             /* world units: default detail distance (menu.h video_detail_distance default) */
/* VIDEO MORE detail distance (video_apply_options; 0 = off), a Dreamcast fill-rate option on top of the converter's grey-mip
 * distance: draw_detail stops here, and the layer fades to neutral over its last 30% (detail_fade.h). */
static float detail_far = DETAIL_FAR;
#define DETAIL_RESERVE 2000          /* TR list vertices the detail pass never takes */
#define DETAIL_VERTEX_BUDGET 8000    /* most TR list vertices the detail pass spends per frame */
#define DETAIL_NONE 0xFFFFFFFFu
#define DETAIL_FUNC_MUL2 0           /* double biased multiply 2ab: blend DESTCOLOR / SRCCOLOR */
#define DETAIL_FUNC_MUL 1            /* multiply ab: blend DESTCOLOR / ZERO */
/* KOS names PVR blend code 2 DESTCOLOR only; as the destination factor the hardware reads it as the source colour. */
#define DETAIL_BLEND_SRCCOLOR PVR_BLEND_DESTCOLOR
typedef struct { uint32_t tag; float su, sv, far_sq; uint32_t func; } bsp_detail_layer;

static uint8_t *bsp;
static int bsp_wound;   /* version 3: triangles wound front = (b-a)x(c-a) along the normal, back faces are culled (back_facing) */
static int bsp_strips;  /* version 4: chunk indices are strips (convert_bsp.py strip_indices, after halo-64), drawn as PVR strips */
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
static bsp_detail_layer *detail_layers;   /* DCBS v5: 2 per material, aliases the file; NULL before v5 */
static int (*material_detail_texture)[2];   /* pak entry per material and layer, -1 none; NULL without detail_layers */
static int sky_available, sky_index = -1, space_exterior;
static int space_stars = -1, space_galaxy = -1, space_nebula = -1;
static int space_threshold = -1, space_basis = -1;
static uint8_t sky_mesh_ready[2];   /* sky model geometry per scenario sky (load_sky_mesh) */
static pvr_poly_hdr_t space_stars_header, space_galaxy_header;
static uint32_t space_engine_shader = UINT32_MAX;
static pvr_poly_hdr_t space_engine_header;
static int space_engine_ready;
static pvr_poly_hdr_t glass_header;
static uint8_t draw_alpha = 255;
static uint8_t draw_kind;
static float *xf;                       /* transformed chunk vertices: x y z u v */
static uint8_t *xf_out;                 /* per transformed vertex: which view planes it is outside of (see outcode) */
typedef struct { float d; uint16_t i; } chunk_key_t;
static chunk_key_t *chunk_order;        /* this frame's visible chunks, nearest first */
static uint32_t chunk_order_count;
static uint32_t max_chunk_vertices, max_part_vertices;
static uint8_t visible[256];
static uint32_t vis_bits[8];             /* the same set as bits, for objects */
/* The BSP's own potentially visible sets (bsp/<name>.dcv, from the sbsp's cluster data): row = the cluster the eye is in, bit = a
 * cluster it can see. Bungie computed them from the real geometry, so what is behind a wall is not drawn (halo-64 culls with them). */
static uint32_t *pvs, pvs_count, pvs_words;
/* bsp/<name>.dco: per chunk, every cluster that lists any of its surfaces (a surface where clusters meet is listed by several, a chunk has
 * one home): drawn when any of them is visible (after halo-64's surface_homes: the home alone left holes at cluster borders). */
static uint64_t *chunk_owner;
static uint64_t vis64;
/* Portal rectangles (Xbox Halo's structure_visibility_traverse_cluster): from the eye's cluster through each portal into the next,
 * the part of the screen a cluster can be seen through is the portal's screen rectangle cut by the one it was reached through.
 * A chunk is drawn only when its own screen rectangle meets the rectangle of a cluster that owns it. Rectangles are in view
 * units: x / (kx z), y / (ky z), the screen is [-1, 1]. */
static const float *portal_verts;   /* x y z per portal vertex (DCBS portal_verts) */
static float cluster_rect[256][4];
static uint8_t has_rect[256];
static int portal_cull = 1, portal_rects_on;
static uint32_t portal_walks;
static int portal_incomplete;
#define PORTAL_DEPTH 16
#define PORTAL_WALK_MAX 4096

static float cam[3], yaw, pitch, focal = 320.0f / 0.70020753821f;   /* tan(35 degrees) horizontal half fov */
static float camera_roll;
/* Video options. xsq 0.75 = widescreen: 16:9 content squeezed into the 4:3 frame (same vertical fov, wider horizontal one).
 * rscale 0.5 is the 320x240 video mode (VIDEO resolution): world and HUD both draw in 320x240 pixels, the video hardware doubles
 * them. HUD code keeps 640x480 coordinates and scales through hud_scale (hud.h). */
static float xsq = 1.0f, rscale = 1.0f;
static int screen_low;   /* the 320x240 video mode is active */
static float frustum_x, frustum_y; /* refreshed with camera, reused per vertex */
static float right_axis[3], up_axis[3], fwd_axis[3];
static shz_mat3x4_t view_mat;   /* world -> view (x right, y up, z depth), loaded into XMTRX for every transform */
static float brightness = 1.0f;   /* multiplies baked vertex colours */

/* ---- the Chief's flashlight (src/flashlight.c, docs/CAMPAIGN_RUNTIME.md "Flashlight") ----
 * Power ramp, automatic switch, beam term and ambient floor live in flashlight.c (portable, host tested). Here: the one instance
 * and the vertex-colour hooks in draw_chunk / draw_part. */
static flashlight_t flash;
static uint64_t flash_last_ms;       /* 0 after load / pause so the first dt is 0 (OpenCE power only advances on game ticks) */
static int flash_models = 1;         /* lights actors and scenery; the first-person gun and arms are skipped (Dreamcast choice, see docs) */
/* VIDEO MORE flashlight on objects (video_apply_options): 0 keeps flash_models off, so the beam lights the world only. Dreamcast
 * option (OpenCE lights every object in the cone); 1, the default, is the behaviour before it. */
static int flash_objects = 1;
static menu_t *pause_menu;
static void (*pause_draw)(const menu_t *, int, uint64_t);
static int pause_active;
void level_set_pause_menu(menu_t *menu, void (*draw)(const menu_t *, int, uint64_t)) {
    pause_menu=menu;pause_draw=draw;
}
static uint64_t stats_previous_end;
static uint64_t stats_present_ns;   /* last GPU render time (VERBOSE) */
static unsigned stats_cpu, stats_gpu;
static int stats_valid;
static unsigned stats_scene;
static int walk_mode = 1, show_stats = 0;   /* walk is the normal game; fly is a hidden debug mode */
/* The flashlight and its ambient floor exist in campaign walk mode only: cinematics, the debug fly viewer and the space exterior
 * render the baked colours unchanged. */
static inline int flash_active(void) { return campaign_mode && walk_mode && !cinema_mode && !space_exterior; }
static int loading_textures;
void level_set_debug_info(int level) { show_stats=level<0?0:level>2?2:level; }   /* 0 off, 1 simple, 2 verbose */
static uint32_t frame_triangles, frame_vertices, visible_clusters;
static float fps_shown;
/* profiling counters shown by draw_stats(): see docs/PROFILING.md for the row layout */
static uint32_t frame_transforms, frame_budget_start, frame_detail_chunks;
static uint32_t frame_chunks, prof_uploads, prof_upload_fails, prof_budget_hits, prof_peak_tris;
static uint32_t frame_upload_us, prof_submit_us, prof_wait_us, prof_worst_ms;
/* Resource high-water marks for one campaign run. AICA counts tracked SFX and
 * stream buffers; the KOS driver and allocator overhead are outside this sum. */
static size_t resource_peak_ram, resource_peak_vram;
static uint32_t resource_peak_audio;
static frame_profile_t frame_profile;
static void sample_resource_peaks(void);
#define PROFILE_JOB(job, statement) do { \
    unsigned saved_job = frame_profile_enter(&frame_profile, job, timer_us_gettime64()); \
    statement; \
    frame_profile_enter(&frame_profile, saved_job, timer_us_gettime64()); \
} while (0)

static int use_lighting = 1;   /* baked vertex colours (X toggles) */

static int read_at(FILE *f, uint32_t off, void *dst, size_t n) {
    return fseek(f, (long)off, SEEK_SET) == 0 && fread(dst, 1, n, f) == n;
}

static void preload_sound(uint32_t tag) {
    char fallback[32];
    const char *name = asset_tag_name(tag);
    if (!name) {
        snprintf(fallback, sizeof(fallback), "sound tag %lu", (unsigned long)tag);
        name = fallback;
    }
    loading_show("Loading sound effect", name);
    sfx_preload(tag);
}

static pvr_ptr_t upload_texture(const pak_texture *e) {
    void *tmp = memalign(32, (e->size + 31) & ~31u);
    if (!tmp)
        return NULL;
    pvr_ptr_t mem = NULL;
    int read_ok = loading_textures ? loading_read(pak, e->offset, tmp, e->size)
                                   : read_at(pak, e->offset, tmp, e->size);
    if (read_ok && (mem = pvr_mem_malloc((e->size + 31) & ~31u)))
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
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, fmt, e->side, TEX_H(e), t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(&t->op, &c);
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt, e->side, TEX_H(e), t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(&t->tr, &c);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&t->add, &c);
    /* OpenCE distinguishes add from alpha_multiply_add. Cortana uses add. */
    c.blend.src = PVR_BLEND_ONE;
    pvr_poly_compile(&t->add_full, &c);
    /* Detail layers (OpenCE rasterizer_xbox_environment.c :1447-1462: no z write, blend over the frame). The TR list sorts by
     * depth and draws equal z, so the layer lands exactly on the base pass. Fog is already in the base pass. */
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt, e->side, TEX_H(e), t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    c.txr.env = PVR_TXRENV_MODULATE;
    /* Offset colour on (Dreamcast departure, detail_fade.h): MODULATE + offset = tex * colour + oargb fades the layer to its
     * neutral value at the detail distance. KOS pvr_prim.c pvr_poly_compile puts gen.specular in PVR_TA_CMD_SPECULAR. */
    c.gen.specular = PVR_SPECULAR_ENABLE;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = DETAIL_BLEND_SRCCOLOR;   /* src*dst + dst*src = 2ab, OpenCE double biased multiply */
    pvr_poly_compile(&t->detail_mul2, &c);
    c.blend.dst = PVR_BLEND_ZERO;          /* ab, OpenCE multiply */
    pvr_poly_compile(&t->detail_mul, &c);
}

static void make_glass_header(void) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    pvr_poly_compile(&glass_header, &c);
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
        uint64_t t0 = timer_us_gettime64();
        PROFILE_JOB(FP_UPLOAD, t->mem = upload_texture(&entries[entry]));
        frame_upload_us += (uint32_t)(timer_us_gettime64() - t0);
        prof_uploads++;
        if (t->mem)
            make_headers(t, &entries[entry]);
        else
            prof_upload_fails++;
    }
    return t->mem ? t : NULL;
}

/* HUD bitmaps (hud_game.c): the bitmaps.pak texture of (tag, bitmap data index), uploaded on first use. add is OpenCE's
 * alpha_multiply_add: source colour times source alpha, added to the frame. */
const pvr_poly_hdr_t *level_hud_texture(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height) {
    int entry = find_entry(tag, (int)data_index);
    gpu_texture *t = texture_for(entry);
    if (!t)
        return NULL;
    *width = entries[entry].w;
    *height = entries[entry].h;
    return &t->add;
}

/* A HUD bitmap's pixel size without uploading it (the meters are flat pips, they need no texture). 0 when the bitmap is not in the pak. */
int level_hud_size(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height) {
    int entry = find_entry(tag, (int)data_index);
    if (entry < 0)
        return 0;
    *width = entries[entry].w;
    *height = entries[entry].h;
    return 1;
}

/* Untextured additive header for the HUD meters (hud_game.c): vertex colour times vertex alpha, added to the frame. */
const pvr_poly_hdr_t *level_hud_flat(void) {
    static pvr_poly_hdr_t header;
    static int built;
    if (!built) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = PVR_BLEND_ONE;
        pvr_poly_compile(&header, &c);
        built = 1;
    }
    return &header;
}

static void make_space_additive(pvr_poly_hdr_t *header, int entry) {
    const pak_texture *e = &entries[entry];
    gpu_texture *t = &textures[entry];
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e),
                     t->mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_ONE;
    c.blend.dst = PVR_BLEND_ONE;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(header, &c);
}

static int load_models(const char *name);
static void load_sky_mesh(int sky, const char *name);
static void gsky_free(void);
static int gsky_uses(int entry);
static int sky_mesh_backdrop(void);
static int sky_mesh_detail(void);
static void load_cards(void);
static void resolve_card_requests(void);
static void preload_model_textures(int heroes_only);
static int cluster_at(const float p[3]);
static int16_t *leaf_clusters;
static uint32_t leaf_cluster_count;
static void reset_fx_headers(void);
static void trim_scene_textures(void);
static int preload_scene_model_data(unsigned scene, unsigned bsp);

static int load_assets(const char *name) {
    char path[96];
    snprintf(path, sizeof(path), "%s/bsp/%s.dcb", map_root(), name);
    loading_show("Loading level geometry",path);
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bsp = memalign(32, (size_t)n);
    if (!bsp || !loading_read(f, 0, bsp, (size_t)n) || memcmp(bsp, "DCBS", 4) || *(uint32_t *)(bsp + 4) < 2 || *(uint32_t *)(bsp + 4) > 5) {
        fclose(f);
        return -1;
    }
    fclose(f);
    bsp_wound = *(uint32_t *)(bsp + 4) >= 3;
    bsp_strips = *(uint32_t *)(bsp + 4) >= 4;
    memcpy(counts, bsp + 8, sizeof(counts));
    memcpy(offsets, bsp + 64, sizeof(offsets));
    memcpy(start_pos, bsp + 92, sizeof(start_pos));
    materials = (bsp_material *)(bsp + offsets[0]);
    clusters = (bsp_cluster *)(bsp + offsets[1]);
    chunks = (bsp_chunk *)(bsp + offsets[2]);
    vertices = (bsp_vertex *)(bsp + offsets[3]);
    indices = (uint16_t *)(bsp + offsets[4]);
    portals = (bsp_portal *)(bsp + offsets[5]);
    portal_verts = (const float *)(bsp + offsets[6]);
    if (counts[1] > 256)
        return -1;
    {
        /* v5 detail layer blob: offset at byte 108, count (= materials) at 112, 40 bytes per material. Older files, or a blob that
         * does not fit, draw no detail. */
        uint32_t detail_off, detail_count;
        memcpy(&detail_off, bsp + 108, 4);
        memcpy(&detail_count, bsp + 112, 4);
        detail_layers = NULL;
        if (*(uint32_t *)(bsp + 4) >= 5 && detail_off && !(detail_off & 3) && detail_count == counts[0] &&
            detail_off <= (uint32_t)n && (uint32_t)n - detail_off >= detail_count * 2 * sizeof(bsp_detail_layer))
            detail_layers = (bsp_detail_layer *)(bsp + detail_off);
    }

    if (!pak) {
        loading_show("Loading texture index","bitmaps.pak");
        pak = fopen(map_file("bitmaps.pak"), "rb");
        uint32_t head[2];
        if (!pak || !read_at(pak, 0, head, 8) || memcmp(head, "DCBM", 4))
            return -1;
        entry_count = head[1];
        entries = malloc(entry_count * sizeof(pak_texture));
        textures = calloc(entry_count, sizeof(gpu_texture));
        if (!entries || !textures || !loading_read(pak, 8, entries, entry_count * sizeof(pak_texture)))
            return -1;
    }
    make_glass_header();

    material_texture = malloc(counts[0] * sizeof(int));
    if(!material_texture && counts[0]) return -1;
    for (uint32_t i = 0; i < counts[0]; i++) {
        material_texture[i] = materials[i].base == 0xFFFFFFFFu ? -1 : find_entry(materials[i].base, 0);
    }
    if (detail_layers && counts[0]) {
        material_detail_texture = malloc(counts[0] * sizeof(*material_detail_texture));
        if (!material_detail_texture) return -1;
        for (uint32_t i = 0; i < counts[0]; i++)
            for (int l = 0; l < 2; l++) {
                const bsp_detail_layer *d = &detail_layers[i * 2 + l];
                material_detail_texture[i][l] = d->tag == DETAIL_NONE || d->func > DETAIL_FUNC_MUL ? -1 : find_entry(d->tag, 0);
            }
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
    snprintf(path, sizeof(path), "%s/bsp/%s.dcv", map_root(), name);
    {
        FILE *pf = fopen(path, "rb");
        uint32_t head[3];   /* 'DCPV' | count | words (convert_collision.py); reading 16 bytes here left every PVS unloaded */
        if (pf && fread(head, 4, 3, pf) == 3 && !memcmp(head, "DCPV", 4) && head[1] == counts[1] && head[1] <= 256 && head[2] == (head[1] + 31) / 32 &&
            (pvs = malloc((size_t)head[1] * head[2] * 4)) && fread(pvs, 4, (size_t)head[1] * head[2], pf) == (size_t)head[1] * head[2]) {
            pvs_count = head[1];
            pvs_words = head[2];
            uint32_t leaf_head[2];
            if (fread(leaf_head, 4, 2, pf) == 2 && !memcmp(leaf_head, "DCLF", 4) &&
                leaf_head[1] > 0 && leaf_head[1] <= 65536 &&
                (leaf_clusters = malloc((size_t)leaf_head[1] * 2)) &&
                fread(leaf_clusters, 2, leaf_head[1], pf) == leaf_head[1]) {
                leaf_cluster_count = leaf_head[1];
                for (uint32_t i = 0; i < leaf_cluster_count; i++)
                    if (leaf_clusters[i] < -1 || leaf_clusters[i] >= (int)counts[1]) {
                        leaf_cluster_count = 0;
                        break;
                    }
            }
            if (!leaf_cluster_count) { free(leaf_clusters); leaf_clusters = NULL; }
        } else {
            free(pvs);
            pvs = NULL;
        }
        if (pf) fclose(pf);
    }
    snprintf(path, sizeof(path), "%s/bsp/%s.dco", map_root(), name);
    {
        FILE *of = fopen(path, "rb");
        uint32_t head[2];
        if (of && fread(head, 4, 2, of) == 2 && !memcmp(head, "DCOW", 4) && head[1] == counts[2] &&
            (chunk_owner = malloc((size_t)head[1] * 8)) && fread(chunk_owner, 8, head[1], of) == head[1]) {
        } else {
            free(chunk_owner);
            chunk_owner = NULL;
        }
        if (of) fclose(of);
    }
    snprintf(path, sizeof(path), "%s/bsp/%s.dcc", map_root(), name);
    loading_show("Loading collision",path);
    coll_load(path);   /* optional: without it walk mode falls back to the render triangles for floors */
    if (!asset_tag_count()) asset_tagindex_open(map_file("tagindex.bin"));
    if (!map_data()->loaded && map_data_load() == 0 && map_data()->hud_sounds[0] != WPN_NONE)
        hud_sound_set_tags(map_data()->hud_sounds);   /* this map's warning sounds (map.bin) */
    map_far = map_data()->loaded && map_data()->far_clip > 0.0f ? map_data()->far_clip : 90.0f;
    far_gameplay = map_far * draw_scale;
    /* weapon, grenade, actor variant and pickup tables (tools/assets/export_weapons.py); without the file the built-in a10
     * pistol and rifle stand in. Before load_models: the first-person models are found by weapons.bin's tags. */
    if (!weapon_defs_loaded() && weapon_defs_load_file(map_file("weapons.bin")) < 0)
        printf("weapons.bin missing or bad: built-in pistol and rifle only\n");
    if (load_models(name) < 0)
        return -1;
    if (cinema_mode && preload_scene_model_data(stats_scene, (unsigned)loading_bsp) < 0) return -1;
    sky_available = 0;
    space_exterior = !strcmp(name, "a10_space");
    for (uint32_t c = 0; c < counts[1]; c++)
        if (clusters[c].sky >= 0) sky_available = 1;
    trim_scene_textures();
    space_engine_shader = UINT32_MAX;
    space_engine_ready = 0;
    if (!strcmp(name, "a10_space")) {
        for (uint32_t i = 0; i < counts[0]; i++) {
            const char *shader = asset_tag_name(materials[i].shader);
            if (shader && !strcmp(shader, "scenery\\vehicles\\poa\\shaders\\poa engine exhaust")) {
                space_engine_shader = materials[i].shader;
                break;
            }
        }
    }
    loading_textures = 1;
    for (uint32_t i = 0; i < counts[0]; i++) {
        int entry = material_texture[i];
        if (entry < 0 || textures[entry].tried) continue;
        char fallback[32];
        const char *name = asset_tag_name(entries[entry].tag);
        if (!name) {
            snprintf(fallback, sizeof(fallback), "texture tag %lu", (unsigned long)entries[entry].tag);
            name = fallback;
        }
        loading_show("Loading level texture", name);
        texture_for(entry);
    }
    for (uint32_t i = 0; material_detail_texture && i < counts[0]; i++)   /* detail layers: uploaded now, not when first seen */
        for (int l = 0; l < 2; l++) {
            int entry = material_detail_texture[i][l];
            if (entry < 0 || textures[entry].tried) continue;
            const char *name = asset_tag_name(entries[entry].tag);
            loading_show("Loading detail texture", name ? name : "detail map");
            texture_for(entry);
        }
    if (space_engine_shader != UINT32_MAX) {
        for (uint32_t i = 0; i < counts[0]; i++) {
            if (materials[i].shader != space_engine_shader) continue;
            int entry = material_texture[i];
            gpu_texture *t = texture_for(entry);
            if (t) {
                const pak_texture *e = &entries[entry];
                pvr_poly_cxt_t c;
                pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e),
                                 t->mem, PVR_FILTER_BILINEAR);
                c.gen.culling = PVR_CULLING_NONE;
                c.depth.write = PVR_DEPTHWRITE_DISABLE;
                c.blend.src = PVR_BLEND_SRCALPHA;
                c.blend.dst = PVR_BLEND_ONE;
                c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
                pvr_poly_compile(&space_engine_header, &c);
                space_engine_ready = 1;
            }
            break;
        }
    }
    /* Both interior window clusters and exterior shots reference scenario skies. */
    space_stars = space_galaxy = space_nebula = -1;
    space_threshold = space_basis = -1;
    if (sky_available && map_current() == MAP_A10) {   /* a10's space backdrop: its own tag numbers */
        loading_show("Loading space backdrop", "sky\\sky_x10\\sky_x10");
        load_sky_mesh(0, "sky\\space\\space");
        load_sky_mesh(1, "sky\\sky_x10\\sky_x10");
        space_stars = find_entry(5, 0);   /* sky\space\bitmaps\stars */
        space_threshold = find_entry(7, 0); /* sky\planets\threshold space */
        space_basis = find_entry(9, 0);     /* sky\planets\basis space */
        space_galaxy = find_entry(11, 0); /* sky\sky_x10\bitmaps\galaxy */
        space_nebula = space_exterior ? find_entry(17, 0) : -1; /* sky\sky_x10\bitmaps\space */
        if (space_nebula >= 0) {
            loading_show("Loading space backdrop", "sky\\sky_x10\\bitmaps\\space");
            if (!texture_for(space_nebula)) space_nebula = -1;
        }
        if (space_stars >= 0) {
            loading_show("Loading space backdrop", "sky\\space\\bitmaps\\stars");
            if (texture_for(space_stars)) make_space_additive(&space_stars_header, space_stars);
            else space_stars = -1;
        }
        if (space_galaxy >= 0) {
            loading_show("Loading space backdrop", "sky\\sky_x10\\bitmaps\\galaxy");
            if (texture_for(space_galaxy)) make_space_additive(&space_galaxy_header, space_galaxy);
            else space_galaxy = -1;
        }
        if (space_threshold >= 0) {
            loading_show("Loading space planet", "sky\\planets\\threshold space");
            if (!texture_for(space_threshold)) space_threshold = -1;
        }
        if (space_basis >= 0) {
            loading_show("Loading space planet", "sky\\planets\\basis space");
            if (!texture_for(space_basis)) space_basis = -1;
        }
    }
    if (!cinema_mode) {
        preload_model_textures(0);   /* before the cards take VRAM: these would otherwise upload when first seen */
        load_cards();
        resolve_card_requests();
    }
    loading_textures = 0;

    if (max_part_vertices > max_chunk_vertices)
        max_chunk_vertices = max_part_vertices;
    xf = malloc((size_t)max_chunk_vertices * XF_STRIDE * sizeof(float));
    xf_out = malloc(max_chunk_vertices);
    chunk_order = malloc((counts[2] + 1) * sizeof(chunk_key_t));
    if(xf && xf_out && chunk_order && campaign_mode) sample_resource_peaks();
    return xf && xf_out && chunk_order ? 0 : -1;
}

static void unload_models(void);

static void unload_bsp(void) {
    reset_fx_headers();
    coll_free();
    coll_set_extra(NULL);   /* scenery instances belong to this BSP's placements (load_models builds them) */
    objcoll_clear();
    free(bsp); free(material_texture); free(xf); free(xf_out); free(chunk_order);
    free(pvs); free(chunk_owner); free(material_detail_texture);
    free(leaf_clusters); leaf_clusters = NULL; leaf_cluster_count = 0;
    bsp = NULL; material_texture = NULL; xf = NULL; xf_out = NULL;
    material_detail_texture = NULL; detail_layers = NULL;
    chunk_order = NULL; chunk_order_count = 0;
    pvs = NULL; pvs_count = pvs_words = 0; chunk_owner = NULL;
    max_chunk_vertices = 0;
    sky_available = 0; sky_index = -1;
    gsky_free();   /* its texture headers point into the textures this unload frees */
    sky_mesh_ready[0] = sky_mesh_ready[1] = 0;
    space_stars = space_galaxy = space_nebula = -1;
    space_threshold = space_basis = -1;
    space_engine_shader = UINT32_MAX;
    space_engine_ready = 0;
}

static void unload_assets(void) {
    unload_bsp();
    unload_models();
    if (textures)
        for (uint32_t i = 0; i < entry_count; i++)
            if (textures[i].mem) pvr_mem_free(textures[i].mem);
    if (pak) fclose(pak);
    free(entries); free(textures);
    entries = NULL; textures = NULL; pak = NULL; entry_count = 0;
    max_part_vertices = 0;
}

/* Halo-64/OpenCE: collision BSP leaf -> authored structure leaf cluster.
 * Legacy assets without DCLF retain the old bounding-box approximation. */
static int cluster_at(const float p[3]) {
    if (leaf_clusters) {
        int leaf = coll_point_leaf(p);
        return leaf >= 0 && (uint32_t)leaf < leaf_cluster_count ? leaf_clusters[leaf] : -1;
    }
    int home = -1;
    float best = 1e30f;
    for (uint32_t c = 0; c < counts[1]; c++) {
        int inside = 1;
        float vol = 1;
        for (int k = 0; k < 3; k++) {
            if (p[k] < cluster_lo[c][k] || p[k] > cluster_hi[c][k]) { inside = 0; break; }
            vol *= cluster_hi[c][k] - cluster_lo[c][k] + 0.01f;
        }
        if (inside && vol < best) { best = vol; home = (int)c; }
    }
    return home;
}

/* Screen rectangle (view units) of view-space points; 0 when one is in front of the near plane (the eye is at or in the opening:
 * no narrowing, as Xbox Halo keeps the whole region for a portal it cannot project). */
static int screen_rect(const float (*q)[3], int n, float r[4]) {
    float project_x = focal * xsq * (1.0f / 320.0f), project_y = focal * (1.0f / 240.0f);
    r[0] = r[1] = 1e30f; r[2] = r[3] = -1e30f;
    for (int i = 0; i < n; i++) {
        if (q[i][2] < near_z)
            return 0;
        float iz = shz_invf_fsrra(q[i][2]), x = q[i][0] * iz * project_x, y = q[i][1] * iz * project_y;
        if (x < r[0]) r[0] = x;
        if (y < r[1]) r[1] = y;
        if (x > r[2]) r[2] = x;
        if (y > r[3]) r[3] = y;
    }
    return 1;
}

static void portal_walk(int ci, const float r[4], int depth, const uint8_t *pvs_set) {
    if (portal_incomplete)
        return;
    float *cr = cluster_rect[ci];
    if (has_rect[ci] && cr[0] <= r[0] && cr[1] <= r[1] && cr[2] >= r[2] && cr[3] >= r[3])
        return;   /* already seen through at least this much */
    if (!has_rect[ci]) {
        memcpy(cr, r, sizeof(float) * 4);
        has_rect[ci] = 1;
    } else {
        if (r[0] < cr[0]) cr[0] = r[0];
        if (r[1] < cr[1]) cr[1] = r[1];
        if (r[2] > cr[2]) cr[2] = r[2];
        if (r[3] > cr[3]) cr[3] = r[3];
    }
    if (depth >= PORTAL_DEPTH || ++portal_walks > PORTAL_WALK_MAX) {
        portal_incomplete = 1;
        return;
    }
    for (uint32_t p = 0; p < counts[5]; p++) {
        const bsp_portal *pt = &portals[p];
        int other = pt->front == ci ? pt->back : pt->back == ci ? pt->front : -1;
        if (other < 0 || other >= (int)counts[1] || !pvs_set[other] || pt->vert_count < 3 || pt->first_vert + pt->vert_count > counts[6])
            continue;
        float q[16][3], pr[4], nr[4];
        int n = pt->vert_count > 16 ? 16 : (int)pt->vert_count;
        shz_xmtrx_load_3x4(&view_mat);
        for (int k = 0; k < n; k++) {
            const float *v = &portal_verts[(pt->first_vert + k) * 3];
            shz_vec3_t t = shz_xmtrx_transform_point3(shz_vec3_init(v[0], v[1], v[2]));
            q[k][0] = t.x; q[k][1] = t.y; q[k][2] = t.z;
        }
        /* A wholly rearward portal cannot reveal a forward-facing pixel.
         * Straddling the eye/near plane stays conservative. */
        if (pt->vert_count <= 16) {
            int behind = 1;
            for (int k = 0; k < n; k++)
                if (q[k][2] >= 0.0f) { behind = 0; break; }
            if (behind) continue;
        }
        if (pt->vert_count > 16 || !screen_rect((const float (*)[3])q, n, pr)) {
            memcpy(nr, r, sizeof(nr));
        } else {
            nr[0] = pr[0] > r[0] ? pr[0] : r[0];
            nr[1] = pr[1] > r[1] ? pr[1] : r[1];
            nr[2] = pr[2] < r[2] ? pr[2] : r[2];
            nr[3] = pr[3] < r[3] ? pr[3] : r[3];
            if (nr[0] >= nr[2] || nr[1] >= nr[3])
                continue;
        }
        portal_walk(other, nr, depth + 1, pvs_set);
    }
}

static void compute_visibility(void) {
    memset(visible, 0, sizeof(visible));
    int inside_any = 0, home = -1;
    float best = 1e30f;
    if (leaf_clusters) {
        home = cluster_at(cam);
        inside_any = home >= 0;
        if (inside_any && pvs && (uint32_t)home < pvs_count) {
            visible[home] = 1;
            for (uint32_t o = 0; o < pvs_count; o++)
                if (pvs[home * pvs_words + (o >> 5)] >> (o & 31) & 1)
                    visible[o] = 1;
        }
    }
    for (uint32_t c = 0; !leaf_clusters && c < counts[1]; c++) {   /* Legacy assets only: conservative overlapping boxes. */
        int inside = 1;
        float vol = 1;
        for (int k = 0; k < 3; k++) {
            if (cam[k] < cluster_lo[c][k] - 0.02f || cam[k] > cluster_hi[c][k] + 0.02f) { inside = 0; break; }
            vol *= cluster_hi[c][k] - cluster_lo[c][k] + 0.01f;
        }
        if (!inside)
            continue;
        inside_any = 1;
        if (vol < best) { best = vol; home = (int)c; }
        if (pvs && c < pvs_count) {
            visible[c] = 1;
            for (uint32_t o = 0; o < pvs_count; o++)
                if (pvs[c * pvs_words + (o >> 5)] >> (o & 31) & 1)
                    visible[o] = 1;
        }
    }
    if (!inside_any) {   /* outside the level (fly mode): all of it */
        for (uint32_t c = 0; c < counts[1]; c++) visible[c] = 1;
    } else if (!pvs) {   /* no visibility data on the disc: the old guess, the home cluster and what its portals reach in three hops */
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
    /* narrow the PVS (from anywhere in the cluster) to what the portals let through from here and this way */
    portal_rects_on = portal_cull && pvs && inside_any && counts[5] && counts[6];
    if (portal_rects_on) {
        static const float screen[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
        uint8_t pvs_set[256];
        memcpy(pvs_set, visible, sizeof(pvs_set));
        memset(has_rect, 0, sizeof(has_rect));
        portal_walks = 0;
        portal_incomplete = 0;
        if (leaf_clusters)
            portal_walk(home, screen, 0, pvs_set);
        for (uint32_t c = 0; !leaf_clusters && c < counts[1]; c++) {
            int inside = 1;
            for (int k = 0; k < 3 && inside; k++)
                inside = cam[k] >= cluster_lo[c][k] - 0.02f && cam[k] <= cluster_hi[c][k] + 0.02f;
            if (inside)
                portal_walk((int)c, screen, 0, pvs_set);
        }
        if (portal_incomplete) {
            /* Keep the original PVS and disable rectangle rejection this frame.
             * A traversal budget is not evidence that unexplored rooms are hidden. */
            portal_rects_on = 0;
        } else {
            memcpy(visible, has_rect, sizeof(visible));
        }
    }
    memset(vis_bits, 0, sizeof(vis_bits));
    vis64 = 0;
    for (uint32_t c = 0; c < counts[1] && c < 256; c++)
        if (visible[c]) {
            vis_bits[c >> 5] |= 1u << (c & 31);
            if (c < 64) vis64 |= 1ull << c;
        }
}

static int chunk_in_view(const bsp_chunk *c, uint32_t index) {
    /* View-space bounds of the AABB corners against near/far and the four side planes. */
    int out[6] = { 0 };
    float lx = frustum_x, ly = frustum_y;
    float q[8][3];
    shz_xmtrx_load_3x4(&view_mat);
    for (int i = 0; i < 8; i++) {
        shz_vec3_t v = shz_xmtrx_transform_point3(shz_vec3_init(i & 1 ? c->hi[0] : c->lo[0], i & 2 ? c->hi[1] : c->lo[1], i & 4 ? c->hi[2] : c->lo[2]));
        q[i][0] = v.x; q[i][1] = v.y; q[i][2] = v.z;
        float limit_x = v.z * lx, limit_y = v.z * ly;
        out[0] += v.z < near_z; out[1] += v.z > FAR_Z;
        out[2] += v.x < -limit_x; out[3] += v.x > limit_x;
        out[4] += v.y < -limit_y; out[5] += v.y > limit_y;
    }
    for (int k = 0; k < 6; k++)
        if (out[k] == 8)
            return 0;
    float r[4];
    if (!portal_rects_on || counts[1] > 64 || !screen_rect((const float (*)[3])q, 8, r))
        return 1;   /* no rectangles (owners cover 64 clusters), or the box reaches the eye: drawn */
    uint64_t own = chunk_owner ? chunk_owner[index] : 1ull << c->cluster;
    for (uint32_t k = 0; k < counts[1]; k++) {
        if (!(own >> k & 1) || !has_rect[k])
            continue;
        const float *cr = cluster_rect[k];
        if (r[0] < cr[2] && r[2] > cr[0] && r[1] < cr[3] && r[3] > cr[1])
            return 1;
    }
    return 0;
}

/* Detail layer fade (draw_detail, detail_fade.h): detail_offset_n is the current layer's neutral value while draw_detail runs
 * (0.5 for 2ab, 1.0 for ab) and 0 otherwise; emit and strip_put then write oargb = n (1 - colour). detail_fade_p maps eye
 * distance to the fade, set from detail_far each frame. */
static float detail_offset_n;
static detail_fade_t detail_fade_p;

static uint32_t pack_color(const float *v) {
    float r = v[5] > 1 ? 1 : v[5], g = v[6] > 1 ? 1 : v[6], b = v[7] > 1 ? 1 : v[7];
    return ((uint32_t)draw_alpha << 24) | ((uint32_t)(r * 255.0f) << 16) |
           ((uint32_t)(g * 255.0f) << 8) | (uint32_t)(b * 255.0f);
}

static void emit(const float *a, const float *b, const float *c) {
    const float *v[3] = { a, b, c };
    pvr_vertex_t out;
    for (int i = 0; i < 3; i++) {
        float inv = shz_invf_fsrra(v[i][2]);   /* fsrra: 1/sqrt(z^2) */
        out.flags = i == 2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out.argb = pack_color(v[i]);
        out.oargb = detail_offset_n > 0.0f ? detail_fade_offset(v[i][5], detail_offset_n) : 0;
        out.x = 320.0f * rscale + v[i][0] * inv * focal * xsq * rscale;
        out.y = 240.0f * rscale - v[i][1] * inv * focal * rscale;
        out.z = inv;
        out.u = v[i][3];
        out.v = v[i][4];
        pvr_prim(&out, sizeof(out));
    }
    verts_left = verts_left > 3 ? verts_left - 3 : 0;
    frame_vertices += 3;
    frame_triangles++;
}

/* Clip a convex polygon (view space vertices, XF_STRIDE floats each) against one side plane of a widened frustum: keeps the part with
 * k*z - sgn*v[axis] >= 0. Attributes interpolate linearly in view space, which is exact for perspective. */
static int clip_side(float in[][XF_STRIDE], int n, float out[][XF_STRIDE], int axis, float sgn, float k) {
    int m = 0;
    const float *last = in[n - 1];
    float dl = k * last[2] - sgn * last[axis];
    for (int j = 0; j < n; j++) {
        const float *cur = in[j];
        float dc = k * cur[2] - sgn * cur[axis];
        if ((dl >= 0) != (dc >= 0)) {
            float t = dl * shz_invf(dl - dc);
            for (int c = 0; c < XF_STRIDE; c++)
                out[m][c] = last[c] + (cur[c] - last[c]) * t;
            m++;
        }
        if (dc >= 0)
            memcpy(out[m++], cur, XF_STRIDE * sizeof(float));
        last = cur;
        dl = dc;
    }
    return m;
}

/* Near plane clip, then a guard band: a vertex far outside the screen has coordinates the PVR cannot take (a wall beside the
 * camera at the near plane lands thousands of pixels away and the triangle draws wrong), so anything beyond GUARD times the view
 * is cut at those planes too. */
#define GUARD 2.0f
static void clip_emit(const float *p0, const float *p1, const float *p2) {
    const float *in[3] = { p0, p1, p2 };
    float poly[8][XF_STRIDE], tmp[8][XF_STRIDE];
    int count = 0;
    const float *last = in[2];
    for (int j = 0; j < 3; j++) {
        const float *cur = in[j];
        int last_in = last[2] >= near_z, cur_in = cur[2] >= near_z;
        if (last_in != cur_in) {
            float t = (near_z - last[2]) * shz_invf(cur[2] - last[2]);
            for (int k = 0; k < XF_STRIDE; k++)
                poly[count][k] = last[k] + (cur[k] - last[k]) * t;
            poly[count][2] = near_z;
            count++;
        }
        if (cur_in)
            memcpy(poly[count++], cur, XF_STRIDE * sizeof(float));
        last = cur;
    }
    if (count < 3)
        return;
    float kx = GUARD * frustum_x, ky = GUARD * frustum_y;
    int inside = 1;
    for (int i = 0; i < count; i++) {
        float z = poly[i][2];
        if (fabsf(poly[i][0]) > kx * z || fabsf(poly[i][1]) > ky * z)
            inside = 0;
    }
    if (!inside) {
        count = clip_side(poly, count, tmp, 0, 1.0f, kx);
        if (count >= 3) count = clip_side(tmp, count, poly, 0, -1.0f, kx);
        if (count >= 3) count = clip_side(poly, count, tmp, 1, 1.0f, ky);
        if (count >= 3) count = clip_side(tmp, count, poly, 1, -1.0f, ky);
        if (count < 3)
            return;
    }
    for (int i = 1; i + 1 < count; i++)
        emit(poly[0], poly[i], poly[i + 1]);
}

/* Cohen-Sutherland outcode of a view-space vertex against the six planes of the view (near, far, left, right, bottom, top). A triangle
 * whose three vertices share a bit is entirely outside the view and is not submitted: the chunk test is coarse, and every triangle
 * sent to the PVR that nobody sees spends the list's vertex budget (30000 vertices, ~10000 triangles), after which whatever is drawn
 * last, objects and far floor, is simply missing. */
#define OUT_PLANES 63   /* the six view planes; a triangle with one of them shared by all three corners is not drawn */
#define OUT_NEAR 1
#define OUT_GUARD 64    /* past the guard band: the triangle needs clip_emit */
static uint8_t outcode(float x, float y, float z) {
    float kx = frustum_x, ky = frustum_y;
    return (uint8_t)((z < near_z) | ((z > FAR_Z) << 1) | ((x < -kx * z) << 2) | ((x > kx * z) << 3) | ((y < -ky * z) << 4) | ((y > ky * z) << 5) |
                     ((fabsf(x) > GUARD * kx * z || fabsf(y) > GUARD * ky * z) << 6));
}

/* PVR strips: a vertex is held back until the next one is known, so the last of a strip can be sent with the end of strip flag.
 * A strip of n triangles costs n + 2 vertices of the list's budget instead of 3n (halo-64 draws the level as strips too). */
static pvr_vertex_t strip_pending __attribute__((aligned(32)));
static int strip_open;

static void strip_end(void) {
    if (strip_open) {
        strip_pending.flags = PVR_CMD_VERTEX_EOL;
        pvr_prim(&strip_pending, sizeof(strip_pending));
        strip_open = 0;
    }
}

static void strip_put(const float *v) {
    if (strip_open)
        pvr_prim(&strip_pending, sizeof(strip_pending));
    float inv = shz_invf_fsrra(v[2]);
    strip_pending.flags = PVR_CMD_VERTEX;
    strip_pending.argb = pack_color(v);
    strip_pending.oargb = detail_offset_n > 0.0f ? detail_fade_offset(v[5], detail_offset_n) : 0;
    strip_pending.x = 320.0f * rscale + v[0] * inv * focal * xsq * rscale;
    strip_pending.y = 240.0f * rscale - v[1] * inv * focal * rscale;
    strip_pending.z = inv;
    strip_pending.u = v[3];
    strip_pending.v = v[4];
    strip_open = 1;
    verts_left = verts_left > 1 ? verts_left - 1 : 0;
    frame_vertices++;
}

/* Back-face test in view space (eye at the origin; x right, y up, z forward is left-handed, the world is right-handed): a triangle
 * wound front = (b-a)x(c-a) along its normal (convert_bsp.py / convert_models.py orient()) faces the eye when a.(b x c) > 0.
 * Halo culls back faces (Xbox D3D, and halo-64 on the RSP); the PVR would cull them too, but only after they took vertex buffer
 * space, so they are dropped here, before the list budget is spent on them. */
static inline int back_facing(const float *a, const float *b, const float *c) {
    /* SH4ZAM's SH4 triple backend currently has the opposite sign to its SW
     * backend; cross + dot keeps the source winding on both targets. */
    shz_vec3_t normal=shz_vec3_cross(shz_vec3_init(b[0],b[1],b[2]),
                                     shz_vec3_init(c[0],c[1],c[2]));
    return shz_vec3_dot(shz_vec3_init(a[0],a[1],a[2]),normal) <= 0.0f;
}

/* Detail mode (draw_detail): the chunk again under a detail layer header. UVs are the base UVs times the layer scale, less the
 * whole texels of the chunk's first vertex (floats lose UV precision at scale 300; the map repeats, so the offset is invisible).
 * Vertex colour 1 - f (detail_fade.h: white up to 0.7 x detail_far, then fading to the offset), no flashlight (the base pass
 * already lit it: sampling again would double-count the light around the player). Positions and clipping are the base pass's,
 * so z matches it exactly. detail_xf_chunk: xf already holds this chunk's view-space vertices (the second layer only rewrites
 * the UVs; the fade colour depends on distance alone, so it stays, and the layer's n goes in through detail_offset_n). */
static int detail_mode;
static float detail_su, detail_sv;
static const bsp_chunk *detail_xf_chunk;

/* Transform one chunk into view space and submit its triangles; vertex colour = baked lighting. */
static void draw_chunk(const bsp_chunk *c) {
    const bsp_vertex *src = &vertices[c->first_vertex];
    if (detail_mode) {
        frame_detail_chunks++;
        float fu = floorf(src[0].u * detail_su), fv = floorf(src[0].v * detail_sv);
        if (detail_xf_chunk == c) {
            for (uint32_t i = 0; i < c->vertex_count; i++) {
                float *o = &xf[i * XF_STRIDE];
                o[3] = src[i].u * detail_su - fu;
                o[4] = src[i].v * detail_sv - fv;
            }
        } else {
            shz_xmtrx_load_3x4(&view_mat);
            for (uint32_t i = 0; i < c->vertex_count; i++) {
                float *o = &xf[i * XF_STRIDE];
                shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z));
                o[0] = p.x; o[1] = p.y; o[2] = p.z;
                xf_out[i] = outcode(p.x, p.y, p.z);
                o[3] = src[i].u * detail_su - fu;
                o[4] = src[i].v * detail_sv - fv;
                o[5] = o[6] = o[7] = detail_fade_colour(detail_fade_at(detail_fade_p, shz_vec3_magnitude(p)));
            }
            detail_xf_chunk = c;
        }
    } else {
        frame_transforms += c->vertex_count;
        const int additive = materials[c->material].kind == 2;
        const int floor_on = flash_active();
        shz_xmtrx_load_3x4(&view_mat);
        for (uint32_t i = 0; i < c->vertex_count; i++) {
            float *o = &xf[i * XF_STRIDE];
            shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z));
            o[0] = p.x; o[1] = p.y; o[2] = p.z;
            xf_out[i] = outcode(p.x, p.y, p.z);
            o[3] = src[i].u;
            o[4] = src[i].v;
            if (materials[c->material].kind == 4) {
                /* Reflection-only glass has no 2D texture.  Its faint tint lets
                 * the bridge beyond the window remain visible. */
                o[5] = .68f; o[6] = .78f; o[7] = .88f;
            } else if (space_engine_ready && materials[c->material].shader == space_engine_shader) {
                /* Halo's volumetric engine exhaust is self-lit, not baked BSP light. */
                o[5] = 0.56f; o[6] = 0.83f; o[7] = 1.0f;
            } else if (use_lighting) {
                float r = ((src[i].argb >> 16) & 255) * (brightness / 255.0f);
                float g = ((src[i].argb >> 8) & 255) * (brightness / 255.0f);
                float b = (src[i].argb & 255) * (brightness / 255.0f);
                if (!additive) {   /* additive surfaces keep their baked colour: black adds nothing */
                    flashlight_sample(&flash, p.x, p.y, p.z, (r + g + b) * (1.0f / 3.0f));   /* how dark is it around the player */
                    if (floor_on) flashlight_floor(&r, &g, &b);
                    if (flash.power > 0.0f) {
                        float f = flashlight_term(&flash, p.x, p.y, p.z);
                        r += f; g += f; b += f;   /* the ligh tag colour is white */
                    }
                }
                o[5] = r; o[6] = g; o[7] = b;
            } else {
                o[5] = o[6] = o[7] = 1.0f;
            }
        }
    }
    const uint16_t *idx = &indices[c->first_index];
    int cull = bsp_wound && !materials[c->material].two_sided;
    if (bsp_strips) {
        /* Strip triangle k is (s[k], s[k+1], s[k+2]), odd ones turned round. Consecutive drawn triangles that need no clipping
         * continue one PVR strip (one vertex each); a culled one ends it, one needing clip_emit is sent on its own. */
        for (uint32_t i = 0; i < c->index_count && verts_left > 6;) {
            uint32_t n = idx[i++];
            const uint16_t *st = &idx[i];
            i += n;
            if (i > c->index_count)
                break;
            int run = 0;
            for (uint32_t k = 0; k + 2 < n && verts_left > 6; k++) {
                const float *a = &xf[st[k] * XF_STRIDE], *b = &xf[st[k + 1] * XF_STRIDE], *cc = &xf[st[k + 2] * XF_STRIDE];
                uint8_t oa = xf_out[st[k]], ob = xf_out[st[k + 1]], oc = xf_out[st[k + 2]];
                if ((oa & ob & oc & OUT_PLANES) || (cull && ((k & 1) ? back_facing(b, a, cc) : back_facing(a, b, cc)))) {
                    if (run) { strip_end(); run = 0; }
                    continue;
                }
                if ((oa | ob | oc) & (OUT_NEAR | OUT_GUARD)) {
                    if (run) { strip_end(); run = 0; }
                    if (k & 1) clip_emit(b, a, cc); else clip_emit(a, b, cc);
                    continue;
                }
                if (!run) {
                    strip_put(a);
                    strip_put(b);
                    run = 1;
                }
                strip_put(cc);
                frame_triangles++;
            }
            if (run)
                strip_end();
        }
        return;
    }
    for (uint32_t i = 0; i + 2 < c->index_count && verts_left > 6; i += 3) {
        if (xf_out[idx[i]] & xf_out[idx[i + 1]] & xf_out[idx[i + 2]] & OUT_PLANES)
            continue;
        if (cull && back_facing(&xf[idx[i] * XF_STRIDE], &xf[idx[i + 1] * XF_STRIDE], &xf[idx[i + 2] * XF_STRIDE]))
            continue;
        clip_emit(&xf[idx[i] * XF_STRIDE], &xf[idx[i + 1] * XF_STRIDE], &xf[idx[i + 2] * XF_STRIDE]);
    }
}

static void set_camera(void) {
    frustum_x = 320.0f * shz_invf_fsrra(focal * xsq);
    frustum_y = 240.0f * shz_invf_fsrra(focal);
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch);
    float cy = y.cos, sy = y.sin, cp = p.cos, sp = p.sin;
    fwd_axis[0] = cp * cy; fwd_axis[1] = cp * sy; fwd_axis[2] = sp;
    right_axis[0] = sy; right_axis[1] = -cy; right_axis[2] = 0;
    up_axis[0] = -sp * cy; up_axis[1] = -sp * sy; up_axis[2] = cp;
    if(camera_roll!=0) {
        shz_sincos_t r=shz_sincosf(camera_roll);
        for(int k=0;k<3;k++) {
            float old=right_axis[k];right_axis[k]=old*r.cos+up_axis[k]*r.sin;
            up_axis[k]=up_axis[k]*r.cos-old*r.sin;
        }
    }
    /* view = rows right, up, forward; column major 3x4 (axes images, then the position) */
    float *e = view_mat.elem;
    e[0] = right_axis[0]; e[1] = up_axis[0]; e[2] = fwd_axis[0];
    e[3] = right_axis[1]; e[4] = up_axis[1]; e[5] = fwd_axis[1];
    e[6] = right_axis[2]; e[7] = up_axis[2]; e[8] = fwd_axis[2];
    shz_vec3_t shift = shz_vec3_neg(shz_vec3_dot3(shz_vec3_init(cam[0], cam[1], cam[2]),
        shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]),
        shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]),
        shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2])));
    e[9] = shift.x; e[10] = shift.y; e[11] = shift.z;
}


/* ---- placed models, rest pose (tools/assets/convert_models.py, convert_placements.py) ---- */
/* MODEL_FAR and CARD_FAR are the base ranges times the VIDEO draw distance (video_apply_options). */
#define MODEL_FAR_BASE 15.0f
static float model_far = MODEL_FAR_BASE;
#define MODEL_FAR model_far
#define MODEL_LOD_PIXELS 48.0f    /* an object whose bounding radius is under this many pixels on screen uses its far version */
#define MODEL_ANIM_FAR 22.0f   /* animated bipeds beyond this stay in the bind pose */
/* Impostor cards (impostor.c, docs/IMPOSTORS.md): an object with one is drawn out to the far plane instead of MODEL_FAR, as a
 * card once it is small on screen, past MODEL_FAR, or behind the objects that spent the mesh budget (impostor_choose). */
#define CARD_FAR_BASE 88.0f
static float card_far = CARD_FAR_BASE;
#define CARD_FAR card_far
/* VIDEO MORE object detail (video_apply_options): far mesh and card thresholds for impostor_choose. High is the old fixed set. */
static const impostor_detail_t *object_detail = &impostor_detail_levels[IMPOSTOR_DETAIL_LEVELS - 1];
#define CARD_BIAS 0.5f   /* cards are pulled this much of their half size toward the eye: objects set in walls stay whole */
/* Objects are drawn before the world but may spend only this many of a list's vertices: a room of cryotubes (1600 triangles each
 * near) took the whole budget and the floor, sorted last, was dropped. Nearest first; once half of it is spent the rest are drawn
 * in their far versions (a quarter of the polygons), then nothing. */
#define OBJECT_VERTEX_BUDGET (LIST_VERTEX_BUDGET * 2 / 5)
/* LOD pressure: when the opaque list ran out, or used more than LOD_PRESSURE_ON of its budget, every object that is not a hero
 * asset (HERO_MODELS) is drawn in its far version however close it is. It stays on until the list has used under LOD_PRESSURE_OFF
 * for LOD_PRESSURE_HOLD frames in a row, so objects do not flip between versions every frame. */
#define LOD_PRESSURE_ON  (LIST_VERTEX_BUDGET * 85 / 100)
#define LOD_PRESSURE_OFF (LIST_VERTEX_BUDGET * 60 / 100)
#define LOD_PRESSURE_HOLD 60
static int lod_pressure, lod_calm_frames;
/* Hero assets keep their near version under pressure (the first-person gun and hands are drawn apart and never switch). */
static const char *const HERO_MODELS[] = {
    "characters\\cortana\\cortana", "characters\\captain\\captain", "characters\\cyborg\\cyborg",
    "scenery\\halo\\halo",
};

/* Model part flag (convert_models.py CINEMATIC_ONLY): drawn in cutscenes only. OpenCE models.c draws every part of the chosen
 * detail level; the port drops the Chief baked into every a10 cryotube in gameplay, where he is never in one and eight tubes in a
 * room spent the object vertex budget on him. */
#define PART_CINEMATIC_ONLY 0x8000u

typedef struct motion_card {
    struct motion_card *next;
    unsigned clip;
    uint8_t *data;
    impostor_motion_t motion;
    pvr_ptr_t mem;
    pvr_poly_hdr_t hdr;
    uint32_t bytes, metadata_bytes;
} motion_card_t;

/* DCMD v2 detail table (convert_models.py detail_entry; docs/DETAIL_MAPS.md): one per shader, resolved at load. OpenCE
 * rasterizer_xbox_models.c:214-252 draws a soso shader's detail map in the model pass, uv = the map-scaled base uv times
 * (detail_map_scale, detail_map_scale * v_scale) (:2107-2109); su / sv fold the shader's map scale in, so the runtime takes the
 * base uv it already draws times su / sv. Only eligible entries (kind 0, 2ab or ab, no mask) get a pak entry. */
#define MODEL_DETAIL_ENTRY 20          /* "<I3fBBH": tag, su, sv, far_sq, func, mask, flags */
#define MODEL_DETAIL_ELIGIBLE 1        /* flags bit 0 */
typedef struct { int tex; float su, sv, far_sq; uint8_t func; } model_detail_t;

typedef struct {
    uint8_t *data;
    uint16_t nodes, markers, regions, perms, shaders, geoms, parts;
    uint32_t off[9];            /* nodes, regions, perms, markers, shaders, geoms, parts, vertices, indices */
    float uscale, vscale, radius, lo[3], hi[3];
    uint32_t tag;
    int *tex;                   /* pak entry per shader, -1 none */
    uint8_t *kind;              /* per shader: 0 opaque, else blended */
    uint8_t *cull;              /* per shader: back faces culled (model version 1 and the shader not two sided) */
    uint8_t *num_limit;         /* per shader: numeric counter limit of a digit display (weapon ammo / compass), 0 none */
    uint8_t *num_digit;         /* per shader: its digit position (the shader permutation) */
    uint32_t *num_base;         /* per shader: the digit bitmap tag, one bitmap per digit */
    uint8_t *num_frames;        /* per shader: the bitmaps of num_base (load time scan; the pak lists them contiguous, in data index order) */
    int *num_first;             /* per shader: pak entry of the first of them */
    model_detail_t *detail;     /* per shader detail layer (tex -1: none); NULL for v1 blobs and models without an eligible one */
    struct graph *graph;        /* the animation graph this model's nodes are mapped onto (NULL: no animations) */
    rig_t *rig;
    uint8_t *cinema_blob;       /* source cutscene clips, separate from gameplay idle graph */
    uint32_t cinema_crc;
    uint32_t model_crc;
    anim_set_t cinema_set;
    rig_t *cinema_rig;
    int idle;                   /* animation index of the standing idle, -1 none */
    int move;                   /* matching seat/weapon move-front, -1 none */
    int16_t device_position_anim, device_power_anim;   /* machine graphs: DCN2 overlay indices (anims.pak DCDV), -1 none */
    uint8_t has_opaque, has_translucent;   /* some shader of each kind: a pass without parts is skipped */
    uint8_t hero;               /* one of HERO_MODELS: keeps its near version under LOD pressure */
    uint8_t distant;            /* Halo: space-scale geometry, no port distance cutoff */
    uint8_t cortana;            /* additive hologram keeps its source colour */
    uint8_t character;          /* character model; cutscenes keep its mesh */
    uint8_t vehicle;            /* includes vehicle models placed as scenery */
    uint8_t card_required;      /* cutscene vehicles; gameplay keeps prop policy */
    uint8_t card_tried;         /* impostors.pak looked up (load_cards) */
    uint8_t card_only;          /* has a cutscene atlas row; failed upload cannot fall back to a mesh */
    uint8_t cinematic_card_requested; /* explicit actor card override from the editor */
    uint8_t cinematic_mesh_requested; /* another actor with the same model still needs its mesh */
    uint8_t placement_card;     /* some .pl placement (byte 29 == 2) asks for a card; vehicles ignore it */
    uint8_t placement_mesh;     /* some .pl placement of the model keeps its mesh (byte 29 != 2) */
    uint8_t card_fail;          /* IMPOSTOR_ATLAS_* reason the static atlas is not resident (load_cards) */
    uint8_t card_degraded;      /* card request unsatisfied: its placements draw as meshes (resolve_card_requests) */
    uint8_t movie_star_model;   /* some source actor of this type calls object_beautify; reserve its mesh textures */
    uint8_t scene_actor_model;  /* source cutscene actor, ahead of incidental BSP props in the card budget */
    impostor_t *card;           /* baked views (impostor.c); NULL: no card, the mesh rules alone */
    pvr_ptr_t card_mem;         /* its atlas in VRAM, card_bytes long */
    uint32_t card_bytes;
    pvr_poly_hdr_t card_hdr;    /* translucent list, blended */
    motion_card_t *motion_cards;
    uint8_t motion_tried;
    uint8_t held_card;          /* gameplay: an armed actor of this BSP holds this weapon model (its atlas is made resident) */
    uint8_t hand_ok, hand_node; /* an actor variant's hand marker resolved on this model: its node and bind[node] * marker */
    anim_mat_t hand_local;
    int16_t stance_idle[WPN_TYPES + 1], stance_move[WPN_TYPES + 1];   /* per weapon kind, [WPN_TYPES] unarmed; -1: idle/move */
} model_t;
/* An antr graph from anims.pak, shared by every model over it (a biped and its twin, the gun and the hands). */
typedef struct graph { uint32_t tag; uint8_t *blob; anim_set_t set; } graph_t;
#define MAX_GRAPHS 32   /* a10 + machine graphs; the largest anims.pak (d40) holds 28 graphs in all */
typedef struct { uint16_t model; int16_t cluster, device, actor, variant; uint8_t hidden, kind, cinema_anim, movie_star, non_speaking, representation; uint16_t cull; uint32_t reach[8]; float pos[3], r[9], scale; animator_t anim; } placement_t;

static model_t *models;
static FILE *model_pak;
static uint32_t *model_index;
static uint32_t model_index_count;
static model_t *viewmodel;   /* first-person pistol, one of models[] */
static model_t *armsmodel;   /* first-person hands, animated by the pistol's graph */
#define FP_KINDS 2             /* first-person rigs loaded: pistol and rifle (the plasma rigs come with the player plasma weapons) */
#define MODEL_EXTRA (2 * FP_KINDS)   /* first-person weapons and their separately mapped hands */
static model_t *gun_models[WPN_TYPES], *hand_models[WPN_TYPES];
_Static_assert(WPN_TYPES == GP_WEAPON_KINDS, "gameplay pickups are indexed by weapon kind");
/* Held weapons (docs/IMPOSTORS.md): each weapon kind's third person model as actors carry it (-1 none in this BSP), and this
 * frame's held cards, captured by the opaque model pass at the actor's hand, drawn on the translucent list. */
static int16_t held_models[WPN_TYPES] = { -1, -1, -1, -1 };
typedef struct { uint16_t model; float pos[3], r[9]; } held_card_t;
static held_card_t held_cards[GP_MAX_ACTORS];
static uint32_t held_count;
static uint32_t model_count;
static uint32_t model_capacity,placement_capacity;
static placement_t *placements;
static uint32_t placement_count;
static uint32_t static_placement_count;
static chunk_key_t *placement_order;   /* this pass's candidate objects, nearest first */
static uint16_t *card_queue;           /* this frame's objects drawn as cards (opaque pass decides, translucent list draws) */
static uint8_t *placement_card;        /* per placement: a card this frame, so the translucent pass skips its mesh parts */
static uint32_t card_count;
/* Object detail (draw_detail): placements the opaque model pass drew whole as unposed meshes within the detail distance, nearest
 * first, with the LOD it drew. draw_detail lays the detail layers over exactly those parts (same draw_part, same z). */
#define MODEL_DETAIL_MAX 64
#define MODEL_DETAIL_VERTEX_BUDGET 3000   /* TR list vertices object detail may spend, ahead of the BSP detail */
typedef struct { uint16_t placement; uint8_t lod; float near_sq; } model_detail_queue_t;
static model_detail_queue_t model_detail_queue[MODEL_DETAIL_MAX];
static uint32_t model_detail_count;
static float model_detail_near_sq;   /* the placement being drawn: squared distance to its bounding sphere (per-shader far_sq cut) */

static graph_t graphs[MAX_GRAPHS];
static int graph_count;

static uint32_t card_vram;   /* bytes of impostor atlases resident */
static uint32_t motion_card_ram;
/* Release a model's static atlas and scripted clip atlases (free_model, and a degraded card request returning its VRAM
 * for the mesh textures). */
static void free_cards(model_t *m) {
    while (m->motion_cards) {
        motion_card_t *card = m->motion_cards;
        m->motion_cards = card->next;
        pvr_mem_free(card->mem); card_vram -= card->bytes;
        motion_card_ram -= card->metadata_bytes;
        free(card->data); free(card);
    }
    if (m->card_mem) { pvr_mem_free(m->card_mem); card_vram -= m->card_bytes; m->card_mem = NULL; m->card_bytes = 0; }
    free(m->card);
    m->card = NULL;
}

static void free_model(model_t *m) {
    free_cards(m);
    free(m->data); free(m->tex); free(m->kind); free(m->cull); free(m->num_limit); free(m->num_digit); free(m->num_base); free(m->num_frames); free(m->num_first); free(m->detail); free(m->rig);
    /* cinema_blob points into the scene-wide preload, freed after the scene. */
    free(m->cinema_rig);
}

static void close_anims(void);

static void unload_models(void) {
    for (uint32_t i = 0; i < model_count; i++) {
        free_model(&models[i]);
    }
    for (int i = 0; i < graph_count; i++)
        free(graphs[i].blob);
    close_anims();
    if (model_pak) fclose(model_pak);
    free(model_index);
    model_pak = NULL; model_index = NULL; model_index_count = 0;
    graph_count = 0;
    free(models); free(placements); free(placement_order); free(card_queue); free(placement_card);
    models = NULL; placements = NULL; placement_order = NULL; card_queue = NULL; placement_card = NULL;
    card_count = 0;
    model_detail_count = 0;
    lod_pressure = lod_calm_frames = 0; viewmodel = armsmodel = NULL; model_count = placement_count = 0;
    memset(gun_models,0,sizeof(gun_models)); memset(hand_models,0,sizeof(hand_models));
    for(unsigned k=0;k<WPN_TYPES;k++) held_models[k]=-1;
    held_count=0;
    static_placement_count=0;
    model_capacity=placement_capacity=0;
}

/* Keep shared model/sky textures, discard only outgoing BSP-only textures.
 * Incoming actor models are discovered BEFORE this sweep, so their shared
 * textures survive even when first encountered as a previous BSP material.
 * Cutscenes rebuild mesh residency after cards; keep only BSP/sky textures here. */
static int vehicle_card(const model_t *m);          /* both defined with the card residency policy, below load_cards */
static int model_mesh_requested(const model_t *m);
static void trim_scene_textures(void) {
    for (uint32_t i = 0; i < entry_count; i++) {
        uint32_t tag = entries[i].tag;
        int keep = (map_current() == MAP_A10 && (tag == 5 || tag == 7 || tag == 9 || tag == 11 || tag == 17)) ||   /* a10 space backdrop */
                   gsky_uses((int)i);   /* the resident sky model's textures */
        for (uint32_t j = 0; !keep && j < counts[0]; j++)
            keep = material_texture[j] == (int)i ||
                   (material_detail_texture && (material_detail_texture[j][0] == (int)i || material_detail_texture[j][1] == (int)i));
        for (uint32_t j = 0; !keep && !cinema_mode && j < model_count; j++)
            for (unsigned k = 0; !keep && (!vehicle_card(&models[j]) || model_mesh_requested(&models[j])) && k < models[j].shaders; k++)
                keep = models[j].tex[k] == (int)i || (models[j].num_limit[k] && models[j].num_base[k] == tag) ||   /* digit and compass frames stay resident: no upload burst after a trim */
                       (models[j].detail && models[j].detail[k].tex == (int)i);   /* DCMD v2 object detail layers */
        if (!keep) {
            if (textures[i].mem) pvr_mem_free(textures[i].mem);
            memset(&textures[i], 0, sizeof(textures[i]));
        } else if (!textures[i].mem) {
            /* A previous allocation failure is not a resident texture. */
            textures[i].tried = 0;
        }
    }
}

/* DCPL byte 29: 0 default, 1 mesh, 2 card. Anything else is ignored. A vehicle's default is a card (its mesh textures are
 * the VRAM problem); 1 draws its mesh anyway, the user's choice in dce-map-editor (OpenCE's only behaviour). */
static uint8_t placement_representation(uint8_t byte) { return byte <= 2 ? byte : 0; }

static void rotation(float yaw, float pitch, float roll, float *r) {
    shz_sincos_t a = shz_sincosf(yaw), b = shz_sincosf(pitch), c = shz_sincosf(roll);
    float cy = a.cos, sy = a.sin, cp = b.cos, sp = b.sin, cr = c.cos, sr = c.sin;
    /* Rz(yaw) * Ry(pitch) * Rx(roll) */
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

/* anims.pak 'DCAP': baked skeleton animations by model tag (tools/assets/convert_anims.py). */
static FILE *anim_pak;
static uint32_t anim_count, *anim_table;   /* {model tag, offset, size} x anim_count */

static void open_anims(void) {
    if (anim_pak) return;
    uint32_t head[2];
    loading_show("Opening animation index","anims.pak");
    anim_pak = fopen(map_file("anims.pak"), "rb");
    if (!anim_pak || !read_at(anim_pak, 0, head, 8) || memcmp(head, "DCAP", 4) || head[1] > 256 ||
        !(anim_table = malloc(head[1] * 12 + 4)) || !loading_read(anim_pak, 8, anim_table, head[1] * 12)) {
        if (anim_pak) fclose(anim_pak);
        anim_pak = NULL;
        free(anim_table);
        anim_table = NULL;
        return;
    }
    anim_count = head[1];
}

static void close_anims(void) {
    if (anim_pak) fclose(anim_pak);
    free(anim_table);
    anim_pak = NULL; anim_table = NULL; anim_count = 0;
}

static const uint8_t *anim_entry(uint32_t key, uint32_t *size, uint32_t *offset) {
    for (uint32_t i = 0; anim_pak && i < anim_count; i++)
        if (anim_table[i * 3] == key) {
            *offset = anim_table[i * 3 + 1];
            *size = anim_table[i * 3 + 2];
            return (const uint8_t *)1;
        }
    return NULL;
}

#define GRAPH_KEY 0x80000000u
static graph_t *load_graph(uint32_t antr_tag) {
    for (int i = 0; i < graph_count; i++)
        if (graphs[i].tag == antr_tag)
            return &graphs[i];
    uint32_t size, offset;
    if (graph_count >= MAX_GRAPHS || !anim_entry(GRAPH_KEY | antr_tag, &size, &offset))
        return NULL;
    graph_t *g = &graphs[graph_count];
    g->blob = memalign(32, (size + 31) & ~31u);
    loading_show("Loading animation",asset_tag_name(antr_tag));
    if (!g->blob || !loading_read(anim_pak, offset, g->blob, size) || anim_set_init(&g->set, g->blob, size)) {
        free(g->blob);
        return NULL;
    }
    g->tag = antr_tag;
    graph_count++;
    return g;
}

/* Attach the model's graph and skeleton map ('DCAR', see convert_anims.py) when anims.pak has them. */
static void load_anims(model_t *m, uint32_t key) {
    uint32_t size, offset;
    uint8_t map[ANIM_MAX_NODES + 12];
    m->idle = m->move = -1;
    m->device_position_anim = m->device_power_anim = -1;
    for (int k = 0; k <= WPN_TYPES; k++) m->stance_idle[k] = m->stance_move[k] = -1;
    if (!anim_entry(key, &size, &offset) || size > sizeof(map) || !read_at(anim_pak, offset, map, size) || memcmp(map, "DCAR", 4))
        return;
    uint32_t antr;
    uint16_t count;
    memcpy(&antr, map + 4, 4);
    memcpy(&count, map + 8, 2);
    graph_t *g = load_graph(antr);
    if (!g || count != m->nodes || count > ANIM_MAX_NODES)
        return;
    m->rig = malloc(sizeof(rig_t));
    if (!m->rig || rig_init(m->rig, m->data + m->off[0], m->nodes, map + 12)) {
        free(m->rig);
        m->rig = NULL;
        return;
    }
    m->graph = g;
    m->idle = anim_find_idle(&g->set);
    m->move = anim_find_related(&g->set, m->idle, "move-front");
    /* A machine's devices[0] position and power overlays (DCDV, OpenCE devices.c device_preprocess_node_orientations). */
    uint8_t dv[16];
    int16_t dpos, dpow;
    if (anim_entry(ANIM_DEVICE_KEY | antr, &size, &offset) && size <= sizeof(dv) && read_at(anim_pak, offset, dv, size) &&
        anim_device_find(dv, size, &dpos, &dpow) == 0) {
        if (dpos >= 0 && dpos < g->set.anim_count) m->device_position_anim = dpos;
        if (dpow >= 0 && dpow < g->set.anim_count) m->device_power_anim = dpow;
    }
    /* The stand seat's weapon class clips by weapon label (anims.pak DCWC, units.c:8151): an actor holding a rifle stands and
     * walks in the rifle class. m->idle / m->move stay the defaults (static placements, cutscenes, card bakes use them). */
    static uint8_t stance[1024];
    if (!anim_entry(ANIM_STANCE_KEY | antr, &size, &offset) || size > sizeof(stance) || !read_at(anim_pak, offset, stance, size))
        return;
    for (unsigned k = 0; k <= WPN_TYPES; k++) {
        const wpn_def_t *d = k < WPN_TYPES ? weapon_def(k) : NULL;
        if (d && d->tag == WPN_NONE) continue;   /* no such weapon in this table: its empty label is not "unarmed" */
        int16_t idle, move;
        if (anim_stance_find(stance, size, d ? d->label : "", d ? sizeof(d->label) : 0, &idle, &move) < 0) continue;
        if (idle >= 0 && idle < g->set.anim_count) m->stance_idle[k] = idle;
        if (move >= 0 && move < g->set.anim_count) m->stance_move[k] = move;
    }
}

/* DCMD version 2: @72 detail_off, @76 detail_count (= shaders), MODEL_DETAIL_ENTRY bytes each. -> the per shader layers with
 * their pak entries, or NULL: a v1 blob (custom_models.py), a table out of bounds or no eligible entry, and the model draws as
 * before with no detail layer. The converter's eligibility is checked again (kind 0, the opaque pass; 2ab or ab; no mask). */
static model_detail_t *load_model_detail(const uint8_t *d, uint32_t size, uint16_t version, unsigned shaders, const uint8_t *kind) {
    uint32_t detail_off = 0, detail_count = 0;
    if (version >= 2 && size >= 80) {
        memcpy(&detail_off, d + 72, 4);
        memcpy(&detail_count, d + 76, 4);
    }
    if (!detail_count || detail_count != shaders || detail_off < 80 || detail_off > size ||
        (size - detail_off) / MODEL_DETAIL_ENTRY < detail_count)
        return NULL;
    model_detail_t *dt = malloc(shaders * sizeof(model_detail_t));
    int any = 0;
    for (unsigned i = 0; dt && i < shaders; i++) {
        const uint8_t *e = d + detail_off + i * MODEL_DETAIL_ENTRY;
        uint32_t tag;
        uint16_t flags;
        memcpy(&tag, e, 4);
        memcpy(&dt[i].su, e + 4, 4);
        memcpy(&dt[i].sv, e + 8, 4);
        memcpy(&dt[i].far_sq, e + 12, 4);
        dt[i].func = e[16];
        memcpy(&flags, e + 18, 2);
        int ok = (flags & MODEL_DETAIL_ELIGIBLE) && tag != DETAIL_NONE && dt[i].func <= DETAIL_FUNC_MUL && e[17] == 0 &&
                 kind[i] == 0 && dt[i].far_sq > 0.0f;
        dt[i].tex = ok ? find_entry(tag, 0) : -1;
        any |= dt[i].tex >= 0;
    }
    if (!any) { free(dt); dt = NULL; }
    return dt;
}

static int load_model(model_t *m, FILE *pakf, uint32_t offset, uint32_t size) {
    m->data = memalign(32, (size + 31) & ~31u);
    if (!m->data || !loading_read(pakf, offset, m->data, size) || memcmp(m->data, "DCMD", 4))
        return -1;
    const uint8_t *d = m->data;
    m->model_crc = impostor_crc32(d, size);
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
    m->cull = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_limit = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_digit = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_base = calloc(m->shaders ? m->shaders : 1, sizeof(uint32_t));
    m->num_frames = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_first = calloc(m->shaders ? m->shaders : 1, sizeof(int));
    if (!m->tex || !m->kind || !m->cull || !m->num_limit || !m->num_digit || !m->num_base || !m->num_frames || !m->num_first)
        return -1;
    for (unsigned i = 0; i < m->shaders; i++) {
        const uint8_t *sh = d + m->off[4] + i * 16;
        uint16_t kind, permutation;
        uint32_t base, flags;
        memcpy(&permutation, sh + 4, 2);
        memcpy(&kind, sh + 6, 2);
        memcpy(&base, sh + 8, 4);
        memcpy(&flags, sh + 12, 4);
        if ((flags & 2) && base != 0xFFFFFFFFu) {   /* numeric digits: convert_models.py shader flags */
            /* the digit bitmaps: one scan here instead of two per part per frame. Digit k must be entry first + k (the pak lists a
             * tag's bitmaps in data index order); anything else leaves the shader on its static bitmap. */
            uint32_t first = entry_count, frames = 0;
            for (uint32_t k = 0; k < entry_count; k++)
                if (entries[k].tag == base) { if (!frames) first = k; frames++; }
            int contiguous = frames > 0 && frames < 256;
            for (uint32_t d = 0; contiguous && d < frames; d++)
                contiguous = first + d < entry_count && entries[first + d].tag == base && entries[first + d].data_index == d;
            if (contiguous) {
                m->num_limit[i] = (uint8_t)(flags >> 8);
                m->num_digit[i] = (uint8_t)(permutation > 255 ? 255 : permutation);
                m->num_base[i] = base;
                m->num_frames[i] = (uint8_t)frames;
                m->num_first[i] = (int)first;
            }
        }
        m->kind[i] = kind;
        m->cull[i] = h[7] >= 1 && !(flags & 1);   /* version 1: wound for back-face culling, bit 0 two sided */
        if (kind) m->has_translucent = 1; else m->has_opaque = 1;
        m->tex[i] = base == 0xFFFFFFFFu ? -1 : find_entry(base, 0);
    }
    m->detail = load_model_detail(d, size, h[7], m->shaders, m->kind);
    m->radius = 0.1f;
    for(int k=0;k<3;k++) { m->lo[k]=1e20f;m->hi[k]=-1e20f; }
    for (uint32_t i = 0; i < vcount; i++) {
        const float *v = (const float *)(d + m->off[7] + i * 24);
        float r = shz_sqrtf(shz_vec3_dot(shz_vec3_init(v[0], v[1], v[2]), shz_vec3_init(v[0], v[1], v[2])));
        if (r > m->radius) m->radius = r;
        for(int k=0;k<3;k++) { if(v[k]<m->lo[k]) m->lo[k]=v[k];if(v[k]>m->hi[k]) m->hi[k]=v[k]; }
    }
    for (unsigned g = 0; g < m->parts; g++) {
        uint32_t n;
        memcpy(&n, d + m->off[6] + g * 40 + 8, 4);
        if (n > max_part_vertices) max_part_vertices = n;
    }
    return 0;
}

/* First-person pistol (weapons/pistol/fp/fp), drawn in bind pose in front of the camera. */
static uint32_t find_tag(const uint32_t *table, uint32_t mcount, const char *name) {
    for (uint32_t k = 0; k < mcount; k++) {
        const char *n = asset_tag_name(table[k * 3]);
        if (n && !strcmp(n, name))
            return k;
    }
    return mcount;
}

static int prop_requires_card(const char *name) {
    return name && (!strncmp(name, "vehicles\\", 9) ||
        !strncmp(name, "scenery\\vehicles\\", 17) ||
        !strncmp(name, "scenery\\h_barricade", 19));   /* doors follow the .pl representation byte: they animate, a card is closed only */
}

static model_t *load_slot(FILE *pakf, const uint32_t *table, uint32_t slot, uint32_t anim_key);
static int model_marker(const model_t *m, const char *name, int variant, unsigned *node, anim_mat_t *local);
static void model_node_bind(const model_t *m, unsigned node, anim_mat_t *out);
static void placement_matrix(const placement_t *pl, anim_mat_t *place);

/* units.c:7639 unit_ready_desired_weapon / objects.c:3969 object_attach_to_marker for a spawn: the variant's weapon goes in the
 * hand marker of its stand weapon class (weapons.bin, export_weapons.py). Resolves that hand on the actor model once and loads
 * the weapon's third person model, whose card (not its mesh: docs/IMPOSTORS.md held weapons) the actor will hold. */
static void hold_weapon(FILE *pakf, const uint32_t *table, uint32_t mcount, int16_t *loaded_as, model_t *m, uint32_t variant_tag) {
    const wpn_variant_t *v = weapon_variant(variant_tag);
    int k = v ? weapon_kind_for_tag(v->weapon_tag) : -1;
    if (k < 0) return;
    if (!m->hand_ok && v->hand_marker[0]) {
        unsigned node;
        anim_mat_t marker, bind;
        if (model_marker(m, v->hand_marker, 0, &node, &marker)) {
            model_node_bind(m, node, &bind);
            anim_mat_mul(&bind, &marker, &m->hand_local);
            m->hand_node = (uint8_t)node;
            m->hand_ok = 1;
        } else
            printf("Hand marker %s missing on model %lu\n", v->hand_marker, (unsigned long)m->tag);
    }
    uint32_t weapon_model = weapon_def((unsigned)k)->model_tag;
    for (uint32_t slot = 0; slot < mcount; slot++) if (table[slot * 3] == weapon_model) {
        if (loaded_as[slot] < 0) {
            model_t *w = load_slot(pakf, table, slot, weapon_model);
            if (w) loaded_as[slot] = (int16_t)(w - models);
        }
        if (loaded_as[slot] >= 0) { models[loaded_as[slot]].held_card = 1; held_models[k] = loaded_as[slot]; }
        break;
    }
}

static model_t *load_slot(FILE *pakf, const uint32_t *table, uint32_t slot, uint32_t anim_key) {
    if(!models || model_count>=model_capacity) return NULL;
    loading_show("Loading model and animation",asset_tag_name(table[slot*3]));
    model_t *m = &models[model_count];
    if (load_model(m, pakf, table[slot * 3 + 1], table[slot * 3 + 2]) < 0) {
        free_model(m);
        memset(m, 0, sizeof(model_t));
        return NULL;
    }
    load_anims(m, anim_key);
    m->tag=table[slot*3];
    const char *name = asset_tag_name(m->tag);
    for (unsigned h = 0; name && h < sizeof(HERO_MODELS) / sizeof(HERO_MODELS[0]); h++)
        if (!strcmp(name, HERO_MODELS[h])) m->hero = 1;
    m->cortana = name && !strcmp(name, "characters\\cortana\\cortana");
    m->character = name && !strncmp(name, "characters\\", 11);
    m->vehicle = name && (!strncmp(name, "vehicles\\", 9) ||
                          !strncmp(name, "scenery\\vehicles\\", 17));
    m->card_required = cinema_mode ? m->vehicle : prop_requires_card(name);
    m->distant = name && !strcmp(name, "scenery\\halo\\halo");
    model_count++;
    return m;
}

/* The first-person pistol and the Chief's hands. The hands are animated by the weapon's graph: anims.pak key
 * ARMS_KEY | the weapon model's tag. */
#define ARMS_KEY 0x40000000u
static void load_viewmodel(FILE *pakf, const uint32_t *table, uint32_t mcount) {
    uint32_t hands=find_tag(table,mcount,"characters\\cyborg\\fp\\fp");
    for(unsigned w=0;w<FP_KINDS;w++) {   /* weapons.bin first person model of each weapon kind */
        uint32_t gun=mcount;
        for(uint32_t k=0;k<mcount && weapon_def(w)->fp_model!=WPN_NONE;k++) if(table[k*3]==weapon_def(w)->fp_model) { gun=k;break; }
        if(gun==mcount || model_count+2>mcount+MODEL_EXTRA) continue;
        gun_models[w]=load_slot(pakf,table,gun,table[gun*3]);
        if(gun_models[w] && hands!=mcount) {
            hand_models[w]=load_slot(pakf,table,hands,ARMS_KEY|table[gun*3]);
            if(hand_models[w] && !hand_models[w]->rig) hand_models[w]=NULL;
        }
    }
    viewmodel=gun_models[0];armsmodel=hand_models[0];
}

/* OpenCE structures.c sphere_intersects_cluster_portal: the sphere cuts the portal's plane, and the circle it leaves on that plane
 * is not wholly outside any edge of the portal polygon (geometry.c convex_hull2d_test_circle: a circle centre farther than
 * the radius beyond one edge line fails). The plane comes from the portal's first three corners (the tag's plane index is not
 * on the disc); the polygon test is done in 3D with the plane normal instead of a dropped-axis projection: same half-spaces. */
static int sphere_meets_portal(const bsp_portal *pt, const float pos[3], float rad) {
    if (pt->vert_count < 3 || pt->first_vert + pt->vert_count > counts[6]) return 0;
    const float *pv = &portal_verts[pt->first_vert * 3];
    shz_vec3_t p0 = shz_vec3_init(pv[0], pv[1], pv[2]);
    shz_vec3_t p1 = shz_vec3_init(pv[3], pv[4], pv[5]);
    shz_vec3_t p2 = shz_vec3_init(pv[6], pv[7], pv[8]);
    shz_vec3_t nrm = shz_vec3_normalize_safe(shz_vec3_cross(shz_vec3_sub(p1, p0), shz_vec3_sub(p2, p0)));
    if (shz_vec3_magnitude_sqr(nrm) < 0.5f) return 0;   /* degenerate portal */
    shz_vec3_t c = shz_vec3_init(pos[0], pos[1], pos[2]);
    float dist = shz_vec3_dot(nrm, shz_vec3_sub(c, p0));
    if (!(fabsf(dist) < rad)) return 0;
    float r2 = rad * rad - dist * dist;   /* the circle on the plane */
    shz_vec3_t q = shz_vec3_sub(c, shz_vec3_scale(nrm, dist));
    shz_vec3_t cen = shz_vec3_init(pt->centroid[0], pt->centroid[1], pt->centroid[2]);   /* inside the convex polygon: fixes the winding */
    float inside_sign = 0.0f;
    for (uint32_t k = 0; k < pt->vert_count; k++) {
        const float *a = &pv[k * 3], *b = &pv[((k + 1) % pt->vert_count) * 3];
        shz_vec3_t va = shz_vec3_init(a[0], a[1], a[2]);
        shz_vec3_t edge = shz_vec3_sub(shz_vec3_init(b[0], b[1], b[2]), va);
        float len2 = shz_vec3_magnitude_sqr(edge);
        if (len2 == 0.0f) continue;
        if (inside_sign == 0.0f) {
            float cs = shz_vec3_dot(shz_vec3_cross(edge, shz_vec3_sub(cen, va)), nrm);
            inside_sign = cs < 0.0f ? -1.0f : 1.0f;
        }
        /* signed distance of q from the edge line (times the edge length), in the plane; negative = outside this edge */
        float cross = inside_sign * shz_vec3_dot(shz_vec3_cross(edge, shz_vec3_sub(q, va)), nrm);
        if (cross < 0.0f && cross * cross > len2 * r2) return 0;
    }
    return 1;
}

/* OpenCE structures.c structure_clusters_in_sphere: the home cluster, then through every portal the sphere meets into the
 * cluster beyond, recursively (cluster_partitions.c cluster_partition_reconnect, called from object_reconnect_to_map). An
 * object is drawn from each cluster it reaches; a wall between two clusters has no portal, so nothing leaks through it. */
static void clusters_in_sphere(int home, const float pos[3], float rad, uint32_t reach[8]) {
    uint8_t stack[256];
    int top = 0;
    memset(reach, 0, 8 * sizeof(uint32_t));
    if (home < 0 || home >= (int)counts[1] || counts[1] > 256) return;
    reach[home >> 5] |= 1u << (home & 31);
    stack[top++] = (uint8_t)home;
    while (top) {
        int ci = stack[--top];
        if (rad <= 0.0f) break;
        for (uint32_t p = 0; p < counts[5]; p++) {
            const bsp_portal *pt = &portals[p];
            int other = pt->front == ci ? pt->back : pt->back == ci ? pt->front : -1;
            if (other < 0 || other >= (int)counts[1] || (reach[other >> 5] >> (other & 31) & 1)) continue;
            if (!sphere_meets_portal(pt, pos, rad)) continue;
            reach[other >> 5] |= 1u << (other & 31);
            if (top < 256) stack[top++] = (uint8_t)other;
        }
    }
}

/* Which clusters draw this object. With the leaf table (DCLF) this is OpenCE's portal flood from the object's own cluster;
 * legacy assets, and a position outside every leaf (a dropship over the void), keep the old cluster-box overlap. */
static void placement_visibility(placement_t *p) {
    p->cluster=(int16_t)cluster_at(p->pos);
    float rad=models[p->model].radius*p->scale;
    if (leaf_clusters && p->cluster >= 0) {
        clusters_in_sphere(p->cluster, p->pos, rad, p->reach);
        return;
    }
    memset(p->reach,0,sizeof(p->reach));
    for(uint32_t c=0;c<counts[1];c++) {
        int hit=1;
        for(int k=0;k<3;k++) if(p->pos[k]+rad<cluster_lo[c][k] || p->pos[k]-rad>cluster_hi[c][k]) { hit=0;break; }
        if(hit) p->reach[c>>5]|=1u<<(c&31);
    }
}

/* Door collision: each door machine's OpenCE coll tag, baked by tools/assets/convert_door_collision.py into doorcoll.pak
 * ('DCD2' | n | n x {model tag, first part, part count} | parts x {to_node 3x4, offset, size, node, pad, lo, hi} | DCCB blobs). OpenCE collides the
 * machine's own collision model (objects collision_model; bipeds.c biped_fix_position sweeps the pill, height from
 * biped_get_physics_pill), so the gap under the half-closed gate (door blast half) is whatever the tag leaves. */
typedef struct { uint32_t tag, first, count; } door_coll_entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } door_coll_part_t;   /* node: the coll node = model node that moves the panel; lo/hi: bind-space bounds of its vertices */
_Static_assert(sizeof(door_coll_part_t)==88,"DCD2 part is 88 bytes");
static uint8_t *door_coll;
static const door_coll_entry_t *door_coll_entries;
static const door_coll_part_t *door_coll_parts;
static coll_model_t *door_coll_models;
static uint32_t door_coll_count;

static void door_collision_free(void) {
    free(door_coll);free(door_coll_models);
    door_coll=NULL;door_coll_models=NULL;door_coll_entries=NULL;door_coll_parts=NULL;door_coll_count=0;
}

static int door_collision_load(const char *path) {
    door_collision_free();
    FILE *f=fopen(path,"rb");
    if(!f) return -1;
    fseek(f,0,SEEK_END);long size=ftell(f);fseek(f,0,SEEK_SET);
    uint8_t *buf=size>=8?memalign(32,(size_t)size):NULL;
    uint32_t count=0,parts=0;
    int ok=buf && fread(buf,1,(size_t)size,f)==(size_t)size && !memcmp(buf,"DCD2",4);
    fclose(f);
    if(ok) { memcpy(&count,buf+4,4);ok=count<=64 && 8+(size_t)count*12<=(size_t)size; }
    if(ok) {
        const door_coll_entry_t *e=(const door_coll_entry_t *)(buf+8);
        for(uint32_t i=0;i<count;i++) if(e[i].first+e[i].count>parts) parts=e[i].first+e[i].count;
        ok=parts<=256 && 8+(size_t)count*12+(size_t)parts*sizeof(door_coll_part_t)<=(size_t)size;
    }
    coll_model_t *models=ok?calloc(parts?parts:1,sizeof(*models)):NULL;
    const door_coll_part_t *p=ok?(const door_coll_part_t *)(buf+8+count*12):NULL;
    for(uint32_t i=0;ok && i<parts;i++)
        ok=(size_t)p[i].offset+p[i].size<=(size_t)size && coll_model_parse(buf+p[i].offset,p[i].size,&models[i])==0;
    if(!ok) { free(buf);free(models);return -1; }
    door_coll=buf;door_coll_models=models;door_coll_entries=(const door_coll_entry_t *)(buf+8);
    door_coll_parts=p;door_coll_count=count;
    return 0;
}

static void add_door_boxes(const model_t *m,unsigned id,const float pos[3],const float rot[9]) {
    for(uint32_t i=0;i<door_coll_count;i++) {
        const door_coll_entry_t *e=&door_coll_entries[i];
        if(e->tag!=m->tag) continue;
        for(uint32_t j=0;j<e->count;j++) {
            const door_coll_part_t *part=&door_coll_parts[e->first+j];
            float lo[3],hi[3];   /* the node's vertex bounds (early-out only; the sweep is the coll tag's), padded like before */
            for(int k=0;k<3;k++) { lo[k]=part->lo[k]-.1f;hi[k]=part->hi[k]+.1f; }
            devices_add_model(&devices,id,pos,rot,&door_coll_models[e->first+j],part->to_node,part->node,lo,hi);
        }
        return;
    }
    devices_add(&devices,id,pos,rot,m->lo,m->hi);   /* no baked collision for this model: whole bounds, as before */
}

/* A machine model that can be posed: a device graph over exactly its nodes (convert_anims.py synthesises the graph's nodes from
 * the model's) with a position overlay. Without one the machine stays in the bind pose, as OpenCE for a graph-less door. */
static int device_posable(const model_t *m) {
    return m->graph && m->rig && m->device_position_anim >= 0 && m->graph->set.node_count == m->nodes && m->nodes <= ANIM_MAX_NODES;
}

/* OpenCE devices.c device_preprocess_node_orientations + objects.c object_compute_node_matrices: the model's default node
 * orientations (no base animation), the position overlay at frame = (reversed ? 1 - position : position) * (loops ? N : N - 1),
 * then the power overlay at N * power (always overlay_animation_apply_continuous); the position overlay uses whole frames when
 * the device's animation is not interpolated. skin[i] = model space of the bind pose -> where the machine has it. One function serves
 * drawing and collision (devices_refresh_poses). Machines never interpolate between ticks. */
static void pose_device(const model_t *m, const device_t *dev, anim_mat_t skin[]) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], root;
    const anim_set_t *set = &m->graph->set;
    anim_orient_bind(m->data + m->off[0], m->nodes, o);
    int n = anim_frame_count(set, m->device_position_anim);
    if (n > 0) {
        float p = dev->dflags & DEVICE_F_REVERSED ? 1.0f - dev->position : dev->position;
        float frame = p * (float)((dev->dflags & DEVICE_F_LOOPS) ? n : n - 1);
        if (dev->dflags & DEVICE_F_DISCRETE) anim_orient_overlay(set, m->device_position_anim, (int)frame, 1.0f, o);
        else anim_orient_overlay_continuous(set, m->device_position_anim, frame, 1.0f, o);
    }
    n = m->device_power_anim >= 0 ? anim_frame_count(set, m->device_power_anim) : 0;
    if (n > 0) {
        float frame = (float)n * dev->power;
        anim_orient_overlay_continuous(set, m->device_power_anim, frame, 1.0f, o);   /* OpenCE: power is always continuous; not_interpolated gates position only */
    }
    anim_mat_identity(&root);
    anim_world(set, o, &root, world);
    rig_skin(m->rig, world, skin);
}

/* Off the bind pose: moving or open, or (with a power overlay) not fully powered. A closed, resting, powered machine is what its
 * impostor card shows. */
static int device_posed(const model_t *m, const placement_t *pl) {
    if (pl->device < 0 || !device_posable(m)) return 0;
    const device_t *dev = &devices.dev[pl->device];
    return dev->position != 0.0f || dev->position_velocity != 0.0f || (dev->power != 1.0f && m->device_power_anim >= 0);
}

/* Re-pose the collision of every bound device whose position or power changed (all: also the unchanged ones, after
 * load_models or a checkpoint restore). to_node = to_node_bind * inverse(skin of the part's node), D5. Cost: only devices
 * that moved this frame. SH4ZAM has only shz_mat4x4_inverse; skin is rigid, so its inverse is the transpose and -R^T t
 * (the rig_init rule). */
static void devices_refresh_poses(int all) {
    for(uint32_t i=0;i<placement_count;i++) {
        const placement_t *pl=&placements[i];
        if(pl->kind!=5 || pl->device<0 || pl->device>=DEVICE_NAMES) continue;
        device_t *dev=&devices.dev[pl->device];
        if(!dev->valid || !dev->bound || !(dev->changed || all)) continue;
        dev->changed=0;
        anim_mat_t skin[ANIM_MAX_NODES];
        const model_t *dm=&models[pl->model];
        if(!device_posable(dm)) continue;   /* graph-less: its collision stays at the bind pose */
        int nodes=(int)dm->nodes;
        pose_device(dm,dev,skin);
        for(unsigned b=0;b<devices.count;b++) {
            const device_box_t *box=&devices.boxes[b];
            if(box->id!=pl->device || !box->model || box->node<0 || box->node>=nodes) continue;
            const float *m=skin[box->node].elem;   /* column major: axes 0..8, position 9..11 */
            float row[12],inv[12];
            for(int r=0;r<3;r++) { for(int c=0;c<3;c++) row[r*4+c]=m[c*3+r]; row[r*4+3]=m[9+r]; }
            for(int r=0;r<3;r++) for(int c=0;c<3;c++) inv[r*4+c]=row[c*4+r];
            for(int r=0;r<3;r++) inv[r*4+3]=-(inv[r*4]*row[3]+inv[r*4+1]*row[7]+inv[r*4+2]*row[11]);
            devices_box_pose(&devices,b,inv,row);
        }
    }
}

/* Scenery collision (objcoll.pak, loaded per map with doorcoll.pak): one instance per scenery (.pl kind 0), control (6) and
 * light fixture (7) placement whose model has a baked coll tag, then the grid, then the coll_trace hook. A placement the pak
 * lists as 'not automatic' gets none: OpenCE objects.c object_new_from_scenario does not create it at level load, only a
 * script's object_create does (a10's door_blast_collision seals). Dreamcast gap: no object_create yet, so such a .pl row
 * stays drawn but is never solid (it would otherwise block its doorway from the start). OpenCE
 * physics/collisions.c collision_test_vector tests the structure, then objects; bipeds, line of sight and projectiles all
 * include scenery (collisions.h flags), so the hook serves player/actor movement, world_trace and hitscan alike. Machines
 * (kind 5) keep doorcoll.pak through devices_trace. Editor-disabled placements are not in the .pl at all; a hidden
 * placement is mirrored here (only pickups and cutscene stand-ins hide at run time, neither of them these kinds). */
static void add_object_collision(void) {
    objcoll_clear();
    if(!objcoll_loaded()) return;
    for(uint32_t i=0;i<placement_count;i++) {
        const placement_t *p=&placements[i];
        if(p->kind!=0 && p->kind!=6 && p->kind!=7) continue;
        int entry=objcoll_find_model(models[p->model].tag);
        if(entry<0) continue;   /* no coll tag: walk-through (shrubs, saplings), as in OpenCE */
        if(objcoll_script_created(models[p->model].tag,p->pos)) continue;
        int instance=objcoll_add(entry,p->pos,p->r,p->scale,(int)i);
        if(instance>=0 && p->hidden) objcoll_set_hidden(instance,1);
    }
    if(objcoll_count() && objcoll_build()==0) coll_set_extra(objcoll_trace);
}

static int load_models(const char *name) {
    char path[96];
    FILE *pl = NULL, *pakf = NULL;
    uint8_t *rows = NULL;
    uint32_t *table = NULL;
    int16_t *loaded_as = NULL;
    int result = -1;
    uint32_t head[2], pak_head[2];
    loading_show("Preparing object placements",name);
    open_anims();
    snprintf(path, sizeof(path), "%s/bsp/%s.pl", map_root(), name);
    loading_show("Opening object placements",path);
    pl = fopen(path, "rb");
    if (!pl || !read_at(pl, 0, head, 8) || memcmp(head, "DCPL", 4) || head[1] > 4096)
        goto done;
    uint32_t pcount = head[1];
    rows = malloc((size_t)pcount * 32 + 1);
    if (!rows) goto done;
    loading_show("Loading object placements",path);
    if (!loading_read(pl, 8, rows, (size_t)pcount * 32)) goto done;
    fclose(pl);
    pl = NULL;
    uint32_t mcount;
    if (model_pak) {
        pakf = model_pak; model_pak = NULL;
        table = model_index; model_index = NULL;
        mcount = model_index_count;
    } else {
        loading_show("Opening model index","models.pak");
        pakf = fopen(map_file("models.pak"), "rb");
        if (!pakf || !read_at(pakf, 0, pak_head, 8) || memcmp(pak_head, "DCMP", 4) || pak_head[1] > 1024)
            goto done;
        mcount = pak_head[1];
        model_capacity = mcount + MODEL_EXTRA;
        table = malloc((size_t)mcount * 12 + 4);
        models = calloc(model_capacity, sizeof(model_t));
        if (!table || !models || !loading_read(pakf, 8, table, mcount * 12)) goto fail;
    }
    free(placements); free(placement_order); free(card_queue); free(placement_card);
    placement_count = static_placement_count = 0;
    card_count = 0;
    for (uint32_t j = 0; j < model_count; j++)
        models[j].placement_card = models[j].placement_mesh = models[j].held_card = 0;
    for (unsigned k = 0; k < WPN_TYPES; k++) held_models[k] = -1;
    placement_capacity = pcount + CINEMATIC_MAX_ACTORS + 1;
    placements = calloc(placement_capacity, sizeof(placement_t));
    placement_order = malloc(placement_capacity * sizeof(chunk_key_t));
    card_queue = malloc(placement_capacity * sizeof(uint16_t));
    placement_card = calloc(placement_capacity, 1);
    loaded_as = malloc((mcount ? mcount : 1) * sizeof(int16_t));
    if (!placements || !placement_order || !card_queue || !placement_card || !loaded_as) goto fail;
    /* Reuse models by tag, independent of changed placement/cluster indices. */
    for (uint32_t i = 0; i < mcount; i++) {
        loaded_as[i] = -1;
        for (uint32_t j = 0; j < model_count; j++)
            if (models[j].tag == table[i * 3]) { loaded_as[i] = (int16_t)j; break; }
    }
    for (uint32_t i = 0; i < pcount; i++) {
        const uint8_t *r = rows + i * 32;
        uint32_t tag;
        float f[6];
        memcpy(&tag, r, 4);
        memcpy(f, r + 4, sizeof(f));
        if(campaign_mode && (r[28]==1 || r[28]==2)) continue;
        uint32_t slot = mcount;
        for (uint32_t k = 0; k < mcount; k++)
            if (table[k * 3] == tag) { slot = k; break; }
        if (slot == mcount)
            continue;
        if (loaded_as[slot] < 0) {
            loading_show("Loading model and animation",asset_tag_name(tag));
            if (load_model(&models[model_count], pakf, table[slot * 3 + 1], table[slot * 3 + 2]) < 0) {
                free_model(&models[model_count]);
                memset(&models[model_count], 0, sizeof(model_t));
                /* A placement cannot refer to model -1. Stop this BSP load
                 * before the invalid index reaches idle setup/card sorting. */
                goto fail;
            }
            load_anims(&models[model_count], tag);
            models[model_count].tag=tag;
            const char *tn = asset_tag_name(tag);
            for (unsigned h = 0; tn && h < sizeof(HERO_MODELS) / sizeof(HERO_MODELS[0]); h++)
                if (!strcmp(tn, HERO_MODELS[h]))
                    models[model_count].hero = 1;
            models[model_count].cortana = tn && !strcmp(tn, "characters\\cortana\\cortana");
            models[model_count].character = tn && !strncmp(tn, "characters\\", 11);
            models[model_count].vehicle = tn && (!strncmp(tn, "vehicles\\", 9) ||
                                                 !strncmp(tn, "scenery\\vehicles\\", 17));
            models[model_count].card_required = cinema_mode ? models[model_count].vehicle : prop_requires_card(tn);
            models[model_count].distant = tn && !strcmp(tn, "scenery\\halo\\halo");
            loaded_as[slot] = (int16_t)model_count++;
        }
        placement_t *p = &placements[placement_count++];
        p->device=p->actor=-1;p->kind=r[28];
        p->model = (uint16_t)loaded_as[slot];
        memcpy(p->pos, f, 12);
        rotation(f[3], f[4], f[5], p->r);
        p->scale = 1.0f;
        /* DCPL byte 29 (tools/mapeditor profile, written by the placements step): 0 default, 1 mesh, 2 card. Old files hold
         * padding zeros; anything else is ignored. OpenCE draws every object as a mesh (render_objects.c render_object_list),
         * so a card is the Dreamcast adaptation the profile asks for; a vehicle is always a card (no mesh fits the PVR),
         * so its override is ignored here. */
        p->representation = placement_representation(r[29]);
        if (p->representation == 2 || (models[p->model].vehicle && p->representation != 1)) models[p->model].placement_card = 1;
        else models[p->model].placement_mesh = 1;
        /* A machine opens: off its bind pose it is always a mesh (draw_models device_posed), so even a card-only door keeps its
         * mesh textures (model_mesh_requested: the mixed card + mesh model). */
        if (p->kind == 5) models[p->model].placement_mesh = 1;
        /* DCPL bytes 30-31 (profile cull_distance): draw distance in tenths of a world unit, 0 = the defaults below
         * (placement_reach). OpenCE has no per-object draw distance (render_objects.c: detail_cutoff_pixels per model only);
         * this is the user's Dreamcast vertex-budget adaptation, chosen per placement in dce-map-editor. Old files hold zeros. */
        p->cull = (uint16_t)(r[30] | r[31] << 8);
        p->anim.anim = -1;
        if (models[p->model].idle >= 0 && p->kind != 5) {   /* start the idle loop at a position dependent phase so crowds do not move in step */
            anim_play(&p->anim, models[p->model].idle, 1);
            p->anim.t = (float)(((uint32_t)(f[0] * 977.0f) ^ (uint32_t)(f[1] * 613.0f)) % 997u) * 0.001f *
                        (float)anim_frame_count(&models[p->model].graph->set, models[p->model].idle);
        }
    }
    if(campaign_mode && !cinema_mode) {
        devices_clear_area(&devices);
        for(uint32_t i=0;i<placement_count;i++) {
            placement_t *p=&placements[i]; const model_t *m=&models[p->model];
            if(p->kind!=5) continue;
            for(uint32_t j=0;j<campaign.door_count;j++) {
                const campaign_door_t *d=&campaign.doors[j];
                if(d->model_tag!=m->tag || d->object_name>=DEVICE_NAMES) continue;
                float dx=d->pos[0]-p->pos[0],dy=d->pos[1]-p->pos[1],dz=d->pos[2]-p->pos[2];
                if(dx*dx+dy*dy+dz*dz>.001f) continue;
                p->device=(int16_t)d->object_name;
                devices_bind(&devices,d->object_name,p->pos,p->r);   /* every machine binds (gears, lights); only door colliders get boxes */
                if(d->flags&1) add_door_boxes(m,d->object_name,p->pos,p->r);
                break;
            }
        }
        devices_refresh_poses(1);   /* boxes start at the restored/initial positions, not the bind pose */
        add_object_collision();
        for(uint32_t i=0;i<campaign.spawn_count;i++) {
            const campaign_spawn_t *s=&campaign.spawns[i];
            if(s->bsp!=(unsigned)loading_bsp) continue;
            for(uint32_t slot=0;slot<mcount;slot++) if(table[slot*3]==s->model_tag) {
                if(loaded_as[slot]<0) {
                    model_t *m=load_slot(pakf,table,slot,s->model_tag);
                    if(m) loaded_as[slot]=(int16_t)(m-models);
                }
                if(loaded_as[slot]>=0) hold_weapon(pakf,table,mcount,loaded_as,&models[loaded_as[slot]],s->variant_tag);
                break;
            }
        }
    }
    for (uint32_t i = 0; i < placement_count; i++)   /* objects are drawn with the clusters their bounding sphere reaches (placement_visibility) */
        placement_visibility(&placements[i]);
    /* A cinematic has no first-person weapon or hands.  In particular these
     * redundant disc reads sit at the end of every BSP transition, delaying
     * the next shot while the music is already playing. */
    if (!cinema_mode) load_viewmodel(pakf, table, mcount);
    static_placement_count=placement_count;
    /* Later actors and BSP shots use the same model/animation archives.
     * Keep their already-open handles and index: reopening models.pak while
     * the soundtrack streams can stall GD-ROM access in Demul. */
    model_pak=pakf;pakf=NULL;
    model_index=table;table=NULL;model_index_count=mcount;
    result = 0;
fail:
done:
    free(rows); free(table); free(loaded_as);
    if (result < 0) {
        printf("Model load failed at %s: %s\n", name, pakf ? "index/read/allocation" : "opening pack or placements");
        loading_show("Model assets failed", name);
    }
    if (result < 0) close_anims();
    if (pl) fclose(pl);
    if (pakf) fclose(pakf);
    return result;
}

/* What a model is transformed with while it is drawn: per node, model space -> view space (the placement, the view and the skin
 * folded into one 3x4 for XMTRX), and per node the sun in that node's model space already scaled for int8 normals, so a vertex's
 * shade is one FIPR dot product. Unskinned models only use entry 0. */
typedef struct {
    anim_mat_t node[ANIM_MAX_NODES];
    shz_vec3_t light[ANIM_MAX_NODES];
    int skinned;
} draw_ctx_t;
static draw_ctx_t draw_ctx;

/* place = scale * r (row-major rotation, model -> world) and pos; skin NULL: the bind pose. */
static void build_ctx(const model_t *m, const placement_t *pl, const anim_mat_t *skin) {
    anim_mat_t place, base;
    placement_matrix(pl, &place);
    anim_mat_mul(&view_mat, &place, &base);
    /* the sun in model space: r^T * sun (normals are rotated by r only) */
    const float sx = -0.30f, sy = -0.40f, sz = 0.86f;
    shz_vec3_t lm = shz_vec3_init(pl->r[0] * sx + pl->r[3] * sy + pl->r[6] * sz,
                                  pl->r[1] * sx + pl->r[4] * sy + pl->r[7] * sz,
                                  pl->r[2] * sx + pl->r[5] * sy + pl->r[8] * sz);
    const float k127 = 1.0f / 127.0f;
    draw_ctx.skinned = skin != NULL;
    if (!skin) {
        draw_ctx.node[0] = base;
        draw_ctx.light[0] = shz_vec3_scale(lm, k127);
        return;
    }
    for (unsigned n = 0; n < m->nodes; n++) {
        anim_mat_mul(&base, &skin[n], &draw_ctx.node[n]);
        const float *c = skin[n].elem;   /* skin columns: the images of the axes; S^T * lm */
        draw_ctx.light[n] = shz_vec3_scale(shz_vec3_dot3(lm,
            shz_vec3_init(c[0], c[1], c[2]), shz_vec3_init(c[3], c[4], c[5]),
            shz_vec3_init(c[6], c[7], c[8])), k127);
    }
}

/* One part through draw_ctx. Detail mode (draw_detail, object detail): the same part again under a detail layer header, the
 * base pass's exact transform, outcodes, cull and clip (noinline: one copy of the position code, so z matches the opaque pass
 * bit for bit); only the UV (the base uv times detail_su / sv, less the first vertex's whole texels, as draw_chunk) and the
 * colour (detail_fade.h 1 - f, no lighting or flashlight: the base pass has them) differ. */
static __attribute__((noinline)) void draw_part(const model_t *m, const uint8_t *part, int use_nrm, int cull) {
    uint32_t first_vertex, vertex_count, first_index, index_count;
    memcpy(&first_vertex, part + 4, 4);
    memcpy(&vertex_count, part + 8, 4);
    frame_transforms += vertex_count;
    memcpy(&first_index, part + 12, 4);
    memcpy(&index_count, part + 16, 4);
    const draw_ctx_t *c = &draw_ctx;
    const uint8_t *src = m->data + m->off[7] + first_vertex * 24;
    const float us = m->uscale * (1.0f / 32767.0f), vs_ = m->vscale * (1.0f / 32767.0f);
    float du = 0.0f, dv = 0.0f, fu = 0.0f, fv = 0.0f;
    if (detail_mode && vertex_count) {
        const int16_t *uv0 = (const int16_t *)(src + 16);
        du = us * detail_su; dv = vs_ * detail_sv;
        fu = floorf(uv0[0] * du); fv = floorf(uv0[1] * dv);
    }
    int loaded = -1;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        const float *vs = (const float *)vb;
        const int8_t *n = (const int8_t *)(vb + 12);
        const int16_t *uv = (const int16_t *)(vb + 16);
        unsigned n0 = 0, n1 = 0;
        float w = 1.0f;
        if (c->skinned) {   /* two node blend: node0 * weight0 + node1 * (1 - weight0) */
            uint16_t w16;
            n0 = vb[20]; n1 = vb[21];
            memcpy(&w16, vb + 22, 2);
            w = w16 * (1.0f / 32767.0f);
            if (n0 >= m->nodes) n0 = 0;
            if (n1 >= m->nodes) n1 = n0;
        }
        if ((int)n0 != loaded) {
            shz_xmtrx_load_3x4(&c->node[n0]);
            loaded = (int)n0;
        }
        shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(vs[0], vs[1], vs[2]));
        if (w < 0.999f && n1 != n0) {
            shz_xmtrx_load_3x4(&c->node[n1]);
            loaded = (int)n1;
            shz_vec3_t q = shz_xmtrx_transform_point3(shz_vec3_init(vs[0], vs[1], vs[2]));
            p = shz_vec3_add(shz_vec3_scale(p, w), shz_vec3_scale(q, 1.0f - w));
        }
        float *o = &xf[i * XF_STRIDE];
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        xf_out[i] = outcode(p.x, p.y, p.z);
        if (m->distant) xf_out[i] &= ~(1u << 1); /* retain near/side clipping */
        if (detail_mode) {
            o[3] = uv[0] * du - fu;
            o[4] = uv[1] * dv - fv;
            o[5] = o[6] = o[7] = detail_fade_colour(detail_fade_at(detail_fade_p, shz_vec3_magnitude(p)));
            continue;
        }
        o[3] = uv[0] * us;
        o[4] = uv[1] * vs_;
        float shade = 1.0f;
        if (use_nrm && draw_kind != 4) {
            float d = shz_vec3_dot(shz_vec3_init((float)n[0], (float)n[1], (float)n[2]), c->light[n0]);
            float lit = d > 0 ? d : 0;
            /* Space shots have no local lightmap. Lift the ship's ambient term
             * so its dark Xbox texture remains visible against the sky. */
            shade = cinema_mode && space_exterior
                  ? (0.65f + 0.35f * lit) * 1.3f * brightness
                  : (0.45f + 0.55f * lit) * brightness;
        }
        if (draw_kind == 4) {
            o[5] = .65f; o[6] = .78f; o[7] = .90f;
        } else if (m->cortana && draw_kind == 2) {
            o[5] = o[6] = o[7] = brightness;
        } else {
            float r = shade, g = shade, b = shade;
            if (use_nrm && flash_models && flash.power > 0.0f && draw_kind != 2) {   /* the flashlight lights actors and scenery too, not additive glow */
                float f = flashlight_term(&flash, p.x, p.y, p.z);
                r += f; g += f; b += f;
            }
            o[5] = r; o[6] = g; o[7] = b;
        }
    }
    const uint16_t *idx = (const uint16_t *)(m->data + m->off[8]) + first_index;
    for (uint32_t i = 0; i + 2 < index_count && verts_left > 6; i += 3) {
        if (idx[i] >= vertex_count || idx[i + 1] >= vertex_count || idx[i + 2] >= vertex_count)
            continue;
        if (xf_out[idx[i]] & xf_out[idx[i + 1]] & xf_out[idx[i + 2]] & OUT_PLANES)
            continue;
        if (cull && back_facing(&xf[idx[i] * XF_STRIDE], &xf[idx[i + 1] * XF_STRIDE], &xf[idx[i + 2] * XF_STRIDE]))
            continue;
        clip_emit(&xf[idx[i] * XF_STRIDE], &xf[idx[i + 1] * XF_STRIDE], &xf[idx[i + 2] * XF_STRIDE]);
    }
}

/* A region's permutation for an object of this variant, as OpenCE objects.c object_select_random_region_permutations_by_variant:
 * one of the variant's permutations not flagged "cannot be chosen randomly", else one of variant 0's. OpenCE picks among several
 * at random; the port takes the first, and an object without a variant keeps the region's first permutation. */
static unsigned region_permutation(const model_t *m, unsigned first, unsigned count, int variant) {
    if (variant <= 0)
        return first;
    for (int want = variant; want >= 0; want = want ? 0 : -1)
        for (unsigned k = first; k < first + count && k < m->perms; k++) {
            const uint8_t *perm = m->data + m->off[2] + k * 48;
            uint32_t flags;
            int16_t v;
            memcpy(&flags, perm + 40, 4);
            memcpy(&v, perm + 44, 2);
            if (!(flags & 1) && v == want)
                return k;
        }
    return first;
}

/* models.c:832 model_get_marker_by_name for one instance: the model-level marker `name` (case-insensitive) whose instance's
 * region shows that permutation for `variant`. -> its node and the marker's local matrix. 0 when there is none (OpenCE's
 * node 0 fallback, objects.c:1979, only counts for an empty name). */
static int model_marker(const model_t *m, const char *name, int variant, unsigned *node, anim_mat_t *local) {
    for (unsigned i = 0; i < m->markers; i++) {
        const uint8_t *r = m->data + m->off[3] + i * 68;
        if (r[34] == 0xFF || strncasecmp((const char *)r, name, 32)) continue;   /* 0xFF: a permutation marker */
        int16_t nd;
        uint16_t first, count;
        memcpy(&nd, r + 32, 2);
        if (nd < 0 || nd >= m->nodes || r[34] >= m->regions) continue;
        memcpy(&first, m->data + m->off[1] + r[34] * 40 + 32, 2);
        memcpy(&count, m->data + m->off[1] + r[34] * 40 + 34, 2);
        if (!count || region_permutation(m, first, count, variant) - first != r[35]) continue;
        float q[4], t[3];
        memcpy(q, r + 36, 16); memcpy(t, r + 52, 12);
        *node = (unsigned)nd;
        anim_mat_from(q, t, local);
        return 1;
    }
    return 0;
}

/* A node's bind pose in model space: the default transforms down its parent chain (as cinematic_mount's bind[]). */
static void model_node_bind(const model_t *m, unsigned node, anim_mat_t *out) {
    unsigned chain[ANIM_MAX_NODES], n = 0;
    for (int k = (int)node; k >= 0 && n < ANIM_MAX_NODES && k < m->nodes; ) {
        chain[n++] = (unsigned)k;
        int16_t parent;
        memcpy(&parent, m->data + m->off[0] + 44 * k, 2);
        k = parent >= 0 && parent < k ? parent : -1;
    }
    anim_mat_identity(out);
    while (n--) {
        const uint8_t *nd = m->data + m->off[0] + 44 * chain[n];
        float q[4], t[3];
        anim_mat_t local, next;
        memcpy(t, nd + 8, 12); memcpy(q, nd + 20, 16);
        anim_mat_from(q, t, &local);
        anim_mat_mul(out, &local, &next);
        *out = next;
    }
}

/* A placement's model -> world matrix (row-major r, scale, position) as anim_mat_t. */
static void placement_matrix(const placement_t *pl, anim_mat_t *place) {
    float *e = place->elem;
    for (int k = 0; k < 3; k++) {   /* columns: the images of the model's x, y, z axes */
        e[k * 3 + 0] = pl->r[k] * pl->scale;
        e[k * 3 + 1] = pl->r[3 + k] * pl->scale;
        e[k * 3 + 2] = pl->r[6 + k] * pl->scale;
    }
    e[9] = pl->pos[0]; e[10] = pl->pos[1]; e[11] = pl->pos[2];
}

/* scnr local_north (scenario_definitions.h:253), read once from tags.pak: the struct is 3 tag references (16 each), the sky block (12),
 * type + flags (4), the scenario references block (12), then local_north at byte 76. a10's is 0.0 (checked in the shipped tags.pak);
 * 0 is also the fallback when the pak cannot be read. */
static float scenario_local_north(void) {
    static float north;
    static int done;
    if (done)
        return north;
    done = 1;
    if (!asset_tag_count() && asset_tagindex_open(map_file("tagindex.bin")) < 0)
        return north;
    uint32_t index = UINT32_MAX;
    for (uint32_t i = 0; i < asset_tag_count() && index == UINT32_MAX; i++) {
        const char *c = asset_tag_class(i);
        if (c && !memcmp(c, "rncs", 4))
            index = i;
    }
    asset_pak pak;
    if (index == UINT32_MAX || asset_pak_open(&pak, map_file("tags.pak")) < 0)
        return north;
    const asset_entry *e = asset_pak_find(&pak, index);
    float value;
    if (e && e->size >= 80 && !fseek((FILE *)pak.file, (long)e->offset + 76, SEEK_SET) && fread(&value, 4, 1, (FILE *)pak.file) == 1 &&
        value > -7.0f && value < 7.0f)
        north = value;
    asset_pak_close(&pak);
    return north;
}

/* A weapon's ammo / compass digit (rasterizer_xbox_transparent_geometry.c:2453, chicago numeric): the base bitmap tag holds one bitmap
 * per digit; numeric_counter (aim.c) gives the bitmap from counter = clamp(floor(limit * value + 0.5), 0, limit). value is the shader
 * animation function 0 (the weapon's ammo, rounds loaded / maximum: weapons.c:991) or, for an 8 bitmap plate, function 3 (the compass:
 * objects.c:2365-2377, 0.5 + signed_angular_difference(scenario local_north, atan2(forward.i, forward.j)) / 2pi pinned to 0..1, the last
 * value kept while |forward.k| >= 0.995). The bitmap count is the load-time scan of load_model.
 * Departures (docs/HUD.md): only the held first-person gun and arms show the player's ammo and heading. OpenCE reads each object's own
 * animation values; this port does not track a dropped or placed weapon's rounds_loaded, so every other model (a weapon on the floor,
 * an actor's rifle) shows a full magazine and the compass at north (value 1.0 / 0.5). The compass heading is the camera's forward,
 * not the weapon object's node 0 forward (the first-person gun follows the aim). */
static int numeric_entry(const model_t *m, unsigned shader) {
    int frames = m->num_frames[shader];
    if (frames <= 0)
        return m->tex[shader];
    int held = 0;
    for (unsigned k = 0; k < WPN_TYPES; k++) held |= m == gun_models[k] || m == hand_models[k];
    float value;
    if (frames == 8) {
        static float last_compass = 0.5f;
        if (held && fabsf(fwd_axis[2]) < 0.995f) {
            float d = shz_atan2f(fwd_axis[0], fwd_axis[1]) - scenario_local_north();   /* signed_angular_difference(local_north, heading) */
            if (d >= 3.14159265f) d -= 6.2831853f;
            if (d <= -3.14159265f) d += 6.2831853f;
            last_compass = 0.5f + 0.15915494f * d;
            last_compass = last_compass < 0.0f ? 0.0f : last_compass > 1.0f ? 1.0f : last_compass;
        }
        value = held ? last_compass : 0.5f;
    } else if (held) {
        int capacity = weapon_mag_capacity(&weapon);
        value = capacity > 0 ? (float)weapon.mag / (float)capacity : 0.0f;
    } else {
        value = 1.0f;
    }
    return m->num_first[shader] + numeric_counter(m->num_limit[shader], value, m->num_digit[shader], frames);
}

static void draw_regions(const model_t *m, int lod, int translucent, int variant) {
    for (unsigned r = 0; r < m->regions; r++) {
        uint16_t first_perm, perm_count;
        memcpy(&first_perm, m->data + m->off[1] + r * 40 + 32, 2);
        memcpy(&perm_count, m->data + m->off[1] + r * 40 + 34, 2);
        if (!perm_count || first_perm >= m->perms)
            continue;
        unsigned perm = region_permutation(m, first_perm, perm_count, variant);
        int16_t geom[2];
        memcpy(geom, m->data + m->off[2] + perm * 48 + 32, 4);
        int16_t g = geom[lod] >= 0 ? geom[lod] : geom[1 - lod];
        if (g < 0 || g >= m->geoms)
            continue;
        uint16_t first_part, part_count;
        memcpy(&first_part, m->data + m->off[5] + g * 8, 2);
        memcpy(&part_count, m->data + m->off[5] + g * 8 + 2, 2);
        for (unsigned q = 0; q < part_count && first_part + q < m->parts; q++) {
            const uint8_t *part = m->data + m->off[6] + (first_part + q) * 40;
            int16_t shader;
            uint16_t part_flags;
            memcpy(&shader, part, 2);
            memcpy(&part_flags, part + 2, 2);
            if (shader < 0 || shader >= m->shaders || (m->kind[shader] != 0) != translucent)
                continue;
            if (!cinema_mode && (part_flags & PART_CINEMATIC_ONLY))
                continue;
            if (detail_mode) {   /* object detail (draw_detail): the parts the opaque pass drew, under their shader's detail layer */
                const model_detail_t *dt = m->detail ? &m->detail[shader] : NULL;
                if (!dt || dt->tex < 0 || m->num_limit[shader] || model_detail_near_sq > dt->far_sq || !texture_for(m->tex[shader]))
                    continue;   /* no layer, past its grey mips, or the opaque pass skipped the part (no base texture) */
                gpu_texture *dtex = texture_for(dt->tex);
                if (!dtex) continue;
                detail_su = dt->su;
                detail_sv = dt->sv;
                const pvr_poly_hdr_t *header = dt->func == DETAIL_FUNC_MUL ? &dtex->detail_mul : &dtex->detail_mul2;
                detail_offset_n = dt->func == DETAIL_FUNC_MUL ? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2;
                pvr_prim(header, sizeof(*header));
                draw_part(m, part, 0, m->cull[shader]);
                continue;
            }
            uint8_t kind = m->kind[shader];
            gpu_texture *t = texture_for(m->num_limit[shader] ? numeric_entry(m, (unsigned)shader) : m->tex[shader]);
            if (!t && m->num_limit[shader]) t = texture_for(m->tex[shader]);   /* digit upload failed: the static bitmap, not a blank part */
            if (!t && kind != 4) continue;
            draw_kind = kind;
            draw_alpha = kind == 4 ? 72 : 255;
            const pvr_poly_hdr_t *header = !t ? &glass_header :
                !translucent ? &t->op : kind == 2 ? (m->cortana ? &t->add_full : &t->add) : &t->tr;
            pvr_prim(header, sizeof(*header));
            draw_part(m, part, use_lighting, m->cull[shader]);
            draw_alpha = 255;
            draw_kind = 0;
        }
    }
}

/* A biped's idle: its graph's base animation at the placement's time, down the graph's tree, onto the model's nodes. */
static void pose_placement(const model_t *m, const animator_t *a, int cinema_anim, anim_mat_t skin[]) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], root;
    const anim_set_t *set = cinema_anim ? &m->cinema_set : &m->graph->set;
    const rig_t *rig = cinema_anim ? m->cinema_rig : m->rig;
    anim_mat_identity(&root);
    anim_orient_base(set, a->anim, a->t, o);
    anim_world(set, o, &root, world);
    rig_skin(rig, world, skin);
}

static int chunk_key_cmp(const void *a, const void *b);

/* Root remains source-rate motion; only the root-relative limb picture is sampled.
 * Return world centre/basis so view selection, distance and drawing share the same transform. */
static void card_root_transform(const placement_t *pl, const anim_mat_t *root, const float local_centre[3],
                                float centre[3], float r[9]) {
    /* pl->r and r are row-major; a row-major 3x3 read as a SH4ZAM (column-major) matrix is the transpose,
     * so the _transpose transform is the row-major matrix times a vector. */
    const shz_mat3x3_t *place = (const shz_mat3x3_t *)pl->r;
    for (int col = 0; col < 3; col++) {
        shz_vec3_t axis = shz_mat3x3_transform_vec3_transpose(place, root->col[col]);
        r[col] = axis.x; r[3 + col] = axis.y; r[6 + col] = axis.z;
    }
    shz_vec3_t shift = shz_vec3_add(
        shz_mat3x3_transform_vec3_transpose(place, root->col[3]),
        shz_mat3x3_transform_vec3_transpose((const shz_mat3x3_t *)r,
                                            shz_vec3_init(local_centre[0], local_centre[1], local_centre[2])));
    shz_vec3_t world = shz_vec3_add(shz_vec3_init(pl->pos[0], pl->pos[1], pl->pos[2]),
                                    shz_vec3_scale(shift, pl->scale));
    centre[0] = world.x; centre[1] = world.y; centre[2] = world.z;
}

/* Only a vehicle (unless this placement asks for its mesh) or a placement that asks for a card (byte 29 / REPRESENTATION 2)
 * may be drawn as one. A model's atlas is per model (a sibling placement asked for it), so an unmarked or mesh placement
 * of the same model must not inherit it: Default stays the mesh rules (OpenCE draws every object as a mesh), and a mesh
 * actor needs no card pose either. */
static int placement_may_card(const model_t *m, const placement_t *pl) {
    return (vehicle_card(m) && pl->representation != 1) || pl->representation == 2;
}

/* A live actor engaging the player (gameplay.c: GP_ATTACK with the player as target). */
static int placement_shooter(const placement_t *pl) {
    if (cinema_mode || pl->actor < 0) return 0;
    const gameplay_actor_t *a = &gameplay.actors[pl->actor];
    return a->occupied && a->state == GP_ATTACK && a->target == -1;
}

/* How far a placement is considered: a card-capable placement with a resident atlas out to CARD_FAR, the rest MODEL_FAR,
 * unless the .pl row carries its own draw distance (placement_t.cull, tenths of a wu; cinematics ignore it, draw_models
 * never applies reach there). */
#define CULL_UNIT 0.1f
static float placement_reach(const model_t *m, const placement_t *pl, int translucent) {
    if (pl->cull) return (float)pl->cull * CULL_UNIT;
    return !translucent && m->card_mem && placement_may_card(m, pl) ? CARD_FAR : MODEL_FAR;
}

static const motion_card_t *placement_motion(const model_t *m, const placement_t *pl,
                                            impostor_sample_t *sample, float centre[3], float r[9]) {
    if (!placement_may_card(m, pl) || !pl->cinema_anim || pl->anim.anim < 0) return NULL;
    const motion_card_t *card = m->motion_cards;
    while (card && card->clip != (unsigned)pl->anim.anim) card = card->next;
    if (!card) return NULL;
    impostor_motion_sample(&card->motion, pl->anim.t, sample);
    anim_mat_t root;
    anim_mat_from(sample->rotation, sample->translation, &root);
    card_root_transform(pl, &root, sample->centre, centre, r);
    /* Cutscenes require cards above the compact yaw ring too; nearest baked view approximates elevation. */
    float delta[3] = {cam[0] - centre[0], cam[1] - centre[1], cam[2] - centre[2]};
    shz_vec3_t direction = shz_vec3_init(delta[0],delta[1],delta[2]);
    float up = shz_vec3_dot(shz_vec3_init(r[2],r[5],r[8]), direction);
    float distance = shz_vec3_magnitude_sqr(direction);
    return cinema_mode || card->motion.atlas.cels > 8 || up * up <= distance * .25f ? card : NULL;
}

static uint32_t frame_card_missing;
/* The weapon an armed actor holds, at its hand: world = place * skin[hand] * bind[hand] * marker (bind pose when not posed).
 * The weapon origin is the grip (grip marker "" in every a10 weapon class, objects.c:3969). */
static void capture_held(const model_t *m, const placement_t *pl, const anim_mat_t *skin) {
    const gameplay_actor_t *a = &gameplay.actors[pl->actor];
    if (a->weapon >= WPN_TYPES || a->state == GP_DEAD || !m->hand_ok || held_count >= GP_MAX_ACTORS) return;
    int w = held_models[a->weapon];
    if (w < 0 || !models[w].card_mem || !models[w].card) return;
    anim_mat_t place, local, world;
    placement_matrix(pl, &place);
    if (skin) anim_mat_mul(&skin[m->hand_node], &m->hand_local, &local);
    else local = m->hand_local;
    anim_mat_mul(&place, &local, &world);
    held_card_t *h = &held_cards[held_count++];
    h->model = (uint16_t)w;
    memcpy(h->pos, world.elem + 9, 12);
    shz_mat3x3_transpose((const shz_mat3x3_t *)world.elem, (shz_mat3x3_t *)h->r);   /* column-major -> row-major */
}

/* The object's bounding sphere, as the screen rectangle of its box, against the portal rectangle of each visible cluster it
 * reaches (compute_visibility's cluster_rect). 1 when the box reaches the eye (no rectangle, as chunk_in_view). */
static int placement_in_rects(const placement_t *pl, float rad) {
    float q[8][3], r[4];
    shz_xmtrx_load_3x4(&view_mat);
    for (int i = 0; i < 8; i++) {
        shz_vec3_t v = shz_xmtrx_transform_point3(shz_vec3_init(pl->pos[0] + (i & 1 ? rad : -rad), pl->pos[1] + (i & 2 ? rad : -rad),
                                                                pl->pos[2] + (i & 4 ? rad : -rad)));
        q[i][0] = v.x; q[i][1] = v.y; q[i][2] = v.z;
    }
    if (!screen_rect((const float (*)[3])q, 8, r))
        return 1;
    for (uint32_t k = 0; k < counts[1] && k < 256; k++) {
        if (!(pl->reach[k >> 5] >> (k & 31) & 1) || !has_rect[k])
            continue;
        const float *cr = cluster_rect[k];
        if (r[0] < cr[2] && r[2] > cr[0] && r[1] < cr[3] && r[3] > cr[1])
            return 1;
    }
    return 0;
}

static void draw_models(int translucent) {
    uint32_t n = 0;
    if (!translucent) {
        card_count = 0;
        held_count = 0;
        model_detail_count = 0;
        frame_card_missing = 0;
        if (placement_card) memset(placement_card, 0, placement_count);
    }
    for (uint32_t k = 0; k < placement_count; k++) {
        const placement_t *pl = &placements[k];
        if(pl->hidden) continue;
        const model_t *m = &models[pl->model];
        if (placement_may_card(m, pl) && !device_posed(m, pl)) {
            if (translucent) continue; /* one card, even for a model with only translucent shaders (a posed machine is a mesh in both passes) */
        } else if (!(translucent ? m->has_translucent : m->has_opaque) ||
                   (translucent && placement_card[k])) continue;
        float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], dz = pl->pos[2] - cam[2];
        float dist2 = shz_vec3_dot(shz_vec3_init(dx, dy, dz), shz_vec3_init(dx, dy, dz));
        float reach = placement_reach(m, pl, translucent);
        /* A live actor shooting at the player is never culled for range (unfair otherwise): card, else far mesh, any quality. */
        int shooter = placement_shooter(pl);
        if (!cinema_mode && !m->distant && !shooter && dist2 > reach * reach)
            continue;
        /* only what is in a cluster the camera can see (portals, as the world); outside every cluster it must be close */
        {
            uint32_t any = 0;
            for (int w = 0; w < 8; w++) any |= pl->reach[w] & vis_bits[w];
            int has_cluster = 0;
            for (int w = 0; w < 8; w++) has_cluster |= pl->reach[w] != 0;
            if (!cinema_mode && !m->distant && (has_cluster ? !any : (!shooter && dist2 > (MODEL_FAR * 0.5f) * (MODEL_FAR * 0.5f))))
                continue;
            /* OpenCE structure_visibility_find_objects: the sphere against the frustum of each rendered cluster it is in
             * (render_frustum_sphere_visible), the frustum being what that cluster shows through its portals. Here: the
             * sphere's screen rectangle against the cluster's portal rectangle (chunk_in_view does the same for the world). */
            if (!cinema_mode && !m->distant && has_cluster && portal_rects_on && !placement_in_rects(pl, m->radius * pl->scale))
                continue;
        }
        shz_vec3_t eye = shz_vec3_dot3(shz_vec3_init(dx, dy, dz),
            shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]),
            shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]),
            shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]));
        float x = eye.x, y = eye.y, z = eye.z;
        float rad = m->radius*pl->scale;
        /* OpenCE updates bounds from animated object nodes. Our cached radius
         * and placement origin describe the bind pose, not a walking clip.
         * Until animated bounds are exported, clip these actors per triangle. */
        if (!pl->cinema_anim && (z < -rad || (x > (z + rad) * frustum_x + rad) || (x < -(z + rad) * frustum_x - rad) ||
            (y > (z + rad) * frustum_y + rad) || (y < -(z + rad) * frustum_y - rad)))
            continue;
        /* OpenCE render_model: nothing below detail_cutoff_pixels[0] (projected diameter, render_frustum_sphere_diameter_in_pixels);
         * the value travels in impostors.pak, so only models with a card know it. Zero for most a10 models. */
        if (!pl->cinema_anim && m->card && m->card->cutoff0 > 0.0f && focal * 2.0f * rad < m->card->cutoff0 * (z > 0.1f ? z : 0.1f))
            continue;
        placement_order[n].d = dist2;
        placement_order[n++].i = (uint16_t)k;
    }
    qsort(placement_order, n, sizeof(chunk_key_t), chunk_key_cmp);
    /* Reserve submission for Halo and soldiers before nearer props spend the list.
     * PVR depth still resolves ship/ring occlusion normally. */
    uint32_t priority = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (models[placements[placement_order[k].i].model].distant ||
            placements[placement_order[k].i].movie_star || placements[placement_order[k].i].kind == 1) {
            chunk_key_t key = placement_order[k];
            memmove(&placement_order[priority + 1], &placement_order[priority],
                    (k - priority) * sizeof(*placement_order));
            placement_order[priority++] = key;
        }
    }
    uint32_t start = verts_left, floor = verts_left > OBJECT_VERTEX_BUDGET ? verts_left - OBJECT_VERTEX_BUDGET : 0;
    for (uint32_t k = 0; k < n; k++) {
        const placement_t *pl = &placements[placement_order[k].i];
        const model_t *m = &models[pl->model];
        float dist2 = placement_order[k].d;
        impostor_sample_t motion_sample;
        float motion_centre[3], motion_basis[9];
        const motion_card_t *motion = placement_motion(m, pl, &motion_sample, motion_centre, motion_basis);
        if (motion) {
            float dx = motion_centre[0] - cam[0], dy = motion_centre[1] - cam[1], dz = motion_centre[2] - cam[2];
            dist2 = dx*dx + dy*dy + dz*dz;
        }
        anim_mat_t skin[ANIM_MAX_NODES];
        /* A machine off its bind pose (device_posed) is posed at any range: an open door far away stays open. */
        int posed_device = !cinema_mode && device_posed(m, pl);
        int posed = posed_device || (pl->anim.anim >= 0 &&
                    (pl->cinema_anim ? m->cinema_rig != NULL : m->graph && m->rig) &&
                    (cinema_mode || dist2 < MODEL_ANIM_FAR * MODEL_ANIM_FAR));
        /* Cinematics keep character/prop meshes and use cards only for vehicles.
         * Gameplay retains its normal distance and vertex-budget LOD policy. */
        float size = m->radius * pl->scale * focal;
        impostor_choice_t choice = {
            .has_card = !translucent && (motion != NULL ||
                        (!pl->cinema_anim && m->card_mem != NULL && placement_may_card(m, pl))),
            /* A cutscene vehicle without a resident atlas is hidden (unless this placement asked for its mesh). */
            .force_card = placement_may_card(m, pl),
            /* Mesh override (OpenCE's only behaviour), a vehicle's included: the user chose it in dce-map-editor. */
            .force_mesh = pl->representation == 1,
            /* Never replace source limb animation with an idle picture. */
            .locked = m->distant || (cinema_mode && pl->representation != 2 && (!m->vehicle || pl->representation == 1)) ||
                      (pl->cinema_anim && !motion && !cinema_mode) ||
                      posed_device,   /* the card is baked closed: an open or moving machine is never a card */
            .animated = posed,
            .beyond_mesh = !cinema_mode && !m->distant && dist2 > MODEL_FAR * MODEL_FAR,
            .list_full = verts_left <= floor + 60,
            .pressure = lod_pressure,
            .hero = m->hero,
            .radius_px = dist2 > 1e-6f ? size * shz_inv_sqrtf(dist2) : 1e9f,
            .distance_sq = dist2,
            .spent = start - verts_left,
            .budget = OBJECT_VERTEX_BUDGET,
            /* VIDEO MORE object detail is gameplay only, like draw distance: cutscenes keep the High set (0 = defaults). */
            .lod_pixels = cinema_mode ? 0.0f : object_detail->lod_pixels,
            .card_pixels = cinema_mode ? 0.0f : object_detail->card_pixels,
            .card_distance = cinema_mode ? 0.0f : object_detail->card_distance,
            .actor = pl->actor >= 0,
            .shooter = placement_shooter(pl),
            .all_cards = !cinema_mode && object_detail->all_cards,
            .always_far = !cinema_mode && object_detail->always_far,
        };
        int mode = impostor_choose(&choice);
        if (mode == IMPOSTOR_DRAW_CARD) {
            card_queue[card_count++] = placement_order[k].i;
            placement_card[placement_order[k].i] = 1;
            continue;
        }
        if (mode == IMPOSTOR_DRAW_NONE) {
            if (!translucent && choice.force_card && !choice.has_card) frame_card_missing++;
            continue;
        }
        if (posed_device)
            PROFILE_JOB(FP_ANIMATION, pose_device(m, &devices.dev[pl->device], skin));
        else if (posed)
            PROFILE_JOB(FP_ANIMATION, pose_placement(m, &pl->anim, pl->cinema_anim, skin));
        build_ctx(m, pl, posed ? skin : NULL);
        draw_regions(m, mode == IMPOSTOR_DRAW_FAR, translucent, pl->variant);
        if (!translucent && pl->actor >= 0 && !cinema_mode) capture_held(m, pl, posed ? skin : NULL);
#if DETAIL_PASS
        /* Object detail: only a placement drawn whole (verts_left never fell to draw_part's stop, else the layer would land on
         * whatever lies behind a missing triangle) and unposed (draw_detail rebuilds the bind-pose draw_ctx: same z). */
        if (!translucent && m->detail && !posed && verts_left > 6 && model_detail_count < MODEL_DETAIL_MAX && detail_far > 0.0f) {
            float rad = m->radius * pl->scale, d = shz_sqrtf(dist2) - rad;
            if (d < detail_far) {
                model_detail_queue_t *q = &model_detail_queue[model_detail_count++];
                q->placement = placement_order[k].i;
                q->lod = mode == IMPOSTOR_DRAW_FAR;
                q->near_sq = d > 0.0f ? d * d : 0.0f;
            }
        }
#endif
    }
}

/* The cards the opaque pass chose, in the translucent list (blended ARGB1555 cut-outs; this PVR setup has no punch-through
 * list). Each faces the screen with the baked view nearest to the camera (impostor_pick), its up rolled from that view. */
static uint32_t frame_cards;
/* One impostor card: the view nearest the camera (impostor_pick, in model space through rot), its quad facing the camera at
 * `centre`, pulled toward the camera by `bias` (impostor_card), on the translucent list. 0 when culled. */
static int emit_card(const impostor_t *im, unsigned first_cell, const pvr_poly_hdr_t *hdr, const float centre[3],
                     const shz_mat3x3_t *rot, float half, float bias, uint32_t argb) {
    float local[3], view[3], vu[3], vr[3], q[4][3], uv[4];
    shz_vec3_t offset = shz_vec3_sub(shz_vec3_init(cam[0], cam[1], cam[2]),
                                     shz_vec3_init(centre[0], centre[1], centre[2]));
    shz_vec3_t in_model = shz_mat3x3_transform_vec3(rot, offset);   /* model = r^T * world */
    local[0] = in_model.x; local[1] = in_model.y; local[2] = in_model.z;
    unsigned cel = impostor_pick(im, local);
    const float *c = im->cel[cel];
    shz_vec3_t card_right = shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(c[3], c[4], c[5]));
    shz_vec3_t card_up = shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(c[6], c[7], c[8]));
    shz_vec3_t axis_r = shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]);
    shz_vec3_t axis_u = shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]);
    shz_vec3_t axis_f = shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]);
    shz_vec3_t in_view = shz_vec3_neg(shz_vec3_dot3(offset, axis_r, axis_u, axis_f));
    shz_vec3_t in_right = shz_vec3_dot3(card_right, axis_r, axis_u, axis_f);
    shz_vec3_t in_up = shz_vec3_dot3(card_up, axis_r, axis_u, axis_f);
    view[0] = in_view.x; view[1] = in_view.y; view[2] = in_view.z;
    vr[0] = in_right.x; vr[1] = in_right.y; vr[2] = in_right.z;
    vu[0] = in_up.x; vu[1] = in_up.y; vu[2] = in_up.z;
    if (view[2] - half > FAR_Z || !impostor_card(view, vu, vr, half, bias, near_z, q))
        return 0;
    impostor_uv(im, cel + first_cell, uv);
    pvr_prim((void *)hdr, sizeof(*hdr));
    for (int i = 0; i < 4; i++) {   /* TL, TR, BL, BR */
        float inv = shz_invf_fsrra(q[i][2]);
        pvr_vertex_t v;
        v.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.oargb = 0;
        v.argb = argb;
        v.x = 320.0f * rscale + q[i][0] * inv * focal * xsq * rscale;
        v.y = 240.0f * rscale - q[i][1] * inv * focal * rscale;
        v.z = inv;
        v.u = (i & 1) ? uv[2] : uv[0];
        v.v = (i & 2) ? uv[3] : uv[1];
        pvr_prim(&v, sizeof(v));
    }
    verts_left = verts_left > 4 ? verts_left - 4 : 0;
    frame_vertices += 4;
    frame_triangles += 2;
    return 1;
}

/* The weapons armed actors hold (capture_held): Dreamcast departure, a card instead of OpenCE's attached weapon object, with no
 * bias (the gun sits at its own depth against the hand and body, docs/IMPOSTORS.md held weapons). */
static void draw_held_cards(uint32_t argb) {
    for (uint32_t k = 0; k < held_count && verts_left > 12; k++) {
        const held_card_t *h = &held_cards[k];
        const model_t *m = &models[h->model];
        const impostor_t *im = m->card;
        if (!im || !m->card_mem) continue;
        const shz_mat3x3_t *rot = (const shz_mat3x3_t *)h->r;   /* row-major read column-major: _transpose is r * v */
        shz_vec3_t world = shz_vec3_add(shz_vec3_init(h->pos[0], h->pos[1], h->pos[2]),
            shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(im->centre[0], im->centre[1], im->centre[2])));
        float centre[3] = { world.x, world.y, world.z };
        if (emit_card(im, 0, &m->card_hdr, centre, rot, im->half, 0.0f, argb))
            frame_cards++;
    }
}

static void draw_cards(void) {
    frame_cards = 0;
    float b = brightness < 1.0f ? brightness : 1.0f;
    uint32_t grey = (uint32_t)(b * 255.0f);
    uint32_t argb = 0xff000000u | grey << 16 | grey << 8 | grey;
    for (uint32_t k = 0; k < card_count && verts_left > 12; k++) {
        const placement_t *pl = &placements[card_queue[k]];
        const model_t *m = &models[pl->model];
        const impostor_t *im = m->card;
        const float *r = pl->r, s = pl->scale;
        float centre[3];
        impostor_sample_t sample;
        float basis[9];
        const motion_card_t *motion = placement_motion(m, pl, &sample, centre, basis);
        if (!motion && (!im || pl->cinema_anim)) continue;
        /* r is row-major; read as a SH4ZAM (column-major) matrix it is the transpose, so _transpose is r * v. */
        const shz_mat3x3_t *rot = (const shz_mat3x3_t *)r;
        if (motion) { im = &motion->motion.atlas; rot = (const shz_mat3x3_t *)basis; }
        else {   /* world = r * model */
            shz_vec3_t world = shz_vec3_add(shz_vec3_init(pl->pos[0], pl->pos[1], pl->pos[2]),
                shz_vec3_scale(shz_mat3x3_transform_vec3_transpose(rot,
                    shz_vec3_init(im->centre[0], im->centre[1], im->centre[2])), s));
            centre[0] = world.x; centre[1] = world.y; centre[2] = world.z;
        }
        float half = (motion ? sample.half : im->half) * s;
        if (emit_card(im, motion ? sample.first_cell : 0, motion ? &motion->hdr : &m->card_hdr, centre, rot, half,
                      half * CARD_BIAS, argb))
            frame_cards++;
    }
    draw_held_cards(argb);
}

/* Upload the impostor atlases of the loaded models, most placed first, while VRAM stays above CARD_VRAM_RESERVE (model and
 * particle textures still upload lazily during play) and the atlases under CARD_VRAM_MAX. A model left without one keeps
 * the gameplay mesh rules. Required cutscene cards are validated at the existing loading boundary. */
#define CARD_VRAM_RESERVE (768u * 1024u)
#define CARD_VRAM_MAX ((cinema_mode ? 4096u : 2048u) * 1024u)
static void load_motion_cards(void);

/* A card is asked for by a cutscene actor (REPRESENTATION 2 of this BSP) or a .pl placement (byte 29 == 2). The mesh is
 * still needed when another instance of the model keeps it: the card actors then draw cards and the mesh actors meshes. */
static int model_card_requested(const model_t *m) { return m->cinematic_card_requested || m->placement_card; }
static int model_mesh_requested(const model_t *m) {
    return m->cinematic_mesh_requested || (m->placement_mesh && (m->placement_card || m->vehicle));
}
/* A vehicle follows the card policy (always a card, hidden without its atlas) unless every placement / actor of it in this
 * BSP asked for the mesh (byte 29 == 1 / REPRESENTATION 1): then it is an ordinary mesh model, the user's choice. A vehicle
 * with card and mesh instances is a mixed model: cards where asked, mesh textures resident for the rest. */
static int vehicle_card(const model_t *m) {
    return m->vehicle && (model_card_requested(m) || !model_mesh_requested(m));
}

/* The model's state for impostor.c's residency policy (pure, host-tested). */
static impostor_card_state_t model_card_state(const model_t *m) {
    impostor_card_state_t s = { .vehicle = vehicle_card(m), .card_requested = model_card_requested(m),
                                .mesh_requested = model_mesh_requested(m),
                                .atlas = m->card_mem ? IMPOSTOR_ATLAS_RESIDENT : m->card_fail };
    if (cinema_mode && m->cinema_blob) {
        s.clips_needed = m->cinema_set.anim_count;
        for (unsigned clip = 0; clip < s.clips_needed; clip++) {
            const motion_card_t *card = m->motion_cards;
            while (card && card->clip != clip) card = card->next;
            if (card) s.clips_resident++;
        }
    }
    return s;
}

static void load_cards(void) {
    if (!model_count)
        return;
    int pak_ok = 0;
    uint32_t head[2], *table = NULL;
    uint16_t *uses = NULL;
    uint8_t *blob = NULL, *tex = NULL;
    FILE *f = fopen(map_file("impostors.pak"), "rb");
    if (!f || !read_at(f, 0, head, 8) || memcmp(head, "DCIP", 4) || head[1] > 1024 ||
        !(table = malloc(head[1] * 12 + 4)) || !(uses = calloc(model_count, sizeof(uint16_t))) ||
        !(blob = malloc(IMPOSTOR_HEADER + IMPOSTOR_MAX_CELS * IMPOSTOR_CEL_BYTES)) ||
        !loading_read(f, 8, table, head[1] * 12))
        goto done;
    pak_ok = 1;
    for (uint32_t i = 0; i < placement_count; i++)
        if (uses[placements[i].model] < UINT16_MAX) uses[placements[i].model]++;
    /* Static atlases first (an explicit request, a scene vehicle, then the rest), the scripted clip atlases after them
     * (load_motion_cards below): a requested model's static atlas is reserved before any clip can take its VRAM. */
    for (int pass = 0; pass < 3; pass++) {
      for (;;) {
        int pick = -1;
        for (uint32_t i = 0; i < model_count; i++) {
            int requested = model_card_requested(&models[i]) && !vehicle_card(&models[i]);
            int held = models[i].held_card && !cinema_mode;   /* a weapon an armed actor holds: drawn only as its card */
            int eligible = vehicle_card(&models[i]) || requested || held;
            if (eligible && !models[i].card_tried &&
                (requested || held || (cinema_mode && models[i].scene_actor_model) ? 0 :
                                          cinema_mode && models[i].card_required ? 1 : 2) == pass &&
                (pick < 0 || uses[i] > uses[pick])) pick = (int)i;
        }
        if (pick < 0)
            break;
        model_t *m = &models[pick];
        m->card_tried = 1;
        /* OpenCE cinematic movie stars retain meshes; do not spend atlas VRAM on them. */
        if (m->distant || (cinema_mode && !vehicle_card(m) && !model_card_requested(m)))
            continue;
        uint32_t row = 0;
        while (row < head[1] && table[row * 3] != m->tag) row++;
        if (row == head[1]) {
            m->card_fail = IMPOSTOR_ATLAS_NO_ROW;
            continue;
        }
        m->card_only = 1;
        uint32_t offset = table[row * 3 + 1], size = table[row * 3 + 2];
        uint32_t want = size < IMPOSTOR_HEADER + IMPOSTOR_MAX_CELS * IMPOSTOR_CEL_BYTES ? size
                      : IMPOSTOR_HEADER + IMPOSTOR_MAX_CELS * IMPOSTOR_CEL_BYTES;
        impostor_t *im = malloc(sizeof(impostor_t));
        const char *label = asset_tag_name(m->tag);
        loading_show("Loading object card", label ? label : "impostors.pak");
        if (!im || !loading_read(f, offset, blob, want) || impostor_parse(im, blob, want) < 0 ||
            im->tex_offset + im->tex_size > size) {
            free(im);
            m->card_fail = IMPOSTOR_ATLAS_BAD;
            continue;
        }
        uint32_t bytes = (im->tex_size + 31) & ~31u;
        pvr_ptr_t mem = NULL;
        if (card_vram + bytes <= CARD_VRAM_MAX && pvr_mem_available() >= bytes + CARD_VRAM_RESERVE &&
            (tex = memalign(32, bytes)) && loading_read(f, offset + im->tex_offset, tex, im->tex_size) &&
            (mem = pvr_mem_malloc(bytes)))
            pvr_txr_load(tex, mem, bytes);
        free(tex);
        tex = NULL;
        if (!mem) {
            printf("Object card skipped (VRAM): tag %lu, %lu KB resident\n", (unsigned long)m->tag, (unsigned long)(card_vram / 1024));
            free(im);
            m->card_fail = IMPOSTOR_ATLAS_VRAM;
            continue;
        }
        pak_texture e;
        memset(&e, 0, sizeof(e));
        e.side = im->side; e.fmt = im->fmt; e.flags = im->flags; e.mips = im->mips;
        gpu_texture t;
        memset(&t, 0, sizeof(t));
        t.mem = mem;
        make_headers(&t, &e);
        m->card = im;
        m->card_mem = mem;
        m->card_bytes = bytes;
        m->card_hdr = t.tr;
        card_vram += bytes;
      }
    }
done:
    free(table); free(uses); free(blob);
    if (f) fclose(f);
    if (!pak_ok)   /* no usable impostors.pak: every requested static atlas is missing */
        for (uint32_t i = 0; i < model_count; i++)
            if (!models[i].card_mem && !models[i].card_fail && !models[i].distant &&
                (vehicle_card(&models[i]) || model_card_requested(&models[i]))) {
                models[i].card_tried = 1;
                models[i].card_fail = IMPOSTOR_ATLAS_NO_PAK;
            }
    if (cinema_mode) load_motion_cards();
}

/* Scene/clip keyed atlases: I/O and uploads only at loading boundaries. A requested card whose clips are missing, stale or
 * over budget degrades to the mesh (resolve_card_requests); a vehicle's is hidden. */
#define MOTION_CARD_RAM_MAX (256u * 1024u)
static void load_motion_cards(void) {
    if (!cinema_mode) return;
    FILE *f = fopen(map_file("campaign/scripted_impostors.pak"), "rb");
    uint32_t head[2], *table = NULL;
    if (!f) return;
    if (!read_at(f, 0, head, 8) || memcmp(head, "DCSP", 4) || head[1] > 4096 ||
        !(table = malloc(head[1] * 12 + 4)) || !loading_read(f, 8, table, head[1] * 12) ||
        fseek(f, 0, SEEK_END)) goto done;
    long length = ftell(f);
    if (length < 0) goto done;
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        if ((!vehicle_card(m) && !m->cinematic_card_requested) || !m->cinema_blob || m->motion_tried ||
            (m->hero && !m->cinematic_card_requested) || m->distant) continue;
        /* A requested model without its static atlas degrades to the mesh whatever its clips do: spend no VRAM on them. */
        if (!vehicle_card(m) && !m->card_mem) continue;
        m->motion_tried = 1;
        unsigned loaded = 0;
        for (uint32_t j = 0; j < head[1]; j++) {
            uint32_t key = table[j*3], offset = table[j*3+1], size = table[j*3+2];
            unsigned clip = (key >> 16) & 255u;
            if (key >> 24 != stats_scene || (key & 65535u) != m->tag || clip >= m->cinema_set.anim_count) continue;
            const motion_card_t *resident = m->motion_cards;
            while (resident && resident->clip != clip) resident = resident->next;
            if (resident) { loaded++; continue; }
            if (size < 32 || size > 256u * 1024u || offset < 8 + head[1] * 12 ||
                offset > (uint32_t)length || size > (uint32_t)length - offset) continue;
            uint8_t *blob = memalign(32, (size + 31) & ~31u);
            motion_card_t *card = calloc(1, sizeof(*card));
            if (!blob || !card) { free(blob); free(card); break; }
            loading_show("Loading scripted object card", asset_tag_name(m->tag));
            int valid = loading_read(f, offset, blob, size) &&
                        impostor_motion_parse(&card->motion, blob, size) == 0;
            uint32_t bytes = (card->motion.atlas.tex_size + 31) & ~31u;
            uint32_t metadata = card->motion.texture_offset;
            if (!valid || card->motion.graph_crc != m->cinema_crc || card->motion.model_crc != m->model_crc ||
                card->motion.frames != anim_frame_count(&m->cinema_set, (int)clip) ||
                metadata > size || card->motion.atlas.tex_size > size - metadata ||
                bytes + card_vram > CARD_VRAM_MAX || pvr_mem_available() < bytes + CARD_VRAM_RESERVE ||
                metadata + sizeof(*card) + motion_card_ram > MOTION_CARD_RAM_MAX ||
                !(card->data = malloc(metadata)) || !(card->mem = pvr_mem_malloc(bytes))) {
                free(card->data); free(card); free(blob); continue;
            }
            /* Texture DMA includes alignment padding at the end of our allocation. */
            memset(blob + size, 0, ((size + 31) & ~31u) - size);
            pvr_txr_load(blob + metadata, card->mem, bytes);
            memcpy(card->data, blob, metadata);
            free(blob);
            /* Rebind borrowed root/pose pointers to retained metadata. */
            if (impostor_motion_parse(&card->motion, card->data, metadata) < 0) {
                pvr_mem_free(card->mem); free(card->data); free(card); continue;
            }
            pak_texture entry;
            memset(&entry, 0, sizeof(entry));
            entry.side = card->motion.atlas.side; entry.fmt = card->motion.atlas.fmt;
            entry.flags = card->motion.atlas.flags; entry.mips = card->motion.atlas.mips;
            gpu_texture texture;
            memset(&texture, 0, sizeof(texture)); texture.mem = card->mem;
            make_headers(&texture, &entry);
            card->hdr = texture.tr; card->bytes = bytes;
            card->metadata_bytes = metadata + sizeof(*card);
            card->clip = clip; card->next = m->motion_cards; m->motion_cards = card;
            card_vram += bytes; motion_card_ram += card->metadata_bytes;
            loaded++;
        }
        printf("Scripted cards: scene %u model %lu clips %u/%u, atlas %lu KB metadata %lu KB\n",
               stats_scene, (unsigned long)m->tag, loaded, m->cinema_set.anim_count,
               (unsigned long)(card_vram / 1024), (unsigned long)(motion_card_ram / 1024));
    }
done:
    free(table); fclose(f);
}

/* Settle every card request once the atlases are loaded. OpenCE draws every object as a mesh (render_objects.c
 * render_object_list), so a card is the Dreamcast VRAM/vertex adaptation and a request that cannot be satisfied (no atlas
 * row, unreadable atlas, VRAM cap or reserve, missing clips, motion RAM cap) degrades PER MODEL to the mesh: the atlas is
 * released for the mesh textures, its placements lose representation 2, and the reason is logged. It never fails the
 * scene. A vehicle has no mesh fallback (its textures do not fit 8 MB of VRAM): it stays hidden, as before. */
static void resolve_card_requests(void) {
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        impostor_card_state_t state = model_card_state(m);
        int verdict = impostor_card_verdict(&state);
        m->card_degraded = verdict == IMPOSTOR_CARD_DEGRADE;
        if (verdict != IMPOSTOR_CARD_DEGRADE && verdict != IMPOSTOR_CARD_HIDE) continue;
        const char *name = asset_tag_name(m->tag);
        printf("%s: %s (tag %lu): %s", verdict == IMPOSTOR_CARD_HIDE ? "Vehicle card unavailable; vehicle hidden" :
               "Card request degraded to mesh", name ? name : "?", (unsigned long)m->tag, impostor_card_reason(&state));
        if (state.clips_needed) printf(" (clips %u/%u)", state.clips_resident, state.clips_needed);
        printf(", %lu KB atlas, %lu KB VRAM free\n", (unsigned long)(card_vram / 1024), (unsigned long)(pvr_mem_available() / 1024));
        if (m->card_degraded) {
            free_cards(m);   /* its VRAM now belongs to the mesh textures */
            m->card_only = 0;
        }
    }
    /* Placements read from the .pl file keep their request only when it was met; cutscene actors are rebuilt each frame. */
    for (uint32_t k = 0; k < static_placement_count; k++)
        placements[k].representation = (uint8_t)impostor_card_representation(
            placements[k].representation, models[placements[k].model].card_degraded ? IMPOSTOR_CARD_DEGRADE : IMPOSTOR_CARD_OK);
}

/* First-person weapon: the engine's own state machine and overlays (fp_weapon.c) over the pistol's graph, drawn as the pistol
 * and the Chief's hands, both models over that one graph. */
static fp_weapon_t fp;
static int fp_ready;                          /* the weapon and its graph are there */
static anim_mat_t fp_world[ANIM_MAX_NODES];   /* graph matrices of this frame, camera space (x forward, y left, z up) */
static float throttle_forward, throttle_left;
static int airborne;

static void viewmodel_init(void) {
    viewmodel=gun_models[weapon.kind];armsmodel=hand_models[weapon.kind];
    fp_ready = viewmodel && viewmodel->graph && viewmodel->rig;
    if (fp_ready) {
        fp_init(&fp, &viewmodel->graph->set);
        fp_message(&fp, FP_MSG_READY);
    }
}

static void viewmodel_update(float dt, int ev, int mag_before, int drew) {
    if (!fp_ready)
        return;
    if (drew) fp_message(&fp, FP_MSG_READY);
    if (ev & WPN_EV_FIRE) fp_message(&fp, FP_MSG_FIRE);
    if (ev & WPN_EV_RELOAD) fp_message(&fp, mag_before == 0 ? FP_MSG_RELOAD_EMPTY : FP_MSG_RELOAD_FULL);
    fp_update(&fp, dt, throttle_forward, throttle_left, airborne, yaw, pitch);
    anim_mat_t root;
    anim_mat_identity(&root);
    fp_build(&fp, weapon.mag, &root, fp_world);
}

/* Advance the idle loops of animated bipeds near the camera. */
static void update_placement_anims(float dt) {
    for (uint32_t k = 0; k < placement_count; k++) {
        placement_t *pl = &placements[k];
        if (pl->anim.anim < 0)
            continue;
        float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], dz = pl->pos[2] - cam[2];
        if (dx * dx + dy * dy + dz * dz < MODEL_ANIM_FAR * MODEL_ANIM_FAR)
            anim_update(&models[pl->model].graph->set, &pl->anim, dt);
    }
}

/* The weapon's and hands' animations are in camera space (x forward, y left, z up; the gun is 0.12..0.2 wu ahead and 0.03..0.12
 * below the eye, the hands start 0.07 behind it) and were made for this field of view: the rig is drawn exactly at the eye, with the
 * rasterizer's first-person near plane (what is behind the eye is clipped, as in the game). */
#define VM_NEAR 0.01171875f   /* rasterizer_global_defaults.first_person_weapon_near_clip_distance */
static void draw_viewmodel(int translucent) {
    if (!viewmodel || !walk_mode || cinema_mode || (campaign_mode && !campaign_armed))
        return;
    placement_t pl;
    pl.scale = 1.0f;
    for (int i = 0; i < 3; i++)
        pl.pos[i] = cam[i];
    /* rig x -> forward, y -> left, z -> up */
    for (int i = 0; i < 3; i++) {
        pl.r[i * 3 + 0] = fwd_axis[i];
        pl.r[i * 3 + 1] = -right_axis[i];
        pl.r[i * 3 + 2] = up_axis[i];
    }
    near_z = VM_NEAR;
    flash_models = 0;   /* Dreamcast choice: OpenCE lights the gun and arms too (ligh flags 25 lack dont_light_own_object), see docs */
    anim_mat_t skin[ANIM_MAX_NODES];
    if (fp_ready) {
        rig_skin(viewmodel->rig, fp_world, skin);
        build_ctx(viewmodel, &pl, skin);
        draw_regions(viewmodel, 0, translucent, 0);
        if (armsmodel && armsmodel->rig) {
            rig_skin(armsmodel->rig, fp_world, skin);
            build_ctx(armsmodel, &pl, skin);
            draw_regions(armsmodel, 0, translucent, 0);
        }
    } else {   /* no animations on the disc: the bare gun in front of the camera, bind pose */
        pl.scale = 1.5f;
        for (int i = 0; i < 3; i++)
            pl.pos[i] = cam[i] + fwd_axis[i] * 0.30f + right_axis[i] * 0.11f - up_axis[i] * 0.085f;
        build_ctx(viewmodel, &pl, NULL);
        draw_regions(viewmodel, 0, translucent, 0);
    }
    near_z = NEAR_Z_WORLD;
    flash_models = flash_objects;
}

/* ---- weapon/impact/explosion particles (fx.c): camera-facing quads from the Halo particle sheets in bitmaps.pak ----
 * Drawn at the end of the translucent list so they depth-test against the world in both render paths. Additive sheets add
 * light (flash, sparks, fire); smoke blends. One header per sheet and blend, built when the sheet first loads. */
static pvr_poly_hdr_t fx_hdr[FX_SHEETS][2];
static uint8_t fx_hdr_state[FX_SHEETS];   /* 0 untried, 1 ready, 2 unavailable */
static void reset_fx_headers(void) { memset(fx_hdr_state,0,sizeof(fx_hdr_state)); }

static int fx_sheet_ready(unsigned sheet) {
    if (fx_hdr_state[sheet] == 0) {
        fx_hdr_state[sheet] = 2;
        int entry = find_entry(fx_sheet_tag(sheet), 0);
        gpu_texture *t = texture_for(entry);
        if (t) {
            const pak_texture *e = &entries[entry];
            for (int additive = 0; additive < 2; additive++) {
                pvr_poly_cxt_t c;
                pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e), t->mem, PVR_FILTER_BILINEAR);
                c.gen.culling = PVR_CULLING_NONE;
                c.depth.write = PVR_DEPTHWRITE_DISABLE;
                c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
                if (additive) {
                    c.blend.src = PVR_BLEND_ONE;
                    c.blend.dst = PVR_BLEND_ONE;
                }
                pvr_poly_compile(&fx_hdr[sheet][additive], &c);
            }
            fx_hdr_state[sheet] = 1;
        }
    }
    return fx_hdr_state[sheet] == 1;
}

static void draw_fx(void) {
    if (!walk_mode || cinema_mode)
        return;
    for (int i = 0; i < FX_MAX && verts_left > 12; i++) {
        const fx_particle_t *p = &fx_pool.p[i];
        if (!p->live || !fx_sheet_ready(p->sheet))
            continue;
        float dx = p->pos[0] - cam[0], dy = p->pos[1] - cam[1], dz = p->pos[2] - cam[2];
        float vx = dx * right_axis[0] + dy * right_axis[1] + dz * right_axis[2];
        float vy = dx * up_axis[0] + dy * up_axis[1] + dz * up_axis[2];
        float vz = dx * fwd_axis[0] + dy * fwd_axis[1] + dz * fwd_axis[2];
        float s = fx_size(p);
        if (vz - s < near_z || vz > FAR_Z || fabsf(vx) > (vz + s) * frustum_x + s || fabsf(vy) > (vz + s) * frustum_y + s)
            continue;
        float fade = fx_fade(p);
        int add = (p->flags & FX_ADDITIVE) != 0;
        uint32_t argb;
        if (add)   /* additive ignores alpha: fade the colour */
            argb = 0xff000000u | ((uint32_t)(p->rgb[0] * fade * 255.0f) << 16) | ((uint32_t)(p->rgb[1] * fade * 255.0f) << 8) |
                   (uint32_t)(p->rgb[2] * fade * 255.0f);
        else
            argb = ((uint32_t)(fade * 0.7f * 255.0f) << 24) | ((uint32_t)(p->rgb[0] * 255.0f) << 16) |
                   ((uint32_t)(p->rgb[1] * 255.0f) << 8) | (uint32_t)(p->rgb[2] * 255.0f);
        float uv[4];
        fx_sprite_uv(p->sheet, p->variant, uv);
        shz_sincos_t spin=shz_sincosf(p->rot);
        float co=spin.cos*s,si=spin.sin*s;
        float inv = shz_invf_fsrra(vz);
        pvr_prim(&fx_hdr[p->sheet][add], sizeof(fx_hdr[0][0]));
        for (int k = 0; k < 4; k++) {
            float cx = (k & 1) ? 1.0f : -1.0f, cy = (k & 2) ? -1.0f : 1.0f;   /* TL, TR, BL, BR */
            pvr_vertex_t v;
            v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.oargb = 0;
            v.argb = argb;
            v.x = 320.0f * rscale + (vx + cx * co - cy * si) * inv * focal * xsq * rscale;
            v.y = 240.0f * rscale - (vy + cx * si + cy * co) * inv * focal * rscale;
            v.z = inv;
            v.u = (k & 1) ? uv[2] : uv[0];
            v.v = (k & 2) ? uv[3] : uv[1];
            pvr_prim(&v, sizeof(v));
        }
        verts_left = verts_left > 4 ? verts_left - 4 : 0;
        frame_vertices += 4;
        frame_triangles += 2;
    }
}

#if DETAIL_PASS
/* chunk_order index where the opaque world pass ran out of vertex budget (that chunk may be cut short, those after it were
 * not drawn): draw_detail stops there, or its GEQUAL no-z-write layer would land on what lies behind the missing surface. */
static uint32_t op_world_end;

/* Object detail (DCMD v2), ahead of the BSP's within MODEL_DETAIL_VERTEX_BUDGET: each queued placement's bind-pose draw_ctx again
 * and draw_regions in detail mode, so the region permutation, LOD, parts, cull and clip are the opaque pass's. */
static void draw_model_detail(void) {
    uint32_t sub = verts_left > MODEL_DETAIL_VERTEX_BUDGET + 6 ? MODEL_DETAIL_VERTEX_BUDGET + 6 : verts_left;
    uint32_t rest = verts_left - sub;
    verts_left = sub;
    for (uint32_t k = 0; k < model_detail_count && verts_left > 6; k++) {
        const model_detail_queue_t *q = &model_detail_queue[k];
        if (q->placement >= placement_count) continue;
        const placement_t *pl = &placements[q->placement];
        const model_t *m = &models[pl->model];
        model_detail_near_sq = q->near_sq;
        build_ctx(m, pl, NULL);
        draw_regions(m, q->lod, 0, pl->variant);
    }
    verts_left += rest;
}

/* Detail layers over the opaque world (kind 0 only: alpha-tested and blended surfaces get none in this phase), nearest chunks
 * first, in the TR list. Stops at detail_far (VIDEO MORE detail distance, 0 = off) with the layer faded to neutral by then
 * (detail_fade.h), and per layer at the converter's far distance (past it the PVR samples the grey mips: 2 x grey x dst = dst). Spends at most DETAIL_VERTEX_BUDGET and never the last DETAIL_RESERVE vertices of the list, so
 * it can never be what drops geometry (it does not count as a list-full hit). Object detail (draw_model_detail) goes first, inside
 * that budget. */
static void draw_detail(void) {
    if ((!material_detail_texture && !model_detail_count) || detail_far <= 0.0f || verts_left <= DETAIL_RESERVE + 6)
        return;
    uint32_t avail = verts_left - DETAIL_RESERVE;
    if (avail > DETAIL_VERTEX_BUDGET + 6)
        avail = DETAIL_VERTEX_BUDGET + 6;
    uint32_t held = verts_left - avail;   /* draw_chunk stops at 6 left: hide the rest from it */
    verts_left = avail;
    detail_mode = 1;
    detail_fade_p = detail_fade_init(detail_far);
    draw_alpha = 255;
    draw_kind = 0;
    draw_model_detail();   /* objects first: they are the nearer, smaller set (rocks, trunks) */
    detail_xf_chunk = NULL;   /* draw_part reused xf */
    const float far_sq = detail_far * detail_far;
    for (uint32_t k = 0; material_detail_texture && k < chunk_order_count && verts_left > 6; k++) {
        float d = chunk_order[k].d;
        if (d > far_sq)
            break;   /* sorted nearest first: everything after is farther */
        const bsp_chunk *c = &chunks[chunk_order[k].i];
        if (k >= op_world_end)
            break;   /* the opaque pass drew nothing from here on */
        if (materials[c->material].kind != 0 || !texture_for(material_texture[c->material]))
            continue;   /* draw_list(0) skipped it (no base texture): no surface to lay detail on */
        for (int l = 0; l < 2 && verts_left > 6; l++) {
            const bsp_detail_layer *layer = &detail_layers[c->material * 2 + l];
            if (material_detail_texture[c->material][l] < 0 || d > layer->far_sq)
                continue;
            gpu_texture *t = texture_for(material_detail_texture[c->material][l]);
            if (!t)
                continue;
            detail_su = layer->su;
            detail_sv = layer->sv;
            const pvr_poly_hdr_t *header = layer->func == DETAIL_FUNC_MUL ? &t->detail_mul : &t->detail_mul2;
            detail_offset_n = layer->func == DETAIL_FUNC_MUL ? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2;
            pvr_prim(header, sizeof(*header));
            draw_chunk(c);
        }
    }
    detail_offset_n = 0.0f;
    detail_mode = 0;
    detail_xf_chunk = NULL;
    verts_left += held;
}
#endif

/* list 0: opaque, 1: alpha (kind 1, and kind 3 alpha-tested drawn blended: no punch-through list in this PVR setup) */
static void draw_list(int translucent) {
    verts_left = LIST_VERTEX_BUDGET;
    PROFILE_JOB(FP_MODELS, draw_viewmodel(translucent));   /* first: the vertex budget must not starve it */
    if (!translucent)
        PROFILE_JOB(FP_MODELS, draw_models(0));            /* objects and characters before the world, capped at OBJECT_VERTEX_BUDGET so the world keeps the rest */
    unsigned bsp_job = frame_profile_enter(&frame_profile, FP_BSP, timer_us_gettime64());
#if DETAIL_PASS
    if (!translucent)
        op_world_end = chunk_order_count;
#endif
    for (uint32_t k = 0; k < chunk_order_count; k++) {   /* nearest chunks first for the same reason */
        const bsp_chunk *c = &chunks[chunk_order[k].i];
        if ((materials[c->material].kind != 0) != translucent)
            continue;
        uint8_t kind = materials[c->material].kind;
        gpu_texture *t = texture_for(material_texture[c->material]);
        if (!t && kind != 4) continue;
        draw_alpha = kind == 4 ? 72 : 255;
        const pvr_poly_hdr_t *header = !t ? &glass_header :
            translucent && space_engine_ready && materials[c->material].shader == space_engine_shader
                ? &space_engine_header : !translucent ? &t->op : kind == 2 ? &t->add : &t->tr;
        pvr_prim(header, sizeof(*header));
        draw_chunk(c);
        draw_alpha = 255;
        frame_chunks++;
#if DETAIL_PASS
        if (!translucent && verts_left <= 6 && op_world_end == chunk_order_count)
            op_world_end = k;   /* this chunk may be cut short: draw_detail stops before it */
#endif
    }
    frame_profile_enter(&frame_profile, bsp_job, timer_us_gettime64());
    if (translucent) {
        PROFILE_JOB(FP_MODELS, draw_models(1));            /* blended things go over the world */
        draw_cards();
        PROFILE_JOB(FP_FX, draw_fx());
#if DETAIL_PASS
        PROFILE_JOB(FP_DETAIL, draw_detail());   /* last: the rest of the list keeps its budget */
#endif
    }
    if (verts_left <= 6)
        prof_budget_hits++;   /* this list ran out of vertex budget: geometry was dropped */
    if (!translucent) {
        uint32_t used = LIST_VERTEX_BUDGET - verts_left;
        if (verts_left <= 6 || used > LOD_PRESSURE_ON) {
            lod_pressure = 1;
            lod_calm_frames = 0;
        } else if (lod_pressure && used < LOD_PRESSURE_OFF && ++lod_calm_frames >= LOD_PRESSURE_HOLD) {
            lod_pressure = 0;
        }
    }
}

/* ---- on-screen stats: seven-segment digits from flat quads (no font texture needed) ---- */
static pvr_poly_hdr_t flat_header;

static void rect(float x, float y, float w, float h, uint32_t argb) {
    if(!(x<=0 && w>=640)) {
        x = 320.0f + (x - 320.0f) * xsq;
        w *= xsq;
    }
    x *= hud_scale; y *= hud_scale; w *= hud_scale; h *= hud_scale;
    pvr_vertex_t v = { 0 };
    v.argb = argb;
    v.z = 1000.0f;
    pvr_prim(&flat_header, sizeof(flat_header));
    v.flags = PVR_CMD_VERTEX; v.x = x; v.y = y; pvr_prim(&v, sizeof(v));
    v.x = x + w; pvr_prim(&v, sizeof(v));
    v.x = x; v.y = y + h; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = x + w; pvr_prim(&v, sizeof(v));
}

void level_menu_rect(float x,float y,float w,float h,uint32_t color) {
    rect(x,y,w,h,color);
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

/* CPU is frame wall time excluding explicit PVR waits, an estimate of main-loop
 * occupancy. GPU is completed PVR render time, including both RTT passes. */
static unsigned stats_percent(uint64_t used,uint64_t total) {
    if(!total) return 0;
    return used>=total?100:(unsigned)((used*100+total/2)/total);
}

static void sys_usage(unsigned *ram_pct,unsigned *vram_pct) {
    struct mallinfo mi=mallinfo();
    uintptr_t heap_end=(uintptr_t)mm_sbrk(0);
    size_t total=HW_MEMSIZE;
    size_t heap_top=_arch_mem_top-THD_KERNEL_STACK_SIZE;
    size_t free_ram=mi.fordblks+(heap_end<heap_top?heap_top-heap_end:0);
    size_t used_ram=total-(free_ram>total?total:free_ram);
    *ram_pct=stats_percent(used_ram,total);
    size_t free_vram=pvr_mem_available(),vram_total=8u*1024*1024;
    size_t used_vram=vram_total-(free_vram>vram_total?vram_total:free_vram);
    *vram_pct=stats_percent(used_vram,vram_total);
    if(used_ram>resource_peak_ram) resource_peak_ram=used_ram;
    if(used_vram>resource_peak_vram) resource_peak_vram=used_vram;
    uint32_t audio=sfx_resident_bytes()+dialogue_aica_reserved_bytes();
    if(audio>resource_peak_audio) resource_peak_audio=audio;
}

static void sample_resource_peaks(void) {
    unsigned ram,vram;
    sys_usage(&ram,&vram);
}

/* Late-frame counter for the VERBOSE cutscene row. */
static uint64_t diag_cut_start_ms;  /* wall clock when the cutscene timeline started */
static uint32_t diag_cut_late_total;
static void diag_track(uint64_t frame_us) {
    if(cinema_mode && frame_us>50000) diag_cut_late_total++;
}

/* VERBOSE rows: only what is needed to place a fault. Cutscene: timeline vs
 * wall clock (missed cues), camera and the actor nearest to it (camera inside
 * a head), actor ground height (sunk models). Gameplay: position/ground,
 * tutorial and script gate, voice/music, actors, frame spikes. */
static void verbose_row(float y,const char *line) {
    hud_small_text(19,y+1,line,0xe0000000);
    hud_small_text(18,y,line,0xffffe8a0);
}

static void draw_verbose(float y) {
    char line[160];
    if(frame_profile.valid) {
        const double *m=frame_profile.mean;
        double busy=100.0*(frame_profile.frame_ms-m[FP_WAIT])/frame_profile.frame_ms;
        snprintf(line,sizeof(line),"FRAME %.1fms busy %.1f%% worst %.1fms hitches %u (0.5s avg)",frame_profile.frame_ms,busy,frame_profile.worst_ms,frame_profile.hitches);
        verbose_row(y,line);
        snprintf(line,sizeof(line),"ms update %.1f vis %.1f BSP %.1f models %.1f anim %.1f",m[FP_UPDATE],m[FP_VISIBILITY],m[FP_BSP],m[FP_MODELS],m[FP_ANIMATION]);
        verbose_row(y+14,line);
        snprintf(line,sizeof(line),"ms audio %.1f upload %.1f wait %.1f present %.1f HUD %.1f other %.1f",m[FP_AUDIO],m[FP_UPLOAD],m[FP_WAIT],m[FP_PRESENT],m[FP_HUD],m[FP_OTHER]);
        verbose_row(y+28,line);
        snprintf(line,sizeof(line),"ms AI %.1f physics %.1f script %.1f actors %.1f FX %.1f detail %.1f",m[FP_AI],m[FP_PHYSICS],m[FP_SCRIPT],m[FP_ACTORS],m[FP_FX],m[FP_DETAIL]);
        verbose_row(y+42,line);
    } else verbose_row(y,"FRAME timing warming up");
    snprintf(line,sizeof(line),"DRAW chunks %lu detail %lu transformed %lu submitted %lu list-full %lu",(unsigned long)frame_chunks,
             (unsigned long)frame_detail_chunks,(unsigned long)frame_transforms,(unsigned long)frame_vertices,(unsigned long)(prof_budget_hits-frame_budget_start));
    verbose_row(y+56,line);
    snprintf(line,sizeof(line),"PEAK RAM %lu KB  VRAM %lu KB  tracked AICA %lu KB",
             (unsigned long)(resource_peak_ram/1024),(unsigned long)(resource_peak_vram/1024),
             (unsigned long)(resource_peak_audio/1024));
    verbose_row(y+70,line);
    snprintf(line,sizeof(line),"GPU screen %.1fms (%s direct)",stats_present_ns*1e-6,screen_low?"320x240":"640x480");
    verbose_row(y+84,line);
    y+=98;
    unsigned long worst=prof_worst_ms;
    if(cinema_mode) {
        const cinematic_frame_t *f=cinematic_frame();
        if(!f) return;
        float wall=(timer_ms_gettime64()-diag_cut_start_ms)*.001f;
        snprintf(line,sizeof(line),"SYNC wall %.1fs  timeline %.1fs  drift %+.1fs  late %lu  worst %lums  dlg %s",
                 wall,f->elapsed,wall-f->elapsed,(unsigned long)diag_cut_late_total,worst,dialogue_busy()?"playing":"idle");
        verbose_row(y,line);
        snprintf(line,sizeof(line),"CAM %.2f %.2f %.2f  yaw %.2f pit %.2f  fov %.2f  bsp %u",
                 cam[0],cam[1],cam[2],yaw,pitch,f->fov,(unsigned)f->bsp);
        verbose_row(y+14,line);
        int best=-1;float best_d=1e30f;
        for(uint32_t i=0;i<f->actor_count;i++) {
            const float *p=f->actors[i].position;
            float dx=p[0]-cam[0],dy=p[1]-cam[1],dz=p[2]-cam[2],d=dx*dx+dy*dy+dz*dz;
            if(d<best_d) { best_d=d;best=(int)i; }
        }
        if(best>=0) {
            const cinematic_actor_t *a=&f->actors[best];
        snprintf(line,sizeof(line),"NEAR obj %lu tag %lu  dist %.2f  at %.2f %.2f %.2f  anim %ld  actors %lu",
                     (unsigned long)a->object_index,(unsigned long)a->model_tag,shz_sqrtf(best_d),a->position[0],a->position[1],a->position[2],
                     (long)a->animation_index,(unsigned long)f->actor_count);
        } else snprintf(line,sizeof(line),"NEAR none  actors 0");
        verbose_row(y+28,line);
        snprintf(line,sizeof(line),"CARDS %lu drawn  %lu missing extras  %lu KB atlas",
                 (unsigned long)frame_cards,(unsigned long)frame_card_missing,(unsigned long)(card_vram/1024));
        verbose_row(y+42,line);
    } else {
        int live=0;
        float near_d=1e30f;
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied) {
            live++;
            const float *p=gameplay.actors[i].pos;
            float dx=p[0]-cam[0],dy=p[1]-cam[1],dz=p[2]-cam[2],d=dx*dx+dy*dy+dz*dz;
            if(d<near_d) near_d=d;
        }
        snprintf(line,sizeof(line),"POS %.2f %.2f %.2f  yaw %.2f pit %.2f  ground %d  hp %.0f sh %.0f",
                 cam[0],cam[1],cam[2],yaw,pitch,player_grounded,gameplay.player.health,gameplay.player.shield);
        verbose_row(y,line);
        snprintf(line,sizeof(line),"SCRIPT tut %d (%.0fs)  armed %d  event %s  voiceq %u  dlg %s  music %ld",
                 tutorial_stage,tutorial_time,campaign_armed,campaign.pending_valid?"WAITING":"none",voice_write-voice_read,
                 dialogue_busy()?"playing":"idle",(long)campaign_music);
        verbose_row(y+14,line);
        if(live) snprintf(line,sizeof(line),"ACTORS %d live  nearest %.1f  fps %.0f  worst %lums",live,shz_sqrtf(near_d),fps_shown,worst);
        else snprintf(line,sizeof(line),"ACTORS none live  fps %.0f  worst %lums",fps_shown,worst);
        verbose_row(y+28,line);
        unsigned carded=0;
        for(uint32_t i=0;i<model_count;i++) carded+=models[i].card_mem!=NULL || models[i].motion_cards!=NULL;
        snprintf(line,sizeof(line),"CARDS %lu drawn  %u models  %lu KB  pressure %d",
                 (unsigned long)frame_cards,carded,(unsigned long)(card_vram/1024),lod_pressure);
        verbose_row(y+42,line);
    }
}

static void draw_stats(void) {
    char line[160],load[64];
    unsigned ram,vram;sys_usage(&ram,&vram);
    if(stats_valid) snprintf(load,sizeof(load),"CPU~ %u%%  GPU %u%%",stats_cpu,stats_gpu);
    else snprintf(load,sizeof(load),"CPU~ --%%  GPU --%%");
    snprintf(line,sizeof(line),"%s  RAM %u%%  VRAM %u%%  Tris %lu",load,ram,vram,(unsigned long)frame_triangles);
    /* Under the objective in gameplay; inside the top letterbox in cutscenes. */
    float y=cinema_mode?2:94;
    hud_small_text(19,y+1,line,0xe0000000);
    hud_small_text(18,y,line,0xffd0e8ff);
    if(cinema_mode) {
        const cinematic_frame_t *f=cinematic_frame();
        if(f) {
            snprintf(line,sizeof(line),"Scene %u/3: %.65s  Frame %lu",stats_scene+1,f->title?f->title:"",
                     (unsigned long)(f->motion_elapsed*30.0f));
            hud_small_text(19,y+21,line,0xe0000000);
            hud_small_text(18,y+20,line,0xffd0e8ff);
        }
    }
    if(show_stats>=2) draw_verbose(y+(cinema_mode?44:20));
}

/* Highest surface below zmax under (x, y) among the visible chunks, or -1e30. Fallback floor when no collision BSP loaded. */
static float floor_below(float x, float y, float zmax) {
    float best = -1e30f;
    for (uint32_t i = 0; i < counts[2]; i++) {
        const bsp_chunk *c = &chunks[i];
        if (!visible[c->cluster] || x < c->lo[0] || x > c->hi[0] || y < c->lo[1] || y > c->hi[1] || c->lo[2] > zmax)
            continue;
        const bsp_vertex *v = &vertices[c->first_vertex];
        const uint16_t *idx = &indices[c->first_index];
        uint32_t cursor = 0, end = 0;
        while (cursor < c->index_count) {
            if (bsp_strips && cursor >= end) {
                uint32_t length = idx[cursor++];
                if (length > c->index_count - cursor)
                    break; /* truncated strip */
                end = cursor + length;
            } else if (!bsp_strips) {
                end = c->index_count;
            }
            if (end - cursor < 3) {
                cursor = end;
                continue;
            }
            uint32_t a_index = idx[cursor], b_index = idx[cursor + 1], d_index = idx[cursor + 2];
            cursor += bsp_strips ? 1 : 3;
            if (a_index >= c->vertex_count || b_index >= c->vertex_count || d_index >= c->vertex_count)
                continue;
            /* Barycentric floor height is independent of strip winding. */
            const bsp_vertex *a = &v[a_index], *b = &v[b_index], *d = &v[d_index];
            float den = (b->y - d->y) * (a->x - d->x) + (d->x - b->x) * (a->y - d->y);
            if (fabsf(den) < 1e-8f)
                continue;
            float inv_den = shz_invf(den);
            float l0 = ((b->y - d->y) * (x - d->x) + (d->x - b->x) * (y - d->y)) * inv_den;
            float l1 = ((d->y - a->y) * (x - d->x) + (a->x - d->x) * (y - d->y)) * inv_den;
            if (l0 < 0 || l1 < 0 || l0 + l1 > 1)
                continue;
            float z = l0 * a->z + l1 * b->z + (1 - l0 - l1) * d->z;
            if (z <= zmax && z > best)
                best = z;
        }
    }
    return best;
}

/* Muzzle flash and bullet impacts: flat quads projected from world space (drawn over the scene, no occlusion test). */
static int project(const float p[3], float *sx, float *sy, float *depth) {
    shz_xmtrx_load_3x4(&view_mat);
    shz_vec3_t v = shz_xmtrx_transform_point3(shz_vec3_init(p[0], p[1], p[2]));
    if (v.z < near_z)
        return 0;
    float inv = shz_invf_fsrra(v.z);
    *sx = 320.0f + v.x * inv * focal * xsq;   /* full-resolution (HUD) space */
    *sy = 240.0f - v.y * inv * focal;
    *depth = v.z;
    return 1;
}

static void draw_weapon_effects(void) {
    uint64_t flash_now = timer_ms_gettime64();
    float flash_dt = flash_last_ms ? (flash_now - flash_last_ms) * 0.001f : 0.0f;
    flash_last_ms = flash_now;
    flashlight_update(&flash, flash_dt > 0.1f ? 0.1f : flash_dt, flash_active() && !gameplay.player.dead);
    if (!walk_mode || cinema_mode)
        return;
    /* muzzle flash and impacts are particles now (fx.c, draw_fx). The HUD is the OpenCE tag HUD (hud_game.c, docs/HUD.md). */
    hud_frame_t f;
    memset(&f, 0, sizeof(f));
    f.visible = !campaign_mode || !gameplay.player.dead;
    f.hide = hud_hide; f.blink = hud_blink; f.controls = hud_controls;
    f.ticks = (int)(timer_ms_gettime64() * 30 / 1000);
    f.weapon_kind = campaign_mode && !campaign_armed ? -1 : (int)weapon.kind;   /* no weapon until the cryo tube tutorial ends: OpenCE's "empty" weapon HUD */
    f.mag = weapon.mag;
    f.mag_capacity = weapon_mag_capacity(&weapon);
    f.reserve = weapon.reserve;
    f.reloading = weapon.reload_t > 0;
    f.can_fire = !f.reloading && weapon.cooldown <= 0 && weapon.mag > 0;
    f.trigger_held = hud_trigger;
    f.throw_held = hud_throw;
    f.shield = campaign_mode ? gameplay.player.shield / 100.0f : 1.0f;
    f.health = campaign_mode ? gameplay.player.health / 100.0f : 1.0f;
    f.dead = campaign_mode && gameplay.player.dead;
    f.light_on = flashlight_meter(&flash);   /* hud_unit.c:879: the aux meter shows once integrated_light_power == 1 */
    f.shield_charging =campaign_mode && !gameplay.player.dead && gameplay.player.hurt_delay <= 0.0f && gameplay.player.shield < 100.0f;
    f.grenades = campaign_mode ? gameplay.player.grenades : 0;
    f.zoom_level = zoom_level;
    f.motion_sensor = campaign_mode;
    memcpy(f.eye, cam, sizeof(f.eye)); memcpy(f.right, right_axis, sizeof(f.right));
    memcpy(f.forward, fwd_axis, sizeof(f.forward)); memcpy(f.up, up_axis, sizeof(f.up));
    f.yaw = yaw;
    if (campaign_mode) {   /* motion sensor units: the actors' body centres, enemies and friends */
        static float unit_pos[GP_MAX_ACTORS][3];
        static uint8_t unit_flag[GP_MAX_ACTORS];
        for (int i = 0; i < GP_MAX_ACTORS; i++) {
            const gameplay_actor_t *a = &gameplay.actors[i];
            unit_flag[i] = 0;
            if (!a->occupied || a->state == GP_DEAD) continue;
            unit_pos[i][0] = a->pos[0]; unit_pos[i][1] = a->pos[1]; unit_pos[i][2] = a->pos[2] + a->height * 0.5f;
            unit_flag[i] = HUD_UNIT_VALID | (a->faction == GP_COVENANT || a->faction == GP_FLOOD ? HUD_UNIT_ENEMY : 0) |
                           (a->state == GP_ATTACK ? HUD_UNIT_FIRING : 0);
        }
        f.unit_count = GP_MAX_ACTORS; f.unit_pos = unit_pos; f.unit_flags = unit_flag;
        if (gameplay.player.hit_serial != last_hit_serial) {   /* player_effects.c:1282: the damage arrows */
            last_hit_serial = gameplay.player.hit_serial;
            hud_game_hit(f.ticks, gameplay.player.hit_source, cam, right_axis, fwd_axis, up_axis);
        }
        if ((hud_hide & HUD_PIECE_MOTION) && tutorial_stage >= 5) {   /* tutorial_motiontracker (script 56): the player in motiontracker_1 */
            if (motion_volume == -2) {
                motion_volume = -1;
                for (uint32_t v = 0; v < campaign.volume_count; v++)
                    if (!strcmp(campaign.volumes[v].name, "motiontracker_1")) { motion_volume = (int)v; break; }
            }
            if (motion_volume >= 0 && campaign_contains(&campaign.volumes[motion_volume], cam)) hud_hide &= ~HUD_PIECE_MOTION;
        }
        hud_game_objective(cinema_mode ? NULL : campaign_objective(&campaign));
        const campaign_event_t *event = campaign_event(&campaign);
        if (event && event->type == CAMP_TUTORIAL && campaign.state.difficulty == 1) {
            /* the a10 tutorial's own messages (levels10\hud messages): the DC pad is the legacy layout, a stick turns and moves */
            static const char *const help[] = { "tutorial_looking_1l", "tutorial_looking_2l", NULL, "hud_shield_1", "tutorial_moving_1l" };
            hud_game_help(help[tutorial_stage < 5 ? tutorial_stage : 4]);
        } else hud_game_help(NULL);
    }
    f.autoaim_level = aim_has ? aim_cur.autoaim : 0.0f;
    f.target_distance = aim_has ? aim_cur.distance * 3.048f : 0.0f;   /* world units to metres */
    f.target_height = aim_has ? (aim_cur.position[2] - cam[2]) * 3.048f : 0.0f;
    hud_game_frame(&f);
}

static int video_option(int value, int count, int fallback) { return value >= 0 && value < count ? value : fallback; }

/* The VIDEO options that cost no VRAM: widescreen, HUD margin and the Dreamcast performance options (draw distance, object
 * detail, particles, flashlight on objects, detail distance). Level start and every resume; NULL = the defaults. */
static void video_apply_options(const video_t *video) {
    xsq = video && video->widescreen ? 0.75f : 1.0f;
    hud_game_set_margin(video ? video->hud_margin : HUD_MARGIN_DEFAULT);
    hud_set_aspect(xsq);
    draw_scale = video_draw_scale[video_option(video ? video->draw_distance : -1, VIDEO_DRAW_COUNT, VIDEO_DRAW_DEFAULT)];
    far_gameplay = map_far * draw_scale;
    model_far = MODEL_FAR_BASE * draw_scale;
    card_far = CARD_FAR_BASE * draw_scale;
    object_detail = &impostor_detail_levels[video_option(video ? video->object_detail : -1, IMPOSTOR_DETAIL_LEVELS,
                                                         IMPOSTOR_DETAIL_LEVELS - 1)];
    particle_cap = (unsigned)video_particle_cap[video_option(video ? video->particles : -1, VIDEO_PARTICLE_COUNT,
                                                             VIDEO_PARTICLE_DEFAULT)];
    fx_set_cap(&fx_pool, particle_cap);
    flash_objects = video ? video->flash_objects != 0 : 1;
    flash_models = flash_objects;
    detail_far = video_detail_distance[video_option(video ? video->detail_distance : -1, VIDEO_DETAIL_DISTANCE_COUNT,
                                                    VIDEO_DETAIL_DISTANCE_DEFAULT)];
}

/* The 3D resolution is the video mode: index 0 is 320x240 (the video hardware doubles the pixels), 1 is 640x480. Everything, HUD
 * included, draws in the mode's pixels; the world through rscale, the 640x480 HUD code through hud_scale. A change applies when
 * the next level or cutscene starts (the PVR is re-initialised), not from the pause menu. */
static int video_low(const video_t *video) {
    return video && video->res_index == 0;
}

static void video_setup_target(const video_t *video) {
    rscale = screen_low ? 0.5f : 1.0f;
    hud_scale = rscale;
    (void)video;
}

/* Level PVR set-up and tear-down: the video mode first (pvr_shutdown before vid_set_mode), then the PVR. */
static void level_pvr_start(const video_t *video) {
    pvr_shutdown();
    screen_low = video_low(video);
    vid_set_mode(screen_low ? DM_320x240 : DM_640x480, PM_RGB565);
    pvr_init(&level_pvr);
}

static void menu_pvr_start(void) {
    pvr_shutdown();
    screen_low = 0;
    rscale = hud_scale = 1.0f;
    vid_set_mode(DM_640x480, PM_RGB565);
    pvr_init_defaults();
}

static void video_setup(const video_t *video) {
    video_setup_target(video);
    video_apply_options(video);
}

/* Opens the first list of a scene and books the time as PVR wait. KOS pvr_scene.c pvr_start_ta_rendering: with
 * vbuf_doublebuf_disabled the first pvr_list_begin after a pvr_scene_begin* blocks in pvr_wait_render_done until the previous
 * render has finished (the TA and the renderer share the one vertex buffer). Before this was booked here it hid in FP_OTHER. */
static void scene_first_list(pvr_list_t list) {
    uint64_t t = timer_us_gettime64();
    PROFILE_JOB(FP_WAIT, pvr_list_begin(list));
    prof_wait_us += (uint32_t)(timer_us_gettime64() - t);
}

/* GPU time of the render that finished last (KOS pvr_misc.c: rnd_last_time is stamped at RENDERDONE), 0 if unknown. */
static uint64_t last_render_ns(void) {
    pvr_stats_t s;
    return pvr_get_stats(&s) == 0 && s.rnd_last_time < 1000000000ULL ? s.rnd_last_time : 0;
}

/* Before VRAM is freed or the PVR shut down: KOS pvr_wait_ready waits until the last scene starts rendering. */
static void render_drain(void) {
    pvr_wait_ready();
}

static void frame_counters_reset(void) {
    frame_triangles = 0;
    frame_vertices = 0;
    frame_chunks = 0;
    frame_transforms = 0;frame_detail_chunks = 0;frame_budget_start = prof_budget_hits;
    frame_upload_us = 0;
}

static int chunk_key_cmp(const void *a, const void *b) {
    float d = ((const chunk_key_t *)a)->d - ((const chunk_key_t *)b)->d;
    return d < 0 ? -1 : d > 0;
}

/* The chunks that can be seen this frame (cluster visible, inside the view), nearest first. */
static void build_chunk_order(void) {
    chunk_order_count = 0;
    for (uint32_t i = 0; i < counts[2]; i++) {
        const bsp_chunk *c = &chunks[i];
        if (!(chunk_owner && counts[1] <= 64 ? (chunk_owner[i] & vis64) != 0 : visible[c->cluster]) || !chunk_in_view(c, i))
            continue;
        /* distance to the nearest point of the box, not its centre: a big floor under the eye has a far centre, sorted last it was
         * the first thing dropped when the budget ran out */
        float d[3];
        for (int k = 0; k < 3; k++)
            d[k] = cam[k] < c->lo[k] ? c->lo[k] - cam[k] : cam[k] > c->hi[k] ? cam[k] - c->hi[k] : 0.0f;
        chunk_order[chunk_order_count].d = shz_vec3_magnitude_sqr(shz_vec3_init(d[0],d[1],d[2]));
        chunk_order[chunk_order_count++].i = (uint16_t)i;
    }
    qsort(chunk_order, chunk_order_count, sizeof(chunk_key_t), chunk_key_cmp);
}

static void space_quad(const pvr_poly_hdr_t *header, float y0, float y1, float z,
                       float u0, float v0, float u1, float v1, uint32_t color) {
    float w = 640.0f * rscale;
    pvr_vertex_t v = { 0 };
    v.argb = color;
    v.z = z;
    pvr_prim(header, sizeof(*header));
    v.flags = PVR_CMD_VERTEX; v.x = 0; v.y = y0 * rscale; v.u = u0; v.v = v0; pvr_prim(&v, sizeof(v));
    v.x = w; v.u = u1; pvr_prim(&v, sizeof(v));
    v.x = 0; v.y = y1 * rscale; v.u = u0; v.v = v1; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = w; v.u = u1; pvr_prim(&v, sizeof(v));
}

static void gsky_draw(int blended);

static void draw_space_backdrop(void) {
    if (map_current() != MAP_A10) { gsky_draw(0); return; }   /* any other map: its own sky model */
    if (sky_index < 0 || (space_nebula < 0 && space_stars < 0) || sky_mesh_backdrop()) return;
    /* fallback without the sky model: a screen-space strip scrolled by the view */
    float u = yaw * (1.0f / 6.2831853f);
    float v = pitch * 0.12f;
    int entry = space_nebula >= 0 ? space_nebula : space_stars;
    space_quad(&textures[entry].op, 0, 480, 1e-12f, u, v, u + 1, v + 1, 0xffffffff);
}

static void draw_space_detail(void) {
    if (map_current() != MAP_A10) { gsky_draw(1); return; }
    if (sky_index < 0 || sky_mesh_detail()) return;
    /* Additive black pixels disappear; far depth keeps sky behind Halo and PoA. */
    float u = yaw * (1.0f / 6.2831853f);
    float v = pitch * 0.12f;
    if (space_nebula >= 0 && space_stars >= 0)
        space_quad(&space_stars_header, 0, 480, 2e-12f, u, v, u + 1, v + 1, 0xffd0e4ff);
    if (space_galaxy >= 0)
        space_quad(&space_galaxy_header, 160 - pitch * 45, 320 - pitch * 45,
                   3e-12f, u, 0, u + 1, 1, 0xffc0dfff);
}

/* The two planet cards are geometry in Halo's sky_x10 model, rather than BSP
 * surfaces.  Rotate with the camera but do not translate: sky stays distant.
 * Their source bitmaps carry the planet edge in alpha. */
static const float sky_planet_vertices[2][4][5] = {
    {
        { .566243231f,-.173471645f, .749172211f,.005038527f,.002288888f },
        {-.122562259f,-.874873936f, .459380299f,.994738072f,.002288888f },
        { .801846862f, .000910516f,-.232905105f,.003554310f,.993285928f },
        { .113041751f,-.700491965f,-.522697151f,.994777130f,.994750816f }
    },
    {
        {-.251921177f,.185136497f,.124711171f,.005038527f,.002288888f },
        {-.209734797f,.212489754f,.157597288f,.994738072f,.002288888f },
        {-.240818039f,.222739995f,.079191096f,.003554310f,.993285928f },
        {-.198631659f,.250093281f,.112077229f,.994777130f,.994750816f }
    }
};

/* OpenCE render_sky.c render_sky: the sky is its model (sky 0 sky\space\space, sky 1 sky\sky_x10\sky_x10), its nodes at the
 * camera position and drawn before the objects, so it turns with the view. The port keeps the model's star sphere and galaxy
 * band (regions 01.space, 02.galaxy) from models.pak at unit radius, rotated by the camera axes and never translated. */
#define SKY_MAX_VERTICES 288
#define SKY_MAX_INDICES 1536   /* a10 skies: 199 vertices, 1008 indices */
typedef struct {
    uint16_t sphere, galaxy;                 /* index counts: sphere first, then the band */
    float v[SKY_MAX_VERTICES][5];            /* unit-radius position, u v (with the model's base map scale) */
    uint16_t idx[SKY_MAX_INDICES];
} sky_mesh_t;
static sky_mesh_t sky_mesh[2];

static void load_sky_mesh(int sky, const char *name) {
    sky_mesh_ready[sky] = 0;
    if (!model_pak || !model_index) return;
    uint32_t k = find_tag(model_index, model_index_count, name);
    if (k == model_index_count) return;
    uint32_t size = model_index[k * 3 + 2];
    uint8_t *d = malloc(size);
    if (!d || !loading_read(model_pak, model_index[k * 3 + 1], d, size) || size < 72 || memcmp(d, "DCMD", 4)) { free(d); return; }
    uint16_t h[8];
    uint32_t off[9], vcount;
    float us, vs;
    memcpy(h, d + 4, 16); memcpy(&vcount, d + 20, 4); memcpy(&us, d + 28, 4); memcpy(&vs, d + 32, 4); memcpy(off, d + 36, 36);
    sky_mesh_t *s = &sky_mesh[sky];
    unsigned nv = 0, ni = 0;
    float radius = 0;
    s->sphere = s->galaxy = 0;
    for (int want = 0; want < 2; want++)
        for (unsigned r = 0; r < h[2]; r++) {
            const uint8_t *region = d + off[1] + r * 40;
            if (!strstr((const char *)region, want ? "galaxy" : "space")) continue;
            uint16_t first_perm;
            int16_t g;
            memcpy(&first_perm, region + 32, 2);
            if (first_perm >= h[3]) continue;
            memcpy(&g, d + off[2] + first_perm * 48 + 32, 2);
            if (g < 0 || g >= h[5]) continue;
            uint16_t first_part, part_count;
            memcpy(&first_part, d + off[5] + g * 8, 2);
            memcpy(&part_count, d + off[5] + g * 8 + 2, 2);
            for (unsigned q = 0; q < part_count && first_part + q < h[6]; q++) {
                uint32_t p[4];
                memcpy(p, d + off[6] + (first_part + q) * 40 + 4, 16);   /* first vertex, count, first index, count */
                if (p[0] + p[1] > vcount || nv + p[1] > SKY_MAX_VERTICES || ni + p[3] > SKY_MAX_INDICES) continue;
                for (uint32_t i = 0; i < p[1]; i++) {
                    const uint8_t *src = d + off[7] + (p[0] + i) * 24;
                    int16_t uv[2];
                    memcpy(s->v[nv + i], src, 12);
                    memcpy(uv, src + 16, 4);
                    s->v[nv + i][3] = uv[0] * (us / 32767.0f);
                    s->v[nv + i][4] = uv[1] * (vs / 32767.0f);
                    float l = shz_sqrtf(shz_vec3_dot(shz_vec3_init(s->v[nv + i][0], s->v[nv + i][1], s->v[nv + i][2]),
                                                     shz_vec3_init(s->v[nv + i][0], s->v[nv + i][1], s->v[nv + i][2])));
                    if (!want && l > radius) radius = l;
                }
                const uint16_t *src = (const uint16_t *)(d + off[8]) + p[2];
                for (uint32_t i = 0; i + 2 < p[3]; i += 3)
                    if (src[i] < p[1] && src[i + 1] < p[1] && src[i + 2] < p[1])
                        for (int c = 0; c < 3; c++) s->idx[ni++] = (uint16_t)(nv + src[i + c]);
                nv += p[1];
            }
            if (want) s->galaxy = (uint16_t)(ni - s->sphere); else s->sphere = (uint16_t)ni;
        }
    free(d);
    if (!s->sphere || radius <= 0) return;
    for (unsigned i = 0; i < nv; i++)
        for (int c = 0; c < 3; c++) s->v[i][c] /= radius;
    sky_mesh_ready[sky] = 1;
}

static void space_planet_triangle(const float *a, const float *b, const float *c, uint32_t argb, float depth) {
    const float *in[3] = { a, b, c };
    float poly[8][XF_STRIDE], tmp[8][XF_STRIDE];
    int count = 0;
    const float *last = in[2];
    /* A Threshold corner starts behind the opening camera.  Clip it before
     * dividing by depth, or the planet stretches across the screen. */
    for (int j = 0; j < 3; j++) {
        const float *cur = in[j];
        int old_in = last[2] >= .001f, new_in = cur[2] >= .001f;
        if (old_in != new_in) {
            float t = (.001f - last[2]) * shz_invf(cur[2] - last[2]);
            for (int k = 0; k < XF_STRIDE; k++)
                poly[count][k] = last[k] + (cur[k] - last[k]) * t;
            poly[count++][2] = .001f;
        }
        if (new_in) memcpy(poly[count++], cur, XF_STRIDE * sizeof(float));
        last = cur;
    }
    if (count < 3) return;
    count = clip_side(poly, count, tmp, 0,  1.0f, frustum_x);
    if (count < 3) return;
    count = clip_side(tmp, count, poly, 0, -1.0f, frustum_x);
    if (count < 3) return;
    count = clip_side(poly, count, tmp, 1,  1.0f, frustum_y);
    if (count < 3) return;
    count = clip_side(tmp, count, poly, 1, -1.0f, frustum_y);
    if (count < 3) return;
    for (int i = 1; i + 1 < count; i++) {
        const float *corners[3] = { poly[0], poly[i], poly[i + 1] };
        for (int k = 0; k < 3; k++) {
            const float *v = corners[k];
            float inv = shz_invf_fsrra(v[2]);
            pvr_vertex_t out = { 0 };
            out.flags = k == 2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            out.argb = argb;
            out.x = (320.0f + v[0] * inv * focal * xsq) * rscale;
            out.y = (240.0f - v[1] * inv * focal) * rscale;
            /* PVR uses reciprocal depth for BOTH visibility and UV perspective.
             * A constant makes the card affine (warps at its diagonal). Scale
             * all reciprocals equally: preserve UVs, keep sky behind space
             * models. With z >= .001, sky reciprocal depth stays <= 1e-6. */
            out.z = inv * depth;
            out.u = v[3]; out.v = v[4];
            pvr_prim(&out, sizeof(out));
        }
    }
}

static void draw_space_planets(void) {
    if (sky_index < 0) return;
    const int planet[2] = { space_threshold, space_basis };
    for (int p = 0; p < 2; p++) {
        if (planet[p] < 0) continue;
        float v[4][XF_STRIDE] = { 0 };
        for (int i = 0; i < 4; i++) {
            const float *s = sky_planet_vertices[p][i];
            for (int k = 0; k < 3; k++) {
                const float *axis = k == 0 ? right_axis : k == 1 ? up_axis : fwd_axis;
                /* Source sky\space planet cards are sky_x10 rotated +90 degrees. */
                float x = sky_index == 0 ? -s[1] : s[0];
                float y = sky_index == 0 ? s[0] : s[1];
                v[i][k] = x * axis[0] + y * axis[1] + s[2] * axis[2];
            }
            v[i][3] = s[3]; v[i][4] = s[4];
        }
        pvr_prim(&textures[planet[p]].tr, sizeof(textures[planet[p]].tr));
        space_planet_triangle(v[0], v[1], v[2], 0xffffffff, 1e-9f);
        space_planet_triangle(v[2], v[1], v[3], 0xffffffff, 1e-9f);
    }
}

/* One shader layer over the sky mesh: camera rotation only, map scale (us, vs) on the model UVs. Depth is depth / view z;
 * unit radius keeps it under 1e-9 / z, so the layers stay behind the planet cards and every object. */
static void sky_layer(const sky_mesh_t *s, unsigned first, unsigned count, const pvr_poly_hdr_t *header,
                      float us, float vs, uint32_t argb, float depth) {
    static float xv[SKY_MAX_VERTICES][XF_STRIDE];
    static uint8_t done[SKY_MAX_VERTICES];
    memset(done, 0, sizeof(done));
    pvr_prim(header, sizeof(*header));
    for (unsigned t = first; t + 2 < first + count; t += 3) {
        for (int c = 0; c < 3; c++) {
            unsigned i = s->idx[t + c];
            if (done[i]) continue;
            done[i] = 1;
            for (int k = 0; k < 3; k++) {
                const float *axis = k == 0 ? right_axis : k == 1 ? up_axis : fwd_axis;
                xv[i][k] = s->v[i][0] * axis[0] + s->v[i][1] * axis[1] + s->v[i][2] * axis[2];
            }
            xv[i][3] = s->v[i][3] * us;
            xv[i][4] = s->v[i][4] * vs;
        }
        const float *a = xv[s->idx[t]], *b = xv[s->idx[t + 1]], *c = xv[s->idx[t + 2]];
        if (a[2] < .001f && b[2] < .001f && c[2] < .001f) continue;   /* behind the eye */
        space_planet_triangle(a, b, c, argb, depth);
    }
}

/* sky\sky_x10\shaders\space (chicago): star mask x3 multiply, stars x16 x10 add, nebula x1 add. sky\space\shaders\space: star
 * mask x3, stars x16 x10. The port draws the nebula opaque (else the stars), the stars added over it, and leaves out the mask. */
static int sky_mesh_backdrop(void) {
    if (sky_index < 0 || sky_index > 1 || !sky_mesh_ready[sky_index]) return 0;
    const sky_mesh_t *s = &sky_mesh[sky_index];
    if (space_nebula < 0 && space_stars < 0) return 1;
    if (space_nebula >= 0)
        sky_layer(s, 0, s->sphere, &textures[space_nebula].op, 1, 1, 0xffffffff, 1e-12f);
    else
        sky_layer(s, 0, s->sphere, &textures[space_stars].op, 16, 10, 0xffffffff, 1e-12f);
    return 1;
}

/* Any map but a10 (docs/MAPS.md): OpenCE render_sky.c draws the sky's model at the camera, before the world, so it turns with the
 * view and never moves. The port loads the current cluster's sky model (map.bin skies) from models.pak: every region's best
 * geometry, each part with its shader's base map (convert_models.py), scaled to unit radius; opaque parts go on the opaque list
 * first, alpha / additive parts on the translucent list, each later region in front of the earlier ones (00.sky, then land,
 * clouds, rings...). One sky resident; it reloads when the cluster's sky changes. */
#define GSKY_MAX_PARTS 48
typedef struct { pvr_poly_hdr_t hdr; int entry; uint16_t first, count; uint8_t blended; } gsky_part_t;
static struct {
    int sky;
    uint16_t nv, ni, np;
    float (*v)[5];
    float (*xv)[XF_STRIDE];
    uint16_t *idx;
    gsky_part_t part[GSKY_MAX_PARTS];
} gsky = { .sky = -1 };

static void gsky_free(void) {
    free(gsky.v); free(gsky.xv); free(gsky.idx);
    memset(&gsky, 0, sizeof(gsky));
    gsky.sky = -1;
}

static int gsky_uses(int entry) {
    for (unsigned i = 0; i < gsky.np; i++) if (gsky.part[i].entry == entry) return 1;
    return 0;
}

static void gsky_load(int sky) {
    gsky_free();
    gsky.sky = sky;   /* tried: a sky that cannot load is not retried every frame */
    const map_data_t *md = map_data();
    if (sky < 0 || (unsigned)sky >= md->sky_count || md->skies[sky].model == WPN_NONE || !model_pak || !model_index) return;
    uint32_t k = 0;
    while (k < model_index_count && model_index[k * 3] != md->skies[sky].model) k++;
    if (k == model_index_count) return;
    uint32_t size = model_index[k * 3 + 2];
    uint8_t *d = malloc(size);
    /* read_at, not loading_read: this runs in play (a new cluster's sky), never with a loading screen */
    if (!d || !read_at(model_pak, model_index[k * 3 + 1], d, size) || size < 96 || memcmp(d, "DCMD", 4)) { free(d); return; }
    uint16_t h[8];
    uint32_t off[9], vcount, icount;
    float us, vs;
    memcpy(h, d + 4, 16); memcpy(&vcount, d + 20, 4); memcpy(&icount, d + 24, 4);
    memcpy(&us, d + 28, 4); memcpy(&vs, d + 32, 4); memcpy(off, d + 36, 36);
    gsky.v = malloc(vcount * sizeof(*gsky.v));
    gsky.idx = malloc((icount ? icount : 1) * sizeof(*gsky.idx));
    gsky.xv = malloc(vcount * sizeof(*gsky.xv));
    if (!gsky.v || !gsky.idx || !gsky.xv || vcount > 65535) { free(d); gsky_free(); gsky.sky = sky; return; }
    float radius = 0.0f;
    unsigned nv = 0, ni = 0;
    for (unsigned r = 0; r < h[2] && gsky.np < GSKY_MAX_PARTS; r++) {
        const uint8_t *region = d + off[1] + r * 40;
        uint16_t first_perm;
        int16_t g;
        memcpy(&first_perm, region + 32, 2);
        if (first_perm >= h[3]) continue;
        memcpy(&g, d + off[2] + first_perm * 48 + 32, 2);   /* the best geometry */
        if (g < 0 || g >= h[5]) continue;
        uint16_t first_part, part_count;
        memcpy(&first_part, d + off[5] + g * 8, 2);
        memcpy(&part_count, d + off[5] + g * 8 + 2, 2);
        for (unsigned q = 0; q < part_count && first_part + q < h[6] && gsky.np < GSKY_MAX_PARTS; q++) {
            const uint8_t *part = d + off[6] + (first_part + q) * 40;
            int16_t shader;
            uint32_t p[4];
            memcpy(&shader, part, 2);
            memcpy(p, part + 4, 16);   /* first vertex, count, first index, count */
            if (shader < 0 || shader >= h[4] || p[0] + p[1] > vcount || nv + p[1] > vcount || ni + p[3] > icount) continue;
            const uint8_t *sh = d + off[4] + shader * 16;
            uint16_t kind;
            uint32_t base;
            memcpy(&kind, sh + 6, 2); memcpy(&base, sh + 8, 4);
            int entry = base == WPN_NONE ? -1 : find_entry(base, 0);
            gpu_texture *t = texture_for(entry);
            if (!t) continue;
            gsky_part_t *gp = &gsky.part[gsky.np];
            gp->entry = entry;
            gp->blended = kind != 0 && kind != 3;   /* opaque and alpha tested on the opaque list */
            gp->hdr = kind == 2 ? t->add : gp->blended ? t->tr : t->op;
            gp->first = (uint16_t)ni;
            for (uint32_t i = 0; i < p[1]; i++) {
                const uint8_t *src = d + off[7] + (p[0] + i) * 24;
                int16_t uv[2];
                memcpy(gsky.v[nv + i], src, 12);
                memcpy(uv, src + 16, 4);
                gsky.v[nv + i][3] = uv[0] * (us / 32767.0f);
                gsky.v[nv + i][4] = uv[1] * (vs / 32767.0f);
                shz_vec3_t pos = shz_vec3_init(gsky.v[nv + i][0], gsky.v[nv + i][1], gsky.v[nv + i][2]);
                float l = shz_sqrtf(shz_vec3_dot(pos, pos));
                if (l > radius) radius = l;
            }
            const uint16_t *src = (const uint16_t *)(d + off[8]) + p[2];
            for (uint32_t i = 0; i + 2 < p[3]; i += 3)
                if (src[i] < p[1] && src[i + 1] < p[1] && src[i + 2] < p[1])
                    for (int c = 0; c < 3; c++) gsky.idx[ni++] = (uint16_t)(nv + src[i + c]);
            gp->count = (uint16_t)(ni - gp->first);
            nv += p[1];
            gsky.np++;
        }
    }
    free(d);
    if (radius <= 0.0f || !ni) { gsky_free(); gsky.sky = sky; return; }
    float inv = shz_invf(radius);
    for (unsigned i = 0; i < nv; i++)
        for (int c = 0; c < 3; c++) gsky.v[i][c] *= inv;
    gsky.nv = (uint16_t)nv;
    gsky.ni = (uint16_t)ni;
}

static void gsky_draw(int blended) {
    if (!gsky.nv || sky_index != gsky.sky) return;
    for (unsigned i = 0; i < gsky.nv; i++) {   /* camera rotation only: the sky never moves */
        for (int k = 0; k < 3; k++) {
            const float *axis = k == 0 ? right_axis : k == 1 ? up_axis : fwd_axis;
            gsky.xv[i][k] = gsky.v[i][0] * axis[0] + gsky.v[i][1] * axis[1] + gsky.v[i][2] * axis[2];
        }
        gsky.xv[i][3] = gsky.v[i][3];
        gsky.xv[i][4] = gsky.v[i][4];
    }
    for (unsigned p = 0; p < gsky.np; p++) {
        const gsky_part_t *gp = &gsky.part[p];
        if (gp->blended != blended || !gp->count) continue;
        float depth = (float)(p + 1) * 1e-12f;   /* later regions in front, all behind the world */
        pvr_prim((void *)&gp->hdr, sizeof(gp->hdr));
        for (unsigned t = gp->first; t + 2 < (unsigned)gp->first + gp->count; t += 3) {
            const float *a = gsky.xv[gsky.idx[t]], *b = gsky.xv[gsky.idx[t + 1]], *c = gsky.xv[gsky.idx[t + 2]];
            if (a[2] < .001f && b[2] < .001f && c[2] < .001f) continue;   /* behind the eye */
            space_planet_triangle(a, b, c, 0xffffffff, depth);
        }
    }
}

static int sky_mesh_detail(void) {
    if (sky_index < 0 || sky_index > 1 || !sky_mesh_ready[sky_index]) return 0;
    const sky_mesh_t *s = &sky_mesh[sky_index];
    if (space_nebula >= 0 && space_stars >= 0)
        sky_layer(s, 0, s->sphere, &space_stars_header, 16, 10, 0xffd0e4ff, 2e-12f);
    if (space_galaxy >= 0 && s->galaxy)   /* sky\sky_x10\shaders\galaxy: one map, x1 */
        sky_layer(s, s->sphere, s->galaxy, &space_galaxy_header, 1, 1, 0xffc0dfff, 3e-12f);
    return 1;
}

static void render(void) {
    frame_profile_enter(&frame_profile, FP_VISIBILITY, timer_us_gettime64());
    set_camera();
    compute_visibility();
    int sky_cluster = cluster_at(cam);
    sky_index = sky_cluster >= 0 ? clusters[sky_cluster].sky : space_exterior ? 1 : -1;
    if (map_current() != MAP_A10) {   /* behind the sky model: its outdoor fog colour (the sky tag), black indoors */
        if (sky_index != gsky.sky) gsky_load(sky_index);   /* before the scene: it uploads textures */
        const map_data_t *md = map_data();
        if (sky_index >= 0 && (unsigned)sky_index < md->sky_count)
            pvr_set_bg_color(md->skies[sky_index].fog[0], md->skies[sky_index].fog[1], md->skies[sky_index].fog[2]);
        else
            pvr_set_bg_color(0.0f, 0.0f, 0.0f);
    }
    build_chunk_order();
    visible_clusters = 0;
    for (uint32_t c = 0; c < counts[1]; c++)
        visible_clusters += visible[c];
    frame_counters_reset();
    frame_profile_enter(&frame_profile, FP_OTHER, timer_us_gettime64());
    uint64_t t_wait = timer_us_gettime64();
    PROFILE_JOB(FP_WAIT, pvr_wait_ready());
    uint64_t t_submit = timer_us_gettime64();
    prof_wait_us = (uint32_t)(t_submit - t_wait);
    pvr_stats_t gpu_stats;
    uint64_t gpu_ns=0;
    int gpu_valid=pvr_get_stats(&gpu_stats)==0 && gpu_stats.rnd_last_time<1000000000ULL;
    if(gpu_valid) gpu_ns+=gpu_stats.rnd_last_time;
    PROFILE_JOB(FP_PRESENT, pvr_scene_begin());
    scene_first_list(PVR_LIST_OP_POLY);   /* waits for last frame's render, which ran during update() */
    stats_present_ns=last_render_ns();
    draw_space_backdrop();
    draw_list(0);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    draw_space_detail();
    draw_space_planets();
    draw_list(1);
    frame_profile_enter(&frame_profile, FP_HUD, timer_us_gettime64());
    if(pause_active) flash_last_ms=0;   /* the light power does not advance while paused (OpenCE ticks only in play): the first frame back has dt 0 */
    if(!pause_active) {
    PROFILE_JOB(FP_FX, draw_weapon_effects());
    if(campaign_mode && !cinema_mode) {
        if(gameplay.player.damage_flash>0) rect(0,0,640,480,0x30ff1000);
        if(gameplay.player.dead) hud_text(175,210,"YOU DIED - RETRYING",1,32,0xffffaaaa);
        if(controller_missing) hud_text(140,180,"CONNECT CONTROLLER",1,32,0xffffffff);
        for(int i=0;i<GP_MAX_GRENADES;i++) if(gameplay.grenades[i].active) {
            float x,y,z;if(project(gameplay.grenades[i].pos,&x,&y,&z)) rect(x-3,y-3,6,6,0xffffb040);
        }
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].flash>0) {
            float pos[3];memcpy(pos,gameplay.actors[i].pos,12);pos[2]+=.35f;
            float x,y,z;if(project(pos,&x,&y,&z)) rect(x-3,y-3,6,6,0xffff8040);
        }
    }
    if(cinema_mode) {
        rect(0,0,640,44,0xff000000);rect(0,436,640,44,0xff000000);
        const cinematic_frame_t *frame=cinematic_frame();
        hud_text(30,450,frame?frame->title:"",.7f,55,0xffc0d8f0);
        hud_text(500,15,"START SKIP",.6f,12,0xffd0d0d0);
    }
    if (show_stats)
        draw_stats();
    else if(!campaign_mode) {
        unsigned fps = (unsigned)(fps_shown + 0.5f);
        int digits = 1;
        for (unsigned remaining = fps / 10; remaining; remaining /= 10) digits++;
        number(6, 6, fps, digits, 0xc0ffffff);
    }
    } else {
        rect(0,0,640,480,0xb0000810);
        if(pause_draw) pause_draw(pause_menu,!controller_missing,timer_ms_gettime64());
    }
    frame_profile_enter(&frame_profile, FP_OTHER, timer_us_gettime64());
    pvr_list_finish();
    prof_submit_us = (uint32_t)(timer_us_gettime64() - t_submit);
    if (frame_triangles > prof_peak_tris) prof_peak_tris = frame_triangles;
    PROFILE_JOB(FP_PRESENT, pvr_scene_finish());
    if(campaign_mode) sample_resource_peaks();
    {   /* VMU diagnostics: twice a second is plenty, maple writes are slow */
        static uint64_t vmu_next_ms;
        uint64_t now_ms = timer_ms_gettime64();
        if (now_ms >= vmu_next_ms) {
            vmu_next_ms = now_ms + 500;
            unsigned ram, vram;
            sys_usage(&ram, &vram);
            vmu_diag_update(frame_triangles, frame_vertices, ram, vram, cam[0], cam[1], cam[2], yaw);
        }
    }
    uint64_t end=timer_us_gettime64();
    uint64_t elapsed=end-stats_previous_end;
    stats_valid=stats_previous_end && elapsed<1000000 && gpu_valid;
    if(stats_valid) {
        stats_cpu=stats_percent(elapsed>prof_wait_us?elapsed-prof_wait_us:0,elapsed);
        stats_gpu=stats_percent(gpu_ns,elapsed*1000);
    }
    diag_track(stats_previous_end?elapsed:0);
    stats_previous_end=end;
    frame_profile_finish(&frame_profile,end);
    if(frame_profile.hitch_new) {   /* Vita beta.3 style hitch log: which buckets ate a >100 ms frame. Capped so the console cannot become the hitch. */
        static const char *const names[FP_JOBS]={"update","vis","bsp","models","anim","audio","upload","wait","present","hud","other","ai","physics","script","actors","fx","detail"};
        char buf[200];int n=snprintf(buf,sizeof(buf),"Hitch #%u %lums:",frame_profile.hitches,(unsigned long)(frame_profile.hitch_total/1000));
        for(unsigned i=0;i<FP_JOBS&&n>0&&n<(int)sizeof(buf);i++)
            if(frame_profile.hitch_us[i]>=1000) n+=snprintf(buf+n,sizeof(buf)-(size_t)n," %s %lu",names[i],(unsigned long)(frame_profile.hitch_us[i]/1000));
        if(frame_profile.hitches<=40) printf("%s\n",buf);
        frame_profile.hitch_new=0;
    }
    if(frame_profile.valid) {
        prof_worst_ms=(uint32_t)(frame_profile.worst_ms+.5);
        fps_shown=(float)(1000.0/frame_profile.frame_ms);
    }
}

/* OpenCE ui_widget.c: opening/closing a pause widget changes game-time state,
 * not map residency. Only explicit restart/quit returns to the campaign driver. */
static int resident_pause(void) {
    pause_menu->page=PAGE_PAUSE;pause_menu->pause_row=0;
    pause_menu->campaign_active=1;pause_menu->launch_level=0;
    pause_menu->debug_info=show_stats;
    pause_menu->previous=~0u;pause_menu->direction=0;
    pause_active=1;
    hud_game_silence();   /* the HUD loops (low shield, heartbeat) re-trigger from the frame loop; paused, nothing re-triggers them */
    while(!pause_menu->launch_level) {
        int have_input=0;
        unsigned input=controls_dc_menu_input(&have_input);
        controls_dc_service_capture(pause_menu,&input);
        controller_missing=!have_input;
        menu_update(pause_menu,input,timer_ms_gettime64());
        /* The resident regular menu's campaign entry returns to the pause page. */
        if(pause_menu->page==PAGE_CAMPAIGN) pause_menu->page=PAGE_PAUSE;
        level_set_god_mode(pause_menu->god_mode);
        show_stats=pause_menu->debug_info;
        if(campaign_mode) PROFILE_JOB(FP_AUDIO, dialogue_poll());
        render();
    }
    int action=pause_menu->launch_level;pause_menu->launch_level=0;
    pvr_wait_ready();
    /* The video mode (resolution) changes the PVR set-up, so it applies when the next level or cutscene starts; the other video
     * options apply on every resume without a stall. */
    video_apply_options(&pause_menu->video);
    if(pause_menu->dirty) {
        settings_save(pause_menu);pause_menu->dirty=0;
    }
    dialogue_set_volumes(255,pause_menu->music_enabled?pause_menu->music_volume*255/10:0);
    pause_active=0;stats_previous_end=0;stats_valid=0;
    return action;
}

static void save_checkpoint(void) {
    if(gameplay.player.dead || campaign.pending_valid) return;
    campaign_save(&campaign,&checkpoint.script);
    checkpoint.combat=gameplay;checkpoint.doors=devices;checkpoint.weapon=weapon;
    memcpy(checkpoint.eye,cam,12);checkpoint.yaw=yaw;checkpoint.pitch=pitch;checkpoint.armed=campaign_armed;
    checkpoint_valid=1;
    checkpoint.music=campaign_music;checkpoint.music_volume=campaign_music_volume;
    checkpoint.head=player_head;checkpoint.fall=player_fall;checkpoint.grounded=player_grounded;
    checkpoint.hud_hide=hud_hide;checkpoint.hud_blink=hud_blink;checkpoint.tutorial_hud_started=tutorial_hud_started;
}

static int restore_checkpoint(void) {
    if(!checkpoint_valid || campaign_restore(&campaign,&checkpoint.script)<0) return -1;
    gameplay=checkpoint.combat;devices=checkpoint.doors;weapon=checkpoint.weapon;
    memcpy(cam,checkpoint.eye,12);yaw=checkpoint.yaw;pitch=checkpoint.pitch;campaign_armed=checkpoint.armed;
    death_timer=0;melee_timer=0;
    dialogue_stop();dialogue_music_stop();
    voice_read=voice_write=0;voice_started=0;
    campaign_music=checkpoint.music;campaign_music_volume=checkpoint.music_volume;
    player_head=checkpoint.head;player_fall=checkpoint.fall;player_grounded=checkpoint.grounded;
    hud_hide=checkpoint.hud_hide;hud_blink=checkpoint.hud_blink;tutorial_hud_started=checkpoint.tutorial_hud_started;
    return 0;
}

static float world_trace(void *user,const float a[3],const float b[3],float radius) {
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,timer_us_gettime64());
    (void)user;coll_trace_t t;coll_trace(a,b,radius,&t);
    float n[3];float f=devices_trace(&devices,a,b,radius,n);
    frame_profile_enter(&frame_profile,job,timer_us_gettime64());
    return f<t.fraction?f:t.fraction;
}

/* Static BSP handles stairs; moving door panels then clip that motion. */
static int move_body(float pos[3],const float delta[3],float head) {
    float origin[3];memcpy(origin,pos,12);
    int blocked=coll_slide_height(pos,delta,head);
    if(!campaign_mode) return blocked;
    float n[3],head_a[3]={origin[0],origin[1],origin[2]+head};
    float head_b[3]={pos[0],pos[1],pos[2]+head};
    float frac=devices_trace(&devices,head_a,head_b,COLL_RADIUS,n);
    float feet_n[3],feet_frac=devices_trace(&devices,origin,pos,COLL_RADIUS,feet_n);
    if(feet_frac<frac) { frac=feet_frac;memcpy(n,feet_n,12); }
    if(frac<1) {
        shz_vec3_t start=shz_vec3_init(origin[0],origin[1],origin[2]);
        shz_vec3_t finish=shz_vec3_init(pos[0],pos[1],pos[2]);
        shz_vec3_t motion=shz_vec3_sub(finish,start);
        shz_vec3_t remainder=shz_vec3_scale(motion,1-frac);
        shz_vec3_t contact=shz_vec3_lerp(start,finish,frac);
        shz_vec3_t normal=shz_vec3_init(n[0],n[1],n[2]);
        remainder=shz_vec3_sub(remainder,shz_vec3_scale(normal,shz_vec3_dot(remainder,normal)));
        pos[0]=contact.x;pos[1]=contact.y;pos[2]=contact.z;
        float remain[3]={remainder.x,remainder.y,remainder.z};
        float candidate[3];memcpy(candidate,pos,12);coll_slide_height(candidate,remain,head);
        float f=devices_trace(&devices,pos,candidate,COLL_RADIUS,n);
        for(int k=0;k<3;k++) pos[k]+=(candidate[k]-pos[k])*f;
        blocked=1;
    }
    return blocked;
}

static int actor_move(void *user,float pos[3],const float delta[3]) {
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,timer_us_gettime64());
    (void)user;pos[2]+=COLL_RADIUS;
    int blocked=move_body(pos,delta,COLL_HEAD);
    coll_ground(pos,.4f);pos[2]-=COLL_RADIUS;
    frame_profile_enter(&frame_profile,job,timer_us_gettime64());
    return blocked;
}

static void combat_event(void *user,unsigned kind,uint32_t id,const float pos[3],const float target[3]) {
    (void)user;
    if(kind==GP_EVENT_ACTOR_DEAD) {
        campaign_set_dead(&campaign,id);
        /* Ammo drops use the same persistent ID after reload/revisit. */
        gameplay_spawn_pickup(&gameplay,0x10000u+id,0,GP_PICKUP_AMMO,24,pos);
    }
    if(kind==GP_EVENT_ACTOR_SHOT) {   /* the shooter's own weapon: its trigger's firing effect sound (weapons.c:2591) */
        uint32_t sound=weapon_trigger(WPN_PISTOL,0) ? weapon_trigger(WPN_PISTOL,0)->effects[0].fire_sound : WPN_NONE;
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id==id) {
            const wpn_trigger_def_t *t=gameplay.actors[i].weapon<WPN_TYPES ? weapon_trigger(gameplay.actors[i].weapon,0) : NULL;
            if(t && t->effects[0].fire_sound!=WPN_NONE) sound=t->effects[0].fire_sound;
            break;
        }
        sfx_play(sound,100,128);
    }
    if(kind==GP_EVENT_EXPLOSION) fx_explosion(&fx_pool,pos,2.5f);   /* gameplay.c explosion radius */
    if(kind==GP_EVENT_PLAYER_HURT) rumble_player_damage(id,target[0]);
}
static const gameplay_world_t combat_world={world_trace,actor_move,combat_event,NULL};

static void populate_actors(void) {
    chunk_key_t candidates[CAMPAIGN_MAX_SPAWNS];unsigned count=0;
    for(uint32_t i=0;i<campaign.spawn_count;i++) {
        const campaign_spawn_t *s=&campaign.spawns[i];
        if(s->bsp!=(unsigned)loading_bsp || !campaign_spawn_alive(&campaign,s->id)) continue;
        const float *pos=s->pos;
        for(unsigned k=0;k<gameplay.persistent_count;k++) if(gameplay.persistent[k].id==s->id) { pos=gameplay.persistent[k].pos;break; }
        for(int k=0;k<GP_MAX_ACTORS;k++) if(gameplay.actors[k].occupied && gameplay.actors[k].id==s->id) { pos=gameplay.actors[k].pos;break; }
        float dx=pos[0]-cam[0],dy=pos[1]-cam[1],dz=pos[2]-cam[2];
        candidates[count++]=(chunk_key_t){dx*dx+dy*dy+dz*dz,(uint16_t)i};
    }
    qsort(candidates,count,sizeof(candidates[0]),chunk_key_cmp);
    if(count>GP_MAX_ACTORS) count=GP_MAX_ACTORS;
    for(int k=0;k<GP_MAX_ACTORS;k++) if(gameplay.actors[k].occupied) {
        int keep=0;for(unsigned j=0;j<count;j++) if(gameplay.actors[k].id==campaign.spawns[candidates[j].i].id) keep=1;
        if(!keep && (gameplay.actors[k].state!=GP_DEAD || gameplay.actors[k].death_age>1)) gameplay_suspend_actor(&gameplay,k);
    }
    for(unsigned j=0;j<count;j++) {
        const campaign_spawn_t *s=&campaign.spawns[candidates[j].i];
        int slot=gameplay_spawn(&gameplay,s->id,(uint16_t)s->encounter,s->model_tag,(uint8_t)s->kind,(uint8_t)s->faction,s->pos,s->yaw);
        if(slot>=0 && gameplay.actors[slot].variant_tag==GP_INVALID_ID) {
            gameplay_actor_t *a=&gameplay.actors[slot];
            gameplay_set_waypoints(&gameplay,slot,s->waypoints,s->waypoint_count);
            a->variant_tag=s->variant_tag;
            /* actors.c:2440 actor_customize_unit: the variant's weapon and grenades. The grenade count is OpenCE's random range,
             * drawn from the spawn id so a revisit gives the same actor the same count. */
            const wpn_variant_t *v=weapon_variant(s->variant_tag);
            if(v) {
                int k=weapon_kind_for_tag(v->weapon_tag);
                a->weapon=v->weapon_tag==WPN_NONE ? GP_NO_WEAPON : k>=0 ? (uint8_t)k : GP_WEAPON_UNKNOWN;
                a->grenade_type=v->grenade_type<GP_GRENADE_TYPES ? (uint8_t)v->grenade_type : GP_NO_WEAPON;
                unsigned span=v->grenade_max>=v->grenade_min ? v->grenade_max-v->grenade_min+1u : 1u;
                a->grenades=a->grenade_type==GP_NO_WEAPON ? 0 : (uint8_t)(v->grenade_min+(s->id*2654435761u>>16)%span);
            }
        }
    }
}

static void sync_actor_models(void) {
    if(!models || !placements || !placement_order) { loading_error=1;return; }
    placement_count=static_placement_count;
    for(int i=0;i<GP_MAX_ACTORS;i++) {
        const gameplay_actor_t *a=&gameplay.actors[i];
        if(!a->occupied || (a->state==GP_DEAD && a->death_age>1)) continue;
        unsigned model=model_count;
        for(unsigned j=0;j<model_count;j++) if(models[j].tag==a->model_tag) { model=j;break; }
        if(model==model_count) { loading_error=1;continue; }
        if(placement_count>=placement_capacity) { loading_error=1;return; }
        placement_t *p=&placements[placement_count++];
        memset(p,0,sizeof(*p));p->model=(uint16_t)model;p->actor=(int16_t)i;p->device=-1;p->scale=1;
        memcpy(p->pos,a->pos,12);rotation(a->yaw,0,a->state==GP_DEAD?1.5707963f:0,p->r);
        /* OpenCE biped_update_animation chooses move-front when throttle is
         * forward; unit_animation_set_state resolves that slot in the same
         * seat/weapon family. DCN2 retains clip names, not the slot hierarchy. */
        const model_t *mm=&models[model];
        int stance=a->weapon<WPN_TYPES ? (int)a->weapon : a->weapon==GP_NO_WEAPON ? WPN_TYPES : -1;   /* the weapon class */
        int idle=stance>=0 && mm->stance_idle[stance]>=0 ? mm->stance_idle[stance] : mm->idle;
        int move=stance>=0 && mm->stance_move[stance]>=0 ? mm->stance_move[stance] : mm->move;
        p->anim.anim=a->state==GP_MOVE && move>=0 ? move : idle;
        if(p->anim.anim>=0) {
            p->anim.looping=1;
            int frames=anim_frame_count(&models[model].graph->set,p->anim.anim);
            p->anim.t=frames>0?(float)(gameplay.tick%(unsigned)frames):0;
        }
        placement_visibility(p);
    }
}

static void populate_pickups(void) {
    float feet[3]={cam[0],cam[1],cam[2]-coll_eye_offset(player_head)-COLL_RADIUS};
    gameplay_update_pickup_residency(&gameplay,feet,4.0f);
    for(unsigned i=0;i<static_placement_count;i++) {
        placement_t *p=&placements[i];
        if(p->kind!=3 && p->kind!=4) continue;
        /* weapons.bin items: the scenario weapon / equipment palette by model tag. Over shield and other powerups are not in
         * the port yet (the old name match never recognised the over shield either). */
        const wpn_item_t *item=weapon_item(models[p->model].tag);
        if(!item) continue;
        unsigned kind,amount=item->amount;
        if(item->kind==WPN_ITEM_HEALTH) kind=GP_PICKUP_HEALTH;
        else if(item->kind==WPN_ITEM_GRENADE && item->grenade_type<GP_GRENADE_TYPES) kind=GP_PICKUP_GRENADE+item->grenade_type;
        else if(item->kind==WPN_ITEM_WEAPON && item->weapon_kind<WPN_TYPES) kind=GP_PICKUP_WEAPON+item->weapon_kind;
        else if(item->kind==WPN_ITEM_AMMO && item->weapon_kind<WPN_TYPES) kind=GP_PICKUP_AMMO+item->weapon_kind;
        else continue;
        uint32_t id=2166136261u;const uint8_t *bytes=(const uint8_t *)p->pos;
        for(unsigned k=0;k<12;k++) id=(id^bytes[k])*16777619u;
        id^=models[p->model].tag;
        for(unsigned k=0;k<gameplay.pickup_save_count;k++) if(gameplay.pickup_save[k].id==id && !gameplay.pickup_save[k].remaining) p->hidden=1;
        float dx=p->pos[0]-cam[0],dy=p->pos[1]-cam[1];
        if(p->hidden || dx*dx+dy*dy>9) continue;
        int slot=gameplay_spawn_pickup(&gameplay,id,models[p->model].tag,kind,amount,p->pos);
        if(slot==GP_SPAWN_DEAD) p->hidden=1;
    }
}

static void campaign_voice_poll(void) {
    PROFILE_JOB(FP_AUDIO, dialogue_poll());
    if(voice_read==voice_write) return;
    if(voice_started && !dialogue_busy()) { voice_read++;voice_started=0; }
    if(voice_read!=voice_write && !voice_started && !dialogue_busy()) {
        unsigned slot=voice_read%32;
        if(!dialogue_duration_ms(voice_queue[slot].tag)) {
            sfx_play(voice_queue[slot].tag,voice_queue[slot].volume,128);voice_read++;
        } else if(dialogue_play(voice_queue[slot].tag,voice_queue[slot].volume)<0) voice_read++;
        else voice_started=1;
    }
}

/* Return to the outer owner for asset transitions. Keep pending event unacked
 * until its new assets/scene have completed successfully. */
static int campaign_events(float dt) {
    for(int budget=0;budget<24;budget++) {
        const campaign_event_t *event=campaign_event(&campaign);
        if(!event) return 0;
        campaign_event_t e=*event;
        if(e.type==CAMP_MOVIE) return 3;
        if(e.type==CAMP_BSP) return 2;
        if(e.type==CAMP_WIN) { campaign_ack(&campaign,e.id);return 4; }
        if(e.type==CAMP_TELEPORT) {
            if(e.arg>=campaign.point_count) return -1;
            const campaign_point_t *p=&campaign.points[e.arg];
            if(p->bsp!=CAMPAIGN_NONE && p->bsp!=(unsigned)loading_bsp) return 2;
            memcpy(cam,p->pos,12);cam[2]+=COLL_RADIUS+coll_eye_offset(player_head);yaw=p->yaw;pitch=p->pitch;
            player_fall=0;player_grounded=0;
        } else if(e.type==CAMP_DOOR) {
            if(e.aux==CAMP_DOOR_POWER) devices_set_power(&devices,e.arg,e.value);
            else if(e.aux==CAMP_DOOR_AUTOMATIC) devices_set_automatic(&devices,e.arg,e.value!=0);
            else if(e.aux==CAMP_DOOR_POSITION_IMMEDIATE) devices_set_actual_position(&devices,e.arg,e.value);
            else if(e.aux==CAMP_DOOR_GROUP) devices_group_set(&devices,e.arg,e.value);
            else if(e.aux==CAMP_DOOR_GROUP_IMMEDIATE) devices_group_set_immediate(&devices,e.arg,e.value);
            else devices_set_desired_position(&devices,e.arg,e.value);
        } else if(e.type==CAMP_EQUIPMENT) {
            campaign_armed=1;
            weapon_give(&weapon,WPN_PISTOL,60);
            gameplay.player.grenades=2;
        } else if(e.type==CAMP_RUMBLE_SET) {
            if(e.arg>=campaign.global_count || e.aux>=campaign.global_count) return -1;
            rumble_scripted_values(campaign.state.globals[e.arg],campaign.state.globals[e.aux]);
        } else if(e.type==CAMP_RUMBLE_START) {
            if(e.arg>=campaign.global_count || e.aux>=campaign.global_count) return -1;
            rumble_scripted_start(campaign.state.globals[e.arg],campaign.state.globals[e.aux]);
        } else if(e.type==CAMP_RUMBLE_STOP) {
            if(e.arg>=campaign.global_count) return -1;
            rumble_scripted_stop(campaign.state.globals[e.arg]);
        } else if(e.type==CAMP_TUTORIAL && campaign.state.difficulty==1) {
            int prev_stage=tutorial_stage;
            tutorial_time+=dt;
            /* tutorial_setup (a10 script 60) switches the crosshair, health, shield and motion tracker off; the tutorial scripts
             * switch them back on, in this order: tutorial_hud_health (hud_show_health + blink), the exit from the cryo tube
             * (hud_show_crosshair), tutorial_hud_shield (hud_show_shield + blink, shield to 0), tutorial_motiontracker later.
             * The port has no marines running the real steps (ai_command_list is omitted), so the stages below stand in for them,
             * in the script's own order of reveals. Each stage times out so a blocked door or slow shield regen can never freeze
             * the campaign. */
            if(!tutorial_hud_started) {
                tutorial_hud_started=1;hud_hide|=HUD_PIECE_CROSSHAIR|HUD_PIECE_HEALTH|HUD_PIECE_SHIELD|HUD_PIECE_MOTION;hud_blink=0;
            }
            if(tutorial_stage==0 && (pitch>.3f || tutorial_time>15.f)) tutorial_stage=1;
            else if(tutorial_stage==1 && (pitch<-.3f || tutorial_time>15.f)) { tutorial_stage=2;hud_hide&=~HUD_PIECE_HEALTH;hud_blink|=HUD_PIECE_HEALTH; }
            else if(tutorial_stage==2 && tutorial_time>TUTORIAL_HEALTH_TIME) {
                tutorial_stage=3;hud_blink&=~HUD_PIECE_HEALTH;
                hud_hide&=~HUD_PIECE_SHIELD;hud_blink|=HUD_PIECE_SHIELD;gameplay.player.shield=0;gameplay.player.hurt_delay=0;
            }
            else if(tutorial_stage==3 && (gameplay.player.shield>=90 || tutorial_time>10.f)) { tutorial_stage=4;hud_blink&=~HUD_PIECE_SHIELD;memcpy(tutorial_origin,cam,12); }
            else if(tutorial_stage==4) {
                float dx=cam[0]-tutorial_origin[0],dy=cam[1]-tutorial_origin[1];
                if(dx*dx+dy*dy>.25f || tutorial_time>10.f) { tutorial_stage=5;hud_hide&=~HUD_PIECE_CROSSHAIR; }
            }
            if(tutorial_stage!=prev_stage) tutorial_time=0;
            if(tutorial_stage<5) return 0;
        } else if(e.type==CAMP_DIALOGUE) {
            /* OpenCE game_sound.c:scripted_sound_new stops an earlier impulse
             * of this sound definition before restarting it. Conversation
             * lines (aux 0) remain ordered; the port serializes one voice. */
            if(e.aux==1 && dialogue_duration_ms(e.arg)) {
                if(voice_started && voice_read!=voice_write && voice_queue[voice_read%32].tag==e.arg) {
                    dialogue_stop();voice_read++;voice_started=0;
                }
                unsigned write=voice_read;
                for(unsigned read=voice_read;read<voice_write;read++) {
                    if(voice_queue[read%32].tag==e.arg) continue;
                    voice_queue[write%32]=voice_queue[read%32];
                    write++;
                }
                voice_write=write;
            }
            if(voice_write-voice_read>=32) return 0;
            voice_queue[voice_write%32].tag=e.arg;voice_queue[voice_write%32].volume=(int)(e.value*255);voice_write++;
        } else if(e.type==CAMP_MUSIC) {
            if(e.aux) { dialogue_music_stop();campaign_music=CAMPAIGN_NONE; }
            else {
                campaign_music=e.arg;campaign_music_volume=(int)(e.value*255);
                dialogue_music_start(campaign_music,campaign_music_volume);
            }
        }
        if(e.type==CAMP_SPAWN) {
            /* ai_place creates a fresh actor after erase/death. A live actor
             * in a repeated place keeps its current combat state. */
            for(uint32_t id=0;id<campaign.spawn_count;id++)
                if(campaign_spawn_matches(&campaign.spawns[id],e.arg) && !campaign_spawn_alive(&campaign,id))
                    gameplay_forget_actor(&gameplay,id);
        }
        if(campaign_ack(&campaign,e.id)<0) return -1;
        if(e.type==CAMP_ERASE) {
            for(uint32_t id=0;id<campaign.spawn_count;id++)
                if(campaign_spawn_matches(&campaign.spawns[id],e.arg)) gameplay_forget_actor(&gameplay,id);
        }
        if(e.type==CAMP_KILL) {
            for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id<campaign.spawn_count &&
                campaign_spawn_matches(&campaign.spawns[gameplay.actors[i].id],e.arg)) {
                gameplay_damage_actor(&gameplay,i,10000,NULL);
            }
        }
        if(e.type==CAMP_CHECKPOINT) { save_checkpoint();hud_game_clear();hud_game_item(45,0,(int)(timer_ms_gettime64()*30/1000)); }
        /* Evaluate following zero-time work next frame; no event manufactured. */
        campaign_update(&campaign,0,cam);
        (void)dt;
    }
    return 0;
}

static float deadzone(int v) {
    float f = v / 128.0f;
    return fabsf(f) < 0.15f ? 0 : f;
}

int level_view(const char *name, const controls_t *controls, const video_t *video, int resume) {
    static float saved_cam[3], saved_yaw, saved_pitch;
    int paused = 0;
    float fall_speed=campaign_mode?player_fall:0;
    int grounded=campaign_mode?player_grounded:0;
    static controls_t default_controls;
    static int default_controls_ready;
    if(!default_controls_ready) {   /* the debug viewer without a menu: the classic scheme at default speed */
        default_controls.scheme=SCHEME_CLASSIC;default_controls.look_sens=5;
        for(int k=0;k<CONTROLS_SCHEMES;k++) controls_scheme_defaults(&default_controls.maps[k],k);
        default_controls_ready=1;
    }
    const controls_t *ctl = controls ? controls : &default_controls;
    controls_state_t cstate;
    controls_state_reset(&cstate);
    int previous_start=1;
    float look_scale = 0.4f + 0.12f * ctl->look_sens, pitch_sign = ctl->invert_y ? -1.0f : 1.0f;
    level_pvr_start(video);
    stats_previous_end=0;stats_valid=0;
    {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&flat_header, &c);
    }
    video_setup(video);   /* before load_assets: the render target takes its VRAM first, textures page into the rest */
    hud_init();
    zoom_level=-1;aim_has=0;aim_tracker_reset(&aim_track);aim_yaw_accel=aim_pitch_held=aim_yaw_held=aim_autolevel_held=0;aim_mouse_last=0;hud_game_reset();flashlight_reset(&flash);flash_last_ms=0;last_hit_serial=gameplay.player.hit_serial;
    if (load_assets(name) < 0) {
        unload_assets();
        hud_shutdown();
        menu_pvr_start();
        return -1;
    }
    vmu_icon_show();
    loading_show("Loading HUD","tags.pak");
    hud_game_ready();aim_tags_load();   /* the HUD and aim tags read here, not on the first frame */
    rumble_init();
    if(campaign_mode) {
        const campaign_event_t *event=campaign_event(&campaign);
        if(event && event->type==CAMP_BSP) campaign_ack(&campaign,event->id);
        if(!coll_loaded()) { paused=-1;goto cleanup; }
        loading_error=0;
        PROFILE_JOB(FP_ACTORS, populate_actors());PROFILE_JOB(FP_ACTORS, populate_pickups());PROFILE_JOB(FP_ACTORS, sync_actor_models());
        if(loading_error) { paused=-1;goto cleanup; }
    } else if (resume) {
        memcpy(cam, saved_cam, sizeof(cam)); yaw = saved_yaw; pitch = saved_pitch;
    } else {
        cam[0] = start_pos[0]; cam[1] = start_pos[1]; cam[2] = start_pos[2];
        yaw = start_pos[3]; pitch = 0;
    }
    loading_show("Loading sound index","sfx_index.bin");
    if (sfx_init() == 0) {  /* missing sfx files just mean silence */
        loading_show("Selecting level sounds",name);
        sfx_enter_area(name);
        /* These are the effects gameplay can emit. Load their short clips before
         * the first frame so firing/reloading never seeks the CD mid-combat. */
        for (unsigned k=0;k<WPN_TYPES;k++) {   /* every weapon's firing / empty / reload sounds (actors fire the plasma ones) */
            const wpn_def_t *d=weapon_def(k);
            for (unsigned t=0;t<d->trigger_count;t++) for (unsigned e=0;e<2;e++) {
                const wpn_effect_t *x=&weapon_trigger(k,t)->effects[e];
                if (x->fire_sound!=WPN_NONE) preload_sound(x->fire_sound);
                if (x->empty_sound!=WPN_NONE) preload_sound(x->empty_sound);
            }
            for (unsigned s=WFP_RELOAD_EMPTY;s<=WFP_RELOAD_FULL;s++) if (d->fp_sound[s]!=WPN_NONE) preload_sound(d->fp_sound[s]);
        }
        if (campaign_mode)   /* shield hit / charge / low / depleted and the low-health heartbeat (hud_game.c) */
            for (unsigned i=0;i<5;i++) preload_sound(hud_game_sound_tags[i]);
        if (campaign_mode) {
            for (uint32_t i=0;i<campaign.instruction_count;i++) {
                const campaign_instruction_t *in=&campaign.instructions[i];
                if (in->op==CAMP_OP_EVENT && in->a==CAMP_DIALOGUE && !dialogue_duration_ms(in->b))
                    preload_sound(in->b);
            }
        }
    }
    uint64_t last = timer_ms_gettime64();
    unsigned previous = ~0u;
    int code_progress = 0;
    walk_mode = 1;
    uint32_t debug_rng = 7;
    if(!campaign_mode && !resume) weapon_init(&weapon);
    viewmodel_init();
    fx_init(&fx_pool);
    fx_set_cap(&fx_pool, particle_cap);   /* fx_init restores the whole pool */
    float fps_acc = 0;
    int fps_frames = 0;
    for (;;) {
        static cont_state_t blank_pad;
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? maple_dev_status(dev) : NULL;
        uint64_t now = timer_ms_gettime64();
        float dt = (now - last) * 0.001f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        fps_acc += dt; fps_frames++;
        if (fps_acc >= 0.5f) { fps_acc = 0; fps_frames = 0; }
        controls_input_t cin;
        hud_controls=&ctl->maps[ctl->scheme];
        controls_dc_poll(&cin, dt);
        controller_missing=!(cin.have_pad || cin.have_keyboard);   /* the keyboard plays too: it is a pause and move device */
        controls_out_t co;
        controls_eval(&ctl->maps[ctl->scheme],ctl->scheme==SCHEME_KEY_MOUSE?controls_key_mouse_pad_map():NULL,&cin,&cstate,dt,&co);
        if(!st) st=&blank_pad;   /* the fly mode and debug codes read the pad's raw buttons; no pad reads as nothing pressed */
        if(walk_mode && !cinema_mode) {   /* weapon_get_field_of_view: the field of view divided by the zoom magnification */
            const aim_weapon_t *aw=zoom_level>=0 && aim_tags_load()==0?aim_tags_weapon(weapon.kind):NULL;
            float half=aw?aim_field_of_view(aw,BASE_HALF_FOV*2.0f,zoom_level)*.5f:BASE_HALF_FOV;
            shz_sincos_t sc=shz_sincosf(half);focal=320.0f*sc.cos*shz_invf(sc.sin);
        }
        if(campaign_mode && controller_missing) { PROFILE_JOB(FP_AUDIO, dialogue_poll());render();continue; }
        if (!controller_missing) {
            unsigned pressed = st->buttons & ~previous;
            if (pressed && !campaign_mode) {   /* viewer-only fly code; campaign progression uses normal movement */
                static const unsigned code[] = { CONT_DPAD_UP, CONT_DPAD_UP, CONT_DPAD_DOWN, CONT_DPAD_DOWN, CONT_DPAD_LEFT,
                                                 CONT_DPAD_RIGHT, CONT_DPAD_LEFT, CONT_DPAD_RIGHT, CONT_B, CONT_A, CONT_START };
                const int code_len = (int)(sizeof(code) / sizeof(code[0]));
                int hit = 0;
                if (walk_mode) {
                    if (pressed == code[code_progress]) { code_progress++; hit = 1; }
                    else code_progress = pressed == code[0] ? 1 : 0;
                }
                if (hit && code_progress == code_len) {
                    code_progress = 0;
                    walk_mode = 0;
                } else if ((pressed & CONT_START) && !walk_mode) {
                    walk_mode = 1;   /* START in fly mode drops back to the normal game */
                }
            }
            int start_edge = cin.start && !previous_start;
            previous_start = cin.start;
            if (start_edge && walk_mode && code_progress != 10) {
                if(pause_menu && pause_draw) {
                    int action=resident_pause();
                    if(action==3) { paused=5;break; }
                    if(action==4) { paused=6;break; }
                    look_scale=0.4f+0.12f*ctl->look_sens;
                    pitch_sign=ctl->invert_y?-1.0f:1.0f;
                    last=timer_ms_gettime64();previous=~0u;previous_start=1;
                    controls_state_reset(&cstate);aim_pitch_held=aim_yaw_held=0;
                    fps_acc=0;fps_frames=0;
                    continue;
                }
                paused=1;break; /* Standalone viewer without frontend binding. */
            }
            if(campaign_mode && gameplay.player.dead) { zoom_level=-1;aim_has=0;previous=st->buttons;goto after_input; }
            if(campaign_mode) {
                /* the swap tap and the crouch hold may share one button (controls.c): a tap swaps, a hold crouches */
                if(((co.pressed>>ACT_SWITCH_WEAPON)&1) && campaign_armed && weapon_switch(&weapon)) { viewmodel_init();zoom_level=-1; }
                /* OpenCE bipeds.c ~3925: crouch moves toward its target by runtime_crouch_transition_velocity, the pill height and
                 * camera height following it (a10 cyborg: 0.2 s). Standing is held back while the head sphere would hit a ceiling. */
                float target=((co.held>>ACT_CROUCH)&1)?COLL_CROUCH_HEAD:COLL_HEAD,step=(COLL_HEAD-COLL_CROUCH_HEAD)*dt*(1.0f/COLL_CROUCH_TIME);
                float desired=player_head<target?fminf(player_head+step,target):fmaxf(player_head-step,target);
                float eye=coll_eye_offset(player_head),feet_z=cam[2]-eye;
                if(desired>player_head) {
                    float from[3]={cam[0],cam[1],feet_z+player_head},end[3]={cam[0],cam[1],feet_z+desired};
                    if(world_trace(NULL,from,end,COLL_RADIUS)<1) desired=player_head;
                }
                player_head=desired;cam[2]=feet_z+coll_eye_offset(player_head);
                gameplay.player.crouched=player_head<COLL_HEAD;
            }
            if(campaign_mode && campaign_armed) {
                /* Melee, grenade and zoom are actions of the control scheme (controls.c): by default a melee tap, the melee button
                 * with L for a grenade, and L alone for the OpenCE zoom control (_button_scope_zoom). */
                if(((co.pressed>>ACT_MELEE)&1) && melee_timer<=0) {
                    set_camera();gameplay_hitscan(&gameplay,cam,fwd_axis,.8f,60,&combat_world);melee_timer=.7f;
                }
                if((co.pressed>>ACT_GRENADE)&1) { set_camera();gameplay_throw_grenade(&gameplay,cam,fwd_axis); }
                if((co.pressed>>ACT_ZOOM)&1) {
                    const aim_weapon_t *aw=aim_tags_load()==0?aim_tags_weapon(weapon.kind):NULL;
                    if(aw && aw->zoom_levels>0) zoom_level=aim_zoom_rotate(aw,zoom_level,weapon.reload_t>0);
                }
                hud_throw=(co.held>>ACT_GRENADE)&1;
            }
            if ((st->buttons & CONT_X) && !(previous & CONT_X) && !walk_mode)
                use_lighting ^= 1;
            int debug = !walk_mode && st->rtrig > 64;
            if (debug) {   /* fly mode, right trigger + D-pad: up/down brightness, left toggles the stats box, A plays a random effect */
                if ((st->buttons & CONT_A) && !(previous & CONT_A) && sfx_entry_count()) {
                    debug_rng = debug_rng * 1664525u + 1013904223u;
                    sfx_play_entry((debug_rng >> 8) % sfx_entry_count(), 200, 128);
                }
                if (st->buttons & CONT_DPAD_UP) brightness += 0.6f * dt;
                if (st->buttons & CONT_DPAD_DOWN) brightness -= 0.6f * dt;
                if (brightness < 0.3f) brightness = 0.3f;
                if (brightness > 3.0f) brightness = 3.0f;
                if ((st->buttons & CONT_DPAD_LEFT) && !(previous & CONT_DPAD_LEFT)) show_stats = (show_stats + 1) % 3;
            }
            /* world units / s: 1 wu is ~3 m. Walking is the Chief's run, about 1.6 wu/s (4.9 m/s). */
            float speed = (walk_mode ? 1.6f : st->ltrig > 64 ? 12.0f : 3.0f) * dt;
            if(campaign_mode && gameplay.player.crouched) speed*=.55f;
            float move_f = co.value[ACT_FORWARD] - co.value[ACT_BACK], move_s = co.value[ACT_STRAFE_RIGHT] - co.value[ACT_STRAFE_LEFT];
            if (walk_mode && aim_tags_load() == 0) {
                /* OpenCE player_control.c:1131-1361: the look input goes through the matg look function (fine near the centre, up to
                 * 120/60 degrees a second, yaw accelerating while it is pegged), is slowed by the zoom, bent by the target's
                 * magnetism and eased back to level by the autocenter. A look bound to a button or key (the D-pad, W A S D) gives
                 * a full-scale input that ramps up while held (aim_pitch_input); a look bound to a stick gives the stick's own
                 * value. The mouse is direct: radians per pixel, no curve and no magnetism, as OpenCE's. */
                const aim_control_t *ac = aim_tags_control();
                const aim_weapon_t *aw = aim_tags_weapon(weapon.kind);
                float yin = co.value[ACT_LOOK_RIGHT] - co.value[ACT_LOOK_LEFT], pin = co.value[ACT_LOOK_UP] - co.value[ACT_LOOK_DOWN];
                if (yin != 0 && ((co.digital >> ACT_LOOK_LEFT) & 1u || (co.digital >> ACT_LOOK_RIGHT) & 1u)) { aim_yaw_held += dt; yin = (yin > 0 ? 1.0f : -1.0f) * aim_pitch_input(aim_yaw_held); }
                else aim_yaw_held = 0.0f;
                if (pin != 0 && ((co.digital >> ACT_LOOK_UP) & 1u || (co.digital >> ACT_LOOK_DOWN) & 1u)) { aim_pitch_held += dt; pin = (pin > 0 ? 1.0f : -1.0f) * aim_pitch_input(aim_pitch_held); }
                else aim_pitch_held = 0.0f;
                pin *= pitch_sign;
                pin = pin > 1.0f ? 1.0f : pin < -1.0f ? -1.0f : pin;
                float zoom_k = zoom_level >= 0 && aw ? 1.0f / aim_zoom_magnification(aw, zoom_level) : 1.0f;
                float look[2] = { aim_look_rate(ac, 0, -yin, &aim_yaw_accel, dt) * look_scale * zoom_k, aim_look_rate(ac, 1, pin, NULL, dt) * look_scale * zoom_k };
                float mouse[2] = { -co.mouse_look[0] * MOUSE_RADIANS_PER_PIXEL * look_scale * zoom_k,
                                   -co.mouse_look[1] * MOUSE_RADIANS_PER_PIXEL * look_scale * zoom_k * pitch_sign };
                /* halo_linux_mouse_aiming (xinput_sdl.c:238-257) is sticky: true once the mouse moved after the look stick last was
                 * deflected (STICK_AIMING_DEFLECTION 8000/32767 = 0.25), and it stays true while the mouse is still. Keys and the D-pad
                 * are not the stick. OpenCE's input.mouse_aim_assist (default off) has no counterpart here. */
                int stick_look = 0;
                for (int a = ACT_LOOK_UP; a <= ACT_LOOK_RIGHT; a++)
                    if (!((co.digital >> a) & 1u) && co.value[a] >= 0.25f) stick_look = 1;
                if (stick_look) aim_mouse_last = 0;
                else if (co.mouse_look[0] != 0 || co.mouse_look[1] != 0) aim_mouse_last = 1;
                aim_has = 0;
                if (campaign_mode && campaign_armed && !gameplay.player.dead) {
                    aim_params_t ap;
                    set_camera();
                    if (aw && aim_parameters(aw, zoom_level, &ap)) aim_has = aim_find_c(&gameplay, ac, &ap, cam, fwd_axis, &combat_world, &aim_cur);
                    float moved[2] = { look[0], look[1] };
                    aim_magnetism(ac, &aim_track, aim_has ? &aim_cur : NULL, cam, moved, dt);
                    if (aim_has && !aim_mouse_last && (yin != 0 || pin != 0 || move_f != 0 || move_s != 0)) { look[0] = moved[0]; look[1] = moved[1]; }
                }
                yaw += look[0] * dt * 30.0f + mouse[0];
                pitch += look[1] * dt * 30.0f + mouse[1];
                pitch = aim_autolevel(ac, &aim_autolevel_held, pitch, move_f, pin != 0 || mouse[1] != 0, aim_has && !aim_mouse_last ? aim_cur.magnetism : 0.0f,   /* player_control.c:1289: mouse aim zeroes magnetism_level */
                                      1.6f / 30.0f * fabsf(move_f), dt);
            } else if (walk_mode) {   /* no aim tags: plain rates */
                yaw -= (co.value[ACT_LOOK_RIGHT] - co.value[ACT_LOOK_LEFT]) * 1.8f * look_scale * dt + co.mouse_look[0] * MOUSE_RADIANS_PER_PIXEL * look_scale;
                pitch += ((co.value[ACT_LOOK_UP] - co.value[ACT_LOOK_DOWN]) * 1.2f * look_scale * dt - co.mouse_look[1] * MOUSE_RADIANS_PER_PIXEL * look_scale) * pitch_sign;
            } else {
                /* fly mode (debug, hidden): the stick turns or, with the second stick, looks; the D-pad looks all round */
                if (ctl->scheme == SCHEME_DUAL_STICK) {
                    yaw -= deadzone(st->joy2x) * 2.4f * look_scale * dt;
                    pitch -= deadzone(st->joy2y) * 1.6f * look_scale * pitch_sign * dt;
                } else {
                    yaw -= deadzone(st->joyx) * 1.8f * look_scale * dt;
                }
                if (!debug) {
                    if (st->buttons & CONT_DPAD_LEFT) yaw += 1.8f * look_scale * dt;
                    if (st->buttons & CONT_DPAD_RIGHT) yaw -= 1.8f * look_scale * dt;
                    if (st->buttons & CONT_DPAD_UP) pitch += 1.2f * look_scale * pitch_sign * dt;
                    if (st->buttons & CONT_DPAD_DOWN) pitch -= 1.2f * look_scale * pitch_sign * dt;
                }
            }
            if (pitch > 1.4f) pitch = 1.4f;
            if (pitch < -1.4f) pitch = -1.4f;
            float fwd = walk_mode ? move_f * speed : -deadzone(st->joyy) * speed;   /* fly mode keeps the raw stick */
            float strafe = walk_mode ? move_s * speed : (ctl->scheme == SCHEME_DUAL_STICK ? deadzone(st->joyx) * speed : 0);
            if (strafe > speed) strafe = speed;
            if (strafe < -speed) strafe = -speed;
            throttle_forward = walk_mode ? move_f : 0.0f;   /* the fp weapon sways with the walk: forward / left in -1..1 */
            throttle_left = walk_mode && speed > 0 ? -strafe / speed : 0.0f;
            float lift = debug ? 0 : ((st->buttons & CONT_A) ? 1 : 0) - ((st->buttons & CONT_B) ? 1 : 0);
            set_camera();
            if (walk_mode && coll_loaded()) {
                /* body = two spheres (feet at pos, head COLL_HEAD above; the eye is OpenCE's camera height, coll_eye_offset); walls and ceilings
                 * come from the collision BSP, gravity 3.2 wu/s^2 (9.8 m/s^2) */
                float head=campaign_mode?player_head:COLL_HEAD,eye=coll_eye_offset(head);
                float feet[3] = { cam[0], cam[1], cam[2] - eye };
                float flat2 = shz_vec2_magnitude_sqr(shz_vec2_init(fwd_axis[0], fwd_axis[1]));
                if (flat2 > 0.0001f && (fwd != 0 || strafe != 0)) {
                    float inv_flat = shz_inv_sqrtf(flat2);
                    float move[3] = { fwd_axis[0] * inv_flat * fwd + right_axis[0] * strafe, fwd_axis[1] * inv_flat * fwd + right_axis[1] * strafe, 0 };
                    PROFILE_JOB(FP_PHYSICS, move_body(feet, move,head));
                }
                if (((co.pressed >> ACT_JUMP) & 1u) && grounded) {   /* jump: ~0.3 wu (0.9 m) high */
                    fall_speed = -1.4f;
                    grounded = 0;
                    rumble_impulse(1.0f,0.3f,3,0.0f,0.0f,0);   /* OpenCE bipeds.c jump impulse */
                }
                fall_speed += 3.2f * dt;
                float end[3] = { feet[0], feet[1], feet[2] - (fall_speed * dt + (grounded ? COLL_STEP : 0.0f)) };
                coll_trace_t t;
                PROFILE_JOB(FP_PHYSICS, coll_trace_body_height(feet, end,head, &t));
                feet[2] += (end[2] - feet[2]) * t.fraction;
                grounded = t.fraction < 1.0f && t.normal[2] >= 0.7f;
                if (t.fraction < 1.0f)
                    fall_speed = 0;
                cam[0] = feet[0]; cam[1] = feet[1]; cam[2] = feet[2] + eye;
            } else if (walk_mode) {
                /* no collision file: eye 0.55 wu (~1.7 m) above the highest floor under the camera */
                float flat2 = shz_vec2_magnitude_sqr(shz_vec2_init(fwd_axis[0], fwd_axis[1]));
                if (flat2 > 0.0001f) {
                    float inv_flat = shz_inv_sqrtf(flat2);
                    cam[0] += fwd_axis[0] * inv_flat * fwd + right_axis[0] * strafe;
                    cam[1] += fwd_axis[1] * inv_flat * fwd + right_axis[1] * strafe;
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
                    cam[k] += fwd_axis[k] * fwd + right_axis[k] * strafe;
                cam[2] += lift * speed;
                fall_speed = 0;
                grounded = 0;
            }
            previous = st->buttons;
        }
after_input:
        static int was_walking;
        set_camera();
        update_placement_anims(dt);
        if (walk_mode && (!campaign_mode || (campaign_armed && !gameplay.player.dead))) {
            int mag_before = weapon.mag;
            int fire_held = (co.held >> ACT_FIRE) & 1u;
            hud_trigger = fire_held;
            /* player_aim_projectile (aim_assist.c:542): the shot bends toward the autoaim target, within the deviation cone */
            float fire_dir[3] = { fwd_axis[0], fwd_axis[1], fwd_axis[2] };
            if (campaign_mode && fire_held && weapon.cooldown <= 0 && weapon.mag > 0 && weapon.reload_t <= 0 && aim_tags_load() == 0) {
                const aim_weapon_t *aw = aim_tags_weapon(weapon.kind);
                aim_params_t ap;
                if (aw && aim_parameters(aw, zoom_level, &ap)) {
                    aim_has = aim_find_c(&gameplay, aim_tags_control(), &ap, cam, fwd_axis, &combat_world, &aim_cur);
                    if (aim_has) {
                        float end[3] = { cam[0] + fwd_axis[0] * 128.0f, cam[1] + fwd_axis[1] * 128.0f, cam[2] + fwd_axis[2] * 128.0f };
                        float frac = world_trace(NULL, cam, end, 0.0f), hit[3];
                        for (int k = 0; k < 3; k++) hit[k] = cam[k] + (end[k] - cam[k]) * frac;
                        aim_projectile(&ap, &aim_cur, cam, fwd_axis, hit, fire_dir);
                    }
                }
            }
            if(campaign_mode && god_mode) {
                gameplay.player.health=gameplay.player.shield=100.0f;
                gameplay.player.dead=0;
                weapon_give(&weapon,WPN_PISTOL,132);
                weapon_give(&weapon,WPN_RIFLE,660);
            }
            int ev = weapon_update(&weapon, dt, fire_held, (co.held >> ACT_RELOAD) & 1u, cam, fire_dir);
            if (ev & WPN_EV_FIRE) {
                if (weapon_fire_sound(&weapon)!=WPN_NONE) sfx_play(weapon_fire_sound(&weapon),220,128);
                float muzzle[3];   /* barrel tip of the first-person gun */
                for (int k = 0; k < 3; k++)
                    muzzle[k] = cam[k] + fwd_axis[k] * 0.5f + right_axis[k] * 0.10f - up_axis[k] * 0.06f;
                fx_muzzle(&fx_pool, muzzle, 0);
                if (ev & WPN_EV_HIT) {
                    const wpn_impact *im = &weapon.impacts[(weapon.next_impact + WPN_IMPACTS - 1) % WPN_IMPACTS];
                    fx_impact(&fx_pool, im->pos, im->normal);
                }
                /* bullets are hitscan (export_weapons.py HITSCAN_VELOCITY); plasma bolts need the projectile pool (not yet) */
                if(campaign_mode && weapon_hitscan(&weapon))
                    gameplay_hitscan(&gameplay,cam,fire_dir,weapon_range(&weapon),weapon_damage(&weapon),&combat_world);
            }
            if ((ev & WPN_EV_DRY) && weapon_empty_sound(&weapon)!=WPN_NONE) sfx_play(weapon_empty_sound(&weapon), 200, 128);   /* the trigger's empty effect */
            if ((ev & WPN_EV_RELOAD) && weapon_reload_sound(&weapon)!=WPN_NONE) sfx_play(weapon_reload_sound(&weapon),200,128);
            PROFILE_JOB(FP_ANIMATION, viewmodel_update(dt, ev, mag_before, !was_walking));
        }
        PROFILE_JOB(FP_FX, fx_update(&fx_pool, dt));
        rumble_update(dt);
        was_walking = walk_mode;
        airborne = walk_mode && !grounded;
        if(campaign_mode) {
            player_fall=fall_speed;player_grounded=grounded;
            float feet[3]={cam[0],cam[1],cam[2]-coll_eye_offset(player_head)-COLL_RADIUS};
            if(melee_timer>0) melee_timer-=dt;
            {   /* OpenCE order: devices tick, then the pose follows (collision sees this frame's panels), then script state reads them */
                device_biped_t list[1+GP_MAX_ACTORS];unsigned listed=0;
                memcpy(list[0].centre,feet,12);list[0].radius=DEVICE_BIPED_RADIUS;list[0].enemy=0;listed++;
                for(int i=0;i<GP_MAX_ACTORS;i++) {
                    const gameplay_actor_t *a=&gameplay.actors[i];
                    if(!a->occupied || a->state==GP_DEAD) continue;
                    memcpy(list[listed].centre,a->pos,12);list[listed].radius=DEVICE_BIPED_RADIUS;
                    list[listed].enemy=(uint8_t)(a->faction>=GP_COVENANT);listed++;
                }
                PROFILE_JOB(FP_PHYSICS, devices_update(&devices,dt,list,listed));
                devices_refresh_poses(0);
                for(unsigned i=0;i<DEVICE_NAMES;i++) if(devices.dev[i].valid) {
                    campaign.state.door_position[i]=devices.dev[i].position;campaign.state.door_power[i]=devices.dev[i].power;
                }
            }
            gameplay.player.invulnerable=god_mode || !campaign_armed;
            gameplay.player.god_mode=(uint8_t)god_mode;
            PROFILE_JOB(FP_AI, gameplay_update(&gameplay,dt,feet,&combat_world));
            /* OpenCE ai_scripting_strength reads encounter body vitality, not
             * just living count. Keep the script ledger current before its
             * next predicate evaluation; suspended actors retain last value. */
            for(int i=0;i<GP_MAX_ACTORS;i++) {
                const gameplay_actor_t *a=&gameplay.actors[i];
                if(a->occupied && a->id<campaign.spawn_count)
                    campaign_set_body_vitality(&campaign,a->id,gameplay_actor_body_vitality(a));
            }
            gameplay_collected_t pickup;
            gameplay_inventory_room_t room;
            for(unsigned k=0;k<WPN_TYPES;k++) { room.ammo[k]=weapon_ammo_room(&weapon,k);room.weapon[k]=weapon_pickup_room(&weapon,k); }
            if(campaign_armed && gameplay_collect_inventory(&gameplay,feet,&room,&pickup,&combat_world)) {
                {   /* hud_add_item_message: hud_item_messages strings of the picked up item */
                    int ticks=(int)(timer_ms_gettime64()*30/1000),amount=(int)pickup.amount;
                    /* the item's hud_message_index (weapons.bin): weapons their own, ammo its weapon's + 1 (hud.c:757). Health 36,
                     * over shield 38, frag 2 / plasma 40 (+1 for several) are the a10 equipment tags' indices. */
                    unsigned k=pickup.kind;
                    if(k>=GP_PICKUP_AMMO) hud_game_item(weapon_def(k-GP_PICKUP_AMMO)->pickup_message+1,amount,ticks);
                    else if(k>=GP_PICKUP_WEAPON) hud_game_item(weapon_def(k-GP_PICKUP_WEAPON)->pickup_message,0,ticks);
                    else if(k>=GP_PICKUP_GRENADE) hud_game_item((k==GP_PICKUP_GRENADE?2:40)+(amount>1),amount,ticks);
                    else hud_game_item(k==GP_PICKUP_HEALTH?36:38,0,ticks);
                }
                if(pickup.kind>=GP_PICKUP_AMMO) weapon_add_ammo(&weapon,pickup.kind-GP_PICKUP_AMMO,pickup.amount);
                else if(pickup.kind>=GP_PICKUP_WEAPON) weapon_give(&weapon,pickup.kind-GP_PICKUP_WEAPON,pickup.amount);
            }
            if(gameplay.player.dead) { death_timer+=dt;if(death_timer>=2.5f) { paused=5;break; } }
            else {
                PROFILE_JOB(FP_SCRIPT, campaign_update(&campaign,dt,cam));
                int transition;PROFILE_JOB(FP_SCRIPT, transition=campaign_events(dt));
                fall_speed=player_fall;grounded=player_grounded;
                if(transition) { paused=transition;break; }
                if(campaign.state.status==CAMP_FAILED) { paused=-1;break; }
            }
            if((gameplay.tick&7)==0) { PROFILE_JOB(FP_ACTORS, populate_actors());PROFILE_JOB(FP_ACTORS, populate_pickups()); }
            PROFILE_JOB(FP_ACTORS, sync_actor_models());
            if(loading_error) { paused=-1;break; }
            PROFILE_JOB(FP_AUDIO, campaign_voice_poll());
        } else PROFILE_JOB(FP_AUDIO, audio_poll());
        render();
    }
    memcpy(saved_cam, cam, sizeof(cam)); saved_yaw = yaw; saved_pitch = pitch;
cleanup:
    rumble_clear();
    rumble_shutdown();
    render_drain();
    vmu_icon_clear();
    sfx_shutdown();
    if(campaign_mode && paused!=1) gameplay_clear_actors(&gameplay);
    unload_assets();
    hud_shutdown();
    menu_pvr_start();
    return paused;
}

/* Lazily fetch scene-created actors at script boundaries. No gameplay frame
 * loads models; a cinematic loading boundary may deliberately pause its clock. */
/* OpenCE objects.c object_attach_to_marker / object_compute_node_matrices_recursive:
 * parent world node * marker alignment. Resolve parents first, even after actor
 * destroy/swap reorders the timeline array. Parent animation remains live. */
static int cinematic_mount(const cinematic_frame_t *frame,unsigned i,uint8_t state[]) {
    if(state[i]==2) return 0;
    if(state[i]==1) return -1;
    state[i]=1;
    const cinematic_actor_t *a=&frame->actors[i];
    if(a->parent_object!=UINT32_MAX) {
        unsigned j=0;
        while(j<frame->actor_count && frame->actors[j].object_index!=a->parent_object) j++;
        if(j<frame->actor_count) {
            if(cinematic_mount(frame,j,state)<0) return -1;
            placement_t *p=&placements[static_placement_count+i];
            const placement_t *parent=&placements[static_placement_count+j];
            const model_t *m=&models[parent->model];
            int node=(int)a->attachment[7];
            anim_mat_t place,local,node_world,aligned,result;
            /* placement r is row-major, anim_mat_t is column-major: transpose the layout, then scale */
            shz_mat3x3_t *place_axes=(shz_mat3x3_t *)place.elem;
            shz_mat3x3_transpose((const shz_mat3x3_t *)parent->r,place_axes);
            shz_mat3x3_scale(place_axes,place_axes,parent->scale);
            memcpy(place.elem+9,parent->pos,12);
            anim_mat_identity(&node_world);
            if(node>=0) {
                if(node>=m->nodes) return -1;
                anim_mat_t bind[ANIM_MAX_NODES];
                for(unsigned k=0;k<m->nodes;k++) {
                    const uint8_t *n=m->data+m->off[0]+44*k;
                    int16_t ancestor;memcpy(&ancestor,n,2);
                    float q[4],t[3];memcpy(t,n+8,12);memcpy(q,n+20,16);
                    anim_mat_from(q,t,&local);
                    if(ancestor>=0 && ancestor<(int)k) anim_mat_mul(&bind[ancestor],&local,&bind[k]);
                    else bind[k]=local;
                }
                node_world=bind[node];
                if(parent->anim.anim>=0 && (parent->cinema_anim?m->cinema_rig!=NULL:m->rig && m->graph)) {
                    anim_mat_t skin[ANIM_MAX_NODES];
                    PROFILE_JOB(FP_ANIMATION, pose_placement(m,&parent->anim,parent->cinema_anim,skin));
                    anim_mat_mul(&skin[node],&bind[node],&node_world);
                }
            }
            anim_mat_from(a->attachment+3,a->attachment,&local);
            anim_mat_mul(&node_world,&local,&aligned);
            anim_mat_mul(&place,&aligned,&result);
            memcpy(p->pos,result.elem+9,12);
            float scale=parent->scale;
            if(scale<=0) scale=1;
            shz_mat3x3_transpose((const shz_mat3x3_t *)result.elem,(shz_mat3x3_t *)p->r);
            shz_mat3x3_scale((shz_mat3x3_t *)p->r,(const shz_mat3x3_t *)p->r,shz_invf(scale));
            p->scale*=parent->scale;
            float pitch=shz_asinf(fmaxf(-1,fminf(1,-p->r[6])));
            float yaw=shz_atan2f(p->r[3],p->r[0]),roll=shz_atan2f(p->r[7],p->r[8]);
            cinematic_actor_pose(a->object_index,p->pos,yaw,pitch,roll);
        }
    }
    state[i]=2;
    return 0;
}

static int cinematic_models(const cinematic_frame_t *frame) {
    if(!models || !placements || !placement_order) return -1;
    placement_count=static_placement_count;
    for(uint32_t i=0;i<frame->actor_count;i++) {
        const cinematic_actor_t *a=&frame->actors[i];unsigned model=model_count;
        for(unsigned j=0;j<model_count;j++) if(models[j].tag==a->model_tag) { model=j;break; }
        if(model==model_count || placement_count>=placement_capacity) return -1;
        placement_t *p=&placements[placement_count++];memset(p,0,sizeof(*p));
        p->model=(uint16_t)model;p->device=p->actor=-1;p->scale=a->scale;
        p->kind=(uint8_t)a->kind;p->variant=a->variant;p->movie_star=a->movie_star;
        p->non_speaking=a->non_speaking;
        /* a card request the model could not satisfy was degraded to its mesh at load (resolve_card_requests) */
        p->representation=(uint8_t)impostor_card_representation(a->representation,models[model].card_degraded?IMPOSTOR_CARD_DEGRADE:IMPOSTOR_CARD_OK);
        memcpy(p->pos,a->position,12);rotation(a->yaw,a->pitch,a->roll,p->r);
        if (a->animation_index >= 0 && models[model].cinema_rig &&
            a->animation_index < models[model].cinema_set.anim_count) {
            p->cinema_anim = 1;
            p->anim.anim = a->animation_index;
            p->anim.t = (frame->elapsed - a->animation_start) * ANIM_FPS;
            if (p->anim.t < 0) p->anim.t = 0;
            int frames = anim_frame_count(&models[model].cinema_set, p->anim.anim);
            if (frames > 0 && p->anim.t > frames - 1) p->anim.t = (float)(frames - 1);
        } else {
            p->anim.anim = models[model].idle;
        }
        if(p->anim.anim>=0 && !p->cinema_anim) {
            int frames=anim_frame_count(&models[model].graph->set,p->anim.anim);
            p->anim.looping=1;p->anim.t=frames>0?(float)(((unsigned)(frame->elapsed*30))%(unsigned)frames):0;
        }
        /* Cinematic draw_models bypasses cluster reach; do not rebuild unused masks. */
        p->cluster=-1;
        for(unsigned j=0;j<static_placement_count;j++) if(placements[j].model==model) {
            float dx=placements[j].pos[0]-p->pos[0],dy=placements[j].pos[1]-p->pos[1],dz=placements[j].pos[2]-p->pos[2];
            if(dx*dx+dy*dy+dz*dz<.01f) placements[j].hidden=1;
        }
    }
    uint8_t state[CINEMATIC_MAX_ACTORS]={0};
    for(unsigned i=0;i<frame->actor_count;i++) if(cinematic_mount(frame,i,state)<0) return -1;
    return 0;
}

/* Preload only this scene's original animation clips before its music starts.
 * The pack groups graph blobs by scene; later BSP changes only bind a model
 * to bytes already in RAM, with no extra GD-ROM open or read mid-cutscene. */
static uint8_t *scene_anim_data;
static uint32_t *scene_anim_index, scene_anim_count, scene_anim_base, scene_anim_bytes;

static void close_scene_animations(void) {
    free(scene_anim_data); free(scene_anim_index);
    scene_anim_data = NULL; scene_anim_index = NULL;
    scene_anim_count = scene_anim_base = scene_anim_bytes = 0;
}

static void open_scene_animations(unsigned scene) {
    close_scene_animations();
    loading_show("Opening cutscene animation index", "cinematic_anims.pak");
    FILE *f = fopen(map_file("campaign/cinematic_anims.pak"), "rb");
    uint32_t head[2], *table = NULL;
    if (!f) return;
    if (!read_at(f, 0, head, sizeof(head)) || memcmp(head, "DCAP", 4) ||
        head[1] > 128 || !(table = malloc((size_t)head[1] * 12 + 4)) ||
        !read_at(f, 8, table, (size_t)head[1] * 12)) goto done;
    uint32_t first = UINT32_MAX, end = 0;
    if (fseek(f, 0, SEEK_END)) goto done;
    long length = ftell(f);
    if (length < 0) goto done;
    for (uint32_t j = 0; j < head[1]; j++) {
        uint32_t key = table[j * 3], off = table[j * 3 + 1], size = table[j * 3 + 2];
        if (key >> 16 != scene) continue;
        if (size < 64 || size > 512 * 1024 || off > (uint32_t)length ||
            size > (uint32_t)length - off) goto done;
        if (off < first) first = off;
        if (off + size > end) end = off + size;
    }
    if (first == UINT32_MAX || end <= first) goto done;
    uint32_t bytes = end - first;
    scene_anim_data = memalign(32, (bytes + 31) & ~31u);
    if (!scene_anim_data) goto done;
    loading_show("Preloading cutscene animation", "cinematic_anims.pak");
    if (!loading_read(f, first, scene_anim_data, bytes)) {
        free(scene_anim_data); scene_anim_data = NULL;
        goto done;
    }
    scene_anim_index = table; table = NULL;
    scene_anim_count = head[1]; scene_anim_base = first; scene_anim_bytes = bytes;
done:
    free(table);
    fclose(f);
}

static void preload_scene_animations(unsigned scene) {
    if (!scene_anim_data || !scene_anim_index) return;
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        if (m->cinema_blob || m->nodes > ANIM_MAX_NODES) continue;
        uint32_t key = (scene << 16) | m->tag;
        for (uint32_t j = 0; j < scene_anim_count; j++) {
            if (scene_anim_index[j * 3] != key) continue;
            uint32_t offset = scene_anim_index[j * 3 + 1], size = scene_anim_index[j * 3 + 2];
            if (offset < scene_anim_base || offset - scene_anim_base > scene_anim_bytes ||
                size > scene_anim_bytes - (offset - scene_anim_base)) break;
            uint8_t *blob = scene_anim_data + offset - scene_anim_base;
            rig_t *rig = malloc(sizeof(*rig));
            if (rig && anim_set_init(&m->cinema_set, blob, size) == 0 &&
                m->cinema_set.node_count == m->nodes &&
                rig_init(rig, m->data + m->off[0], m->nodes, NULL) == 0) {
                m->cinema_blob = blob;
                m->cinema_crc = impostor_crc32(blob, size);
                m->cinema_rig = rig;
            } else {
                free(rig);
                memset(&m->cinema_set, 0, sizeof(m->cinema_set));
                printf("Cinematic animation unavailable for model %lu\n", (unsigned long)m->tag);
            }
            break;
        }
    }
}

static int preload_scene_model_data(unsigned scene,unsigned bsp) {
    uint32_t tags[CINEMATIC_MAX_ACTORS];
    size_t count=cinematic_model_tags(scene,bsp,tags,CINEMATIC_MAX_ACTORS);
    if(!count) return 0;
    if (!model_pak || !model_index) return -1;
    const uint32_t *table = model_index;
    uint32_t mcount = model_index_count;
    int failed=0;
    for(size_t i=0;i<count;i++) {
        unsigned j=0;
        for(;j<model_count;j++) if(models[j].tag==tags[i]) break;
        if(j<model_count) continue;
        for(j=0;j<mcount && table[j*3]!=tags[i];j++);
        if(j==mcount) { failed=1;break; }
        char fallback[32];
        const char *name=asset_tag_name(tags[i]);
        if(!name) { snprintf(fallback,sizeof(fallback),"model tag %lu",(unsigned long)tags[i]);name=fallback; }
        loading_show("Loading scene actor",name);
        if(!load_slot(model_pak,table,j,tags[i])) { failed=1;break; }
    }
    if(failed) return -1;
    preload_scene_animations(scene);
    return 0;
}

/* Mesh textures may stay unloaded only when the model's card is resident (static atlas and every clip) and no other
 * actor of the model draws its mesh. Residency and the mixed card + mesh case are impostor_card_mesh_skippable. */
static int cinematic_card_complete(const model_t *m) {
    if (!cinema_mode) return 0;
    impostor_card_state_t state = model_card_state(m);
    return impostor_card_mesh_skippable(&state);
}

static void preload_model_textures(int heroes_only) {
    for(uint32_t i=0;i<model_count;i++) {
      if (models[i].vehicle && !model_mesh_requested(&models[i])) continue;   /* a vehicle only loads mesh textures when asked for its mesh */
      /* a weapon only actors hold is drawn as its card: no mesh textures unless a pickup of it lies in this BSP */
      if (!cinema_mode && models[i].held_card && !models[i].placement_mesh && !models[i].placement_card) continue;
      if (heroes_only && (!(models[i].character || models[i].hero || models[i].movie_star_model ||
                            model_mesh_requested(&models[i])) ||
                          (model_card_requested(&models[i]) && !model_mesh_requested(&models[i])))) continue;
      if (!heroes_only && cinema_mode && !models[i].hero && !models[i].movie_star_model && !models[i].card_degraded &&
          !model_mesh_requested(&models[i]) && (models[i].card_required || models[i].card_only)) continue;
      if (!heroes_only && cinematic_card_complete(&models[i])) continue;
      for(unsigned slot=0;slot<2u*models[i].shaders;slot++) {   /* base textures, then the DCMD v2 detail layers */
        unsigned shader=slot%models[i].shaders;
        int entry=slot<models[i].shaders ? models[i].tex[shader] : models[i].detail ? models[i].detail[shader].tex : -1;
        if(entry<0 || textures[entry].tried) continue;
        char fallback[32];
        const char *name=asset_tag_name(entries[entry].tag);
        if(!name) { snprintf(fallback,sizeof(fallback),"texture tag %lu",(unsigned long)entries[entry].tag);name=fallback; }
        loading_show("Loading actor texture",name);
        texture_for(entry);
      }
    }
}

static int preload_scene_models(unsigned scene,unsigned bsp) {
    if (preload_scene_model_data(scene, bsp) < 0) return -1;
    if(max_part_vertices>max_chunk_vertices) {
        free(xf);free(xf_out);max_chunk_vertices=max_part_vertices;
        xf=malloc((size_t)max_chunk_vertices*XF_STRIDE*sizeof(float));xf_out=malloc(max_chunk_vertices);
        if(!xf || !xf_out) return -1;
    }
    loading_textures=1;
    if (cinema_mode) {
        uint32_t actor_tags[CINEMATIC_MAX_ACTORS];
        size_t actor_count=cinematic_model_tags(scene,bsp,actor_tags,CINEMATIC_MAX_ACTORS);
        cinematic_model_use_t uses[CINEMATIC_MAX_ACTORS];
        size_t use_count=cinematic_model_uses(scene,bsp,uses,CINEMATIC_MAX_ACTORS);
        uint32_t stars[CINEMATIC_MAX_ACTORS];
        size_t star_count=cinematic_movie_star_models(scene,stars,CINEMATIC_MAX_ACTORS);
        for (uint32_t i=0;i<model_count;i++) {
            models[i].cinematic_card_requested=0;
            models[i].cinematic_mesh_requested=0;
            models[i].card_degraded=0;
        }
        for (uint32_t i=0;i<model_count;i++) {
            for(size_t j=0;j<actor_count;j++)
                if(models[i].tag==actor_tags[j]) models[i].scene_actor_model=1;
            for(size_t j=0;j<star_count;j++)
                if(models[i].tag==stars[j]) models[i].movie_star_model=1;
            for(size_t j=0;j<use_count;j++) {
                if(models[i].tag!=uses[j].tag) continue;
                if(uses[j].flags&CINEMATIC_USE_CARD) models[i].cinematic_card_requested=1;
                /* A vehicle actor with no choice is a card (cinematic.c cannot know vehicles); only an explicit mesh
                 * (REPRESENTATION 1, the editor's Model) asks for its mesh textures. */
                if((uses[j].flags&CINEMATIC_USE_MESH) && (!models[i].vehicle || (uses[j].flags&CINEMATIC_USE_MESH_FORCED)))
                    models[i].cinematic_mesh_requested=1;
                else if((uses[j].flags&CINEMATIC_USE_MESH) && models[i].vehicle) models[i].cinematic_card_requested=1;
            }
        }
        /* Marines and all other nonvehicle actors keep meshes. Give their
         * textures VRAM before vehicle-only card uploads. */
        preload_model_textures(1);
        /* Earlier shots may have lacked free VRAM. Retry misses after the BSP texture sweep. */
        for (uint32_t i = 0; i < model_count; i++) {
            if (!models[i].card_mem) models[i].card_tried = 0;
            models[i].motion_tried = 0;
        }
        load_cards();
        resolve_card_requests();
        printf("Cinematic cards: %lu KB atlas, %lu KB VRAM free\n",
               (unsigned long)(card_vram / 1024), (unsigned long)(pvr_mem_available() / 1024));
    }
    preload_model_textures(0);
    if (!cinema_mode) { load_cards(); resolve_card_requests(); }
    loading_textures=0;
    return 0;
}

static int play_campaign_scene(unsigned scene,const video_t *video) {
    static const char *const names[]={"a10a","a10b","a10c","a10d","a10e","a10f","a10g","a10_space","x10hangar"};
    if(cinematic_start(scene)<0) return -1;
    open_scene_animations(scene);
    float saved[3],saved_yaw=yaw,saved_pitch=pitch;memcpy(saved,cam,12);
    stats_scene=scene;stats_previous_end=0;stats_valid=0;
    memset(&frame_profile,0,sizeof(frame_profile));
    cinema_mode=1;unsigned current=CAMPAIGN_NONE,previous=~0u;int result=0,loaded=0,sfx_checked=0,sfx_loaded=0,loaded_once=0;
    uint64_t last=timer_ms_gettime64();
    for(;;) {
        uint64_t now=timer_ms_gettime64();float dt=(now-last)*.001f;last=now;
        maple_device_t *pad=maple_enum_type(0,MAPLE_FUNC_CONTROLLER);
        cont_state_t *st=pad?maple_dev_status(pad):NULL;
        if(st && (st->buttons&~previous&CONT_START)) break;
        previous=st?st->buttons:0;
        int playing;PROFILE_JOB(FP_SCRIPT, playing=cinematic_update(dt));
        if(playing<0) { result=-1;break; }
        if(!playing) break;
        const cinematic_frame_t *frame=cinematic_frame();
        if(!frame || frame->bsp>=9) { result=-1;break; }
        int first_frame = frame->bsp != current;
        if(frame->bsp!=current) {
            /* OpenCE scenario_switch_structure_bsp unloads the old structure
             * before loading the next. On Dreamcast the actor/card textures
             * must go too: keeping every earlier shot's atlases exhausts
             * the PVR's 8 MB before the bridge/hangar transition. The scene
             * animation preload and audio live outside unload_assets. */
            if(loaded) { render_drain();unload_assets(); }
            else { level_pvr_start(video);video_setup(video);hud_init(); }
            stats_previous_end=0;stats_valid=0;
            pvr_poly_cxt_t ctx;pvr_poly_cxt_col(&ctx,PVR_LIST_TR_POLY);ctx.gen.culling=PVR_CULLING_NONE;
            ctx.depth.write=PVR_DEPTHWRITE_DISABLE;pvr_poly_compile(&flat_header,&ctx);
            loading_bsp=(int)frame->bsp;loaded=1;
            if(load_assets(names[frame->bsp])<0) {
                snprintf(campaign_error,sizeof(campaign_error),"Cutscene %s assets failed",names[frame->bsp]);
                result=-1;break;
            }
            loading_show("Preparing cutscene actors", names[frame->bsp]);
            if(preload_scene_models(scene,frame->bsp)<0) {
                if(!campaign_error[0])
                    snprintf(campaign_error,sizeof(campaign_error),"Cutscene %s actor load failed",names[frame->bsp]);
                result=-1;break;
            }
            if(!sfx_checked) {
                uint32_t tags[32];
                size_t count=cinematic_scene_sfx_tags(scene,tags,32);
                if(count) {
                    loading_show("Loading scene sound index","sfx_index.bin");
                    if(sfx_init()==0) {
                        sfx_loaded=1;
                        for(size_t i=0;i<count;i++) preload_sound(tags[i]);
                    } else {
                        /* Effects are optional; a bad index must never abort
                         * the cutscene or its skip-to-gameplay path. */
                        sfx_shutdown();
                        printf("Cinematic: sound effects unavailable\n");
                    }
                }
                sfx_checked=1;
            }
            /* Only the first load restarts the clock; later loads leave it
             * running so visuals skip ahead to match audio already playing. */
            if(current==CAMPAIGN_NONE) { last=timer_ms_gettime64();diag_cut_start_ms=last;diag_cut_late_total=0; }
            current=frame->bsp;
        }
        if(first_frame) loading_show("Preparing scene models",names[frame->bsp]);
        int model_result;PROFILE_JOB(FP_ACTORS, model_result=cinematic_models(frame));
        if(model_result<0) { result=-1;break; }
        /* Audio has not started yet on the first frame, so restart the clock once. */
        if(!loaded_once) { last=timer_ms_gettime64();diag_cut_start_ms=last-(uint64_t)(frame->elapsed*1000); }
        loaded_once=1;
        cinematic_event_t event;
        while(cinematic_pop_event(&event)) {
            if(event.type==CINEMATIC_SOUND) {
                /* Halo uses zero-volume impulses for timing. Starting each
                 * one was cutting off real audio and sounding like a loop. */
                if(event.volume>0) { dialogue_stop();PROFILE_JOB(FP_AUDIO, dialogue_play(event.tag,event.volume)); }
            }
            else if(event.type==CINEMATIC_MUSIC) {
                if(first_frame) {
                    char label[32];
                    snprintf(label,sizeof(label),"music tag %lu",(unsigned long)event.tag);
                    loading_show("Starting cutscene music",label);
                }
                PROFILE_JOB(FP_AUDIO, dialogue_music_start(event.tag,event.volume));
            }
            else if(event.type==CINEMATIC_MUSIC_STOP) dialogue_music_stop();
            else if(event.type==CINEMATIC_SFX && event.volume>0) PROFILE_JOB(FP_AUDIO, sfx_play(event.tag,event.volume,128));
        }
        memcpy(cam,frame->eye,12);yaw=frame->yaw;pitch=frame->pitch;camera_roll=frame->roll;
        float fov=frame->fov;if(fov<.2f || fov>2.8f) fov=1.22173048f;
        shz_sincos_t sc=shz_sincosf(fov*.5f);focal=320*sc.cos*shz_invf(sc.sin);
        if(first_frame) loading_show("Drawing first scene frame",names[frame->bsp]);
        PROFILE_JOB(FP_AUDIO, dialogue_poll());render();
    }
    if(loaded) { render_drain();unload_assets();hud_shutdown(); }
    close_scene_animations();
    if(sfx_loaded) sfx_shutdown();
    menu_pvr_start();
    cinematic_stop();dialogue_stop();dialogue_music_kill();
    cinema_mode=0;camera_roll=0;focal=320.0f/.70020753821f;
    memcpy(cam,saved,12);yaw=saved_yaw;pitch=saved_pitch;
    return result;
}

static void campaign_thanks(void) {
    hud_init();unsigned previous=~0u;
    uint64_t start=timer_ms_gettime64();
    while(timer_ms_gettime64()-start<15000) {
        maple_device_t *pad=maple_enum_type(0,MAPLE_FUNC_CONTROLLER);cont_state_t *st=pad?maple_dev_status(pad):NULL;
        unsigned buttons=st?st->buttons:0;
        if(timer_ms_gettime64()-start>500 && (buttons&~previous&(CONT_A|CONT_START|CONT_B))) break;
        previous=buttons;
        pvr_wait_ready();pvr_scene_begin();pvr_list_begin(PVR_LIST_TR_POLY);
        hud_text(205,180,"THANK YOU",1.5f,24,0xffd8ecff);
        hud_text(140,250,"PILLAR OF AUTUMN COMPLETE",1,32,0xffa0c8e8);
        hud_text(200,330,"A / START: TITLE",.85f,32,0xffa0c8e8);
        pvr_list_finish();pvr_scene_finish();PROFILE_JOB(FP_AUDIO, dialogue_poll());
    }
    pvr_wait_ready();hud_shutdown();
}

int level_campaign_active(void) { return campaign_valid; }
void level_set_god_mode(int enabled) {
    god_mode = enabled != 0;
    gameplay.player.god_mode = (uint8_t)god_mode;
    gameplay.player.invulnerable = (uint8_t)god_mode;
    if (god_mode && campaign_mode) {
        gameplay.player.health = gameplay.player.shield = 100.0f;
        gameplay.player.dead = 0;
        weapon_give(&weapon, WPN_PISTOL, 132);
        weapon_give(&weapon, WPN_RIFLE, 660);
    }
}
const char *level_campaign_error(void) { return campaign_error; }

/* OpenCE game_state_revert calls main_reset_map when no valid save exists.
 * Reinitialize the loaded mission in place so repeated early deaths cannot
 * grow the stack or return the player to the title. */
static int start_section;   /* level select: a10's CAMPAIGN_SECTIONS index, an Alpha map's start BSP (map_start_count) */
void level_set_start_section(int section) {
    start_section = section < 0 || section >= (int)map_start_count(map_current()) ? 0 : section;
}

/* Level select: the map a new campaign loads (map.h). Another map than the current one drops every per-map table (tag index,
 * weapons.bin, HUD and aim tags, rumble, sound index, models and animations) and any game in progress: OpenCE
 * main_new_map / game_dispose_from_old_map tear the old map down before the next one loads. */
void level_set_map(unsigned map) {
    if (!map_select(map)) return;
    unload_models();
    objcoll_free();   /* the old map's objcoll.pak */
    hud_game_release();
    rumble_shutdown();
    sfx_shutdown();
    asset_tagindex_close();
    weapon_defs_reset();
    aim_tags_reset();
    campaign_free(&campaign);
    campaign_valid = checkpoint_valid = 0;
}

/* game/players.c:1491-1510: a single player spawns with the scenario's starting profile 0 (map.bin). Weapons the port cannot
 * use yet (docs/MAPS.md) are skipped. */
static void give_starting_profile(void) {
    const map_data_t *d = map_data();
    int first = -1;
    weapon.slots[WPN_PISTOL].owned = 0;   /* weapon_init's a10 pistol */
    weapon.mag = weapon.reserve = 0;
    const struct { uint32_t tag; int loaded, reserved; } slot[2] = {
        { d->primary, d->primary_loaded, d->primary_reserved }, { d->secondary, d->secondary_loaded, d->secondary_reserved } };
    for (int i = 0; i < 2; i++) {
        int k = slot[i].tag == WPN_NONE ? -1 : weapon_kind_for_tag(slot[i].tag);
        if (k < 0) continue;
        if (first < 0) { first = k; weapon.kind = (unsigned)k; }
        weapon_give(&weapon, (unsigned)k, (unsigned)(slot[i].loaded + slot[i].reserved));
    }
    if (first < 0) { weapon.kind = WPN_PISTOL; weapon_give(&weapon, WPN_PISTOL, WPN_MAG + WPN_RESERVE); }
    gameplay.player.grenades = d->frag > GP_GRENADE_MAX ? GP_GRENADE_MAX : d->frag;
    gameplay.player.plasma_grenades = d->plasma > GP_GRENADE_MAX ? GP_GRENADE_MAX : d->plasma;
}

static int campaign_begin_state(unsigned difficulty) {
    campaign_start(&campaign,difficulty);
    gameplay_init(&gameplay,difficulty,7);devices_init(&devices);devices_load_scenario(&devices,campaign.doors,campaign.door_count,campaign.groups,campaign.group_count);weapon_init(&weapon);
    gameplay.player.god_mode=(uint8_t)god_mode;
    gameplay.player.invulnerable=(uint8_t)god_mode;
    checkpoint_valid=0;
    campaign_armed=0;tutorial_stage=0;tutorial_time=0;death_timer=melee_timer=0;
    hud_hide=hud_blink=0;tutorial_hud_started=0;motion_volume=-2;
    player_head=COLL_HEAD;player_fall=0;player_grounded=0;
    voice_read=voice_write=0;voice_started=0;
    campaign_music=CAMPAIGN_NONE;campaign_music_volume=255;
    if(map_info(map_current())->alpha) {   /* an Alpha map: no script, armed from the start, START POINT picks the BSP */
        const campaign_point_t *p=campaign_start_point(&campaign,(unsigned)start_section);
        if(!p) p=campaign_start_point(&campaign,0);
        if(!p || p->bsp==CAMPAIGN_NONE) return -1;
        campaign.state.bsp=p->bsp;
        campaign_armed=1;tutorial_stage=5;tutorial_hud_started=1;
        give_starting_profile();
        memcpy(cam,p->pos,12);cam[2]+=COLL_RADIUS+coll_eye_offset(COLL_HEAD);
        yaw=p->yaw;pitch=p->pitch;
        return 0;
    }
    const campaign_point_t *p=campaign_start_point(&campaign,0);
    if(!p) return -1;
    const campaign_point_t *section=campaign_begin_at(&campaign,(unsigned)start_section);
    if(section) {   /* level select: arrive armed, tutorial done, HUD complete, the earlier mission scripts finished */
        p=section;
        campaign_armed=1;tutorial_stage=5;tutorial_hud_started=1;
        weapon_give(&weapon,WPN_PISTOL,60);
        if(start_section>=2) weapon_give(&weapon,WPN_RIFLE,240);
        gameplay.player.grenades=2;
    }
    memcpy(cam,p->pos,12);cam[2]+=COLL_RADIUS+coll_eye_offset(COLL_HEAD);
    yaw=p->yaw;pitch=p->pitch;
    return 0;
}

int level_campaign(int action,unsigned difficulty,const controls_t *controls,const video_t *video,int music_volume) {
    campaign_error[0]=0;
    loading_error=0;
    if(action==4) { campaign_free(&campaign);campaign_valid=checkpoint_valid=0;return 0; }
    campaign_mode=1;int result=-1;
    if(action==1 || !campaign_valid) {
        campaign_free(&campaign);campaign_valid=checkpoint_valid=0;
        resource_peak_ram=resource_peak_vram=0;resource_peak_audio=0;
        char package[64];
        snprintf(package,sizeof(package),"campaign/%s.dccp",map_info(map_current())->id);
        loading_show("Loading campaign",package);
        if(!map_data()->loaded && map_data_load()<0) {   /* not on this disc (release discs: a10-b40 / c10-d40) */
            const map_info_t *mi=map_info(map_current());
            snprintf(campaign_error,sizeof(campaign_error),"%s is on disc %u",mi->title,(unsigned)mi->disc);
            goto done;
        }
        if(campaign_load(&campaign,map_file(package))<0) goto done;
        door_collision_load(map_file("campaign/doorcoll.pak"));   /* missing: doors fall back to their whole bounds */
        objcoll_load(map_file("campaign/objcoll.pak"));   /* missing: scenery is walk-through, as before */
        if(campaign_begin_state(difficulty)<0) goto done;
        campaign_valid=1;
    } else if(action==3 && restore_checkpoint()<0) {
        if(campaign_begin_state(campaign.state.difficulty)<0) goto done;
    }
    int alpha=map_info(map_current())->alpha;
    loading_set_banner(alpha ? "ALPHA: MAP ONLY - NO AI, SCRIPTS, VEHICLES OR CUTSCENES YET" : NULL);
    if(!alpha) {   /* an Alpha map has no dialogue, music or cutscenes yet (docs/MAPS.md) */
        loading_show("Loading dialogue and music","dialogue_index.bin");
        if(dialogue_init(NULL)<0) goto done;
        loading_set_tick(dialogue_poll);
        loading_show("Loading in-engine cutscenes","cinematics.bin");
        if(cinematic_load(NULL)<0) goto done;
    }
    dialogue_set_volumes(255,music_volume);
    voice_started=0;
    if(campaign_music!=CAMPAIGN_NONE) dialogue_music_start(campaign_music,campaign_music_volume);
    for(;;) {
        campaign_update(&campaign,0,cam);
        const campaign_event_t *event=campaign_event(&campaign);
        if(event && event->type==CAMP_MOVIE) {
            unsigned scene=event->arg;uint32_t event_id=event->id;
            voice_read=voice_write=0;voice_started=0;dialogue_stop();
            if(play_campaign_scene(scene,video)<0) goto done;
            if(scene==1) { campaign_armed=1;weapon_give(&weapon,WPN_PISTOL,60); }
            if(campaign_ack(&campaign,event_id)<0) goto done;
            continue;
        }
        loading_bsp=(int)campaign.state.bsp;
        if(event && event->type==CAMP_BSP) loading_bsp=(int)event->arg;
        if(event && event->type==CAMP_TELEPORT && event->arg<campaign.point_count && campaign.points[event->arg].bsp!=CAMPAIGN_NONE)
            loading_bsp=(int)campaign.points[event->arg].bsp;
        const char *name=map_bsp_name((unsigned)loading_bsp);if(!name) goto done;
        int status=level_view(name,controls,video,1);
        if(status==6) { campaign_free(&campaign);campaign_valid=checkpoint_valid=0;result=0;break; }
        if(status==1) { result=1;break; }
        if(status==2 || status==3) continue;
        if(status==5) {
            unsigned retry_difficulty=campaign.state.difficulty;
            if(restore_checkpoint()<0) {
                dialogue_stop();dialogue_music_kill();
                if(campaign_begin_state(retry_difficulty)<0) goto done;
            } else if(campaign_music!=CAMPAIGN_NONE)
                dialogue_music_start(campaign_music,campaign_music_volume);
            continue;
        }
        if(status==4) { campaign_thanks();campaign_free(&campaign);campaign_valid=checkpoint_valid=0;result=0;break; }
        goto done;
    }
done:
    loading_set_tick(NULL);
    loading_set_banner(NULL);
    cinematic_unload();dialogue_shutdown();campaign_mode=0;
    if(result<0) {
        if (!campaign_error[0])
            snprintf(campaign_error,sizeof(campaign_error),"%s",campaign.error[0]?campaign.error:loading_error?"Actor model unavailable":"Campaign assets unavailable");
        printf("Campaign: %s\n",campaign_error);
        /* A failed map/scene load cannot leave a resumable game behind. OpenCE
         * main_new_map reports game_load failure; map replacement tears down
         * the previous game through game_dispose_from_old_map/game_unload. */
        campaign_free(&campaign);
        campaign_valid=checkpoint_valid=0;
    }
    return result;
}
