/* PVR sink for the OpenCE HUD walker (hud_layout.c). Tags come from <map>/tags.pak, sprite rectangles and meter pip tables from
 * <map>/hud_sprites.pak (tools/assets/export_hud_sprites.py), textures from bitmaps.pak through level_hud_texture. docs/archive/feature/HUD.md */
#include <kos.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_pvrx.h"   /* PVR-DMA: RAM to video memory */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "assets.h"
#include "hud.h"
#include "map.h"
#include "hud_game.h"
#include "campaign.h"
#include "hud_layout.h"
#include "hud_help.h"
#include "hud_scope.h"
#include "hud_sound.h"
#include "hud_sensor.h"
#include "controls.h"
#include "controls_ui.h"
#include "level.h"
#include "sfx.h"
#include "weapon.h"
#include "lang.h"
#include "objfunc.h"
#include "serial_out.h"
#include "dce_mem.h"
#include "text_put.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include <malloc.h>
#include "map_mp.h"
#include "vram_copy.h"    /* background copies to VRAM */
#endif
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define MAX_BLOBS 64   /* the globals, the unit / grenade huds and eight weapon hud chains (weapons.bin lists all WPN_TYPES) */
#define HUD_Z 1100.0f
#define MAX_LOG 4
#define MESSAGE_SCALE 0.7f
#define MSG_SCALE (MESSAGE_SCALE * hud_size)   /* HUD SIZE: the help, item log and SAVING lines (the cutscene titles keep MESSAGE_SCALE) */

typedef struct { uint32_t index; uint8_t *data; uint32_t size; } blob_t;
typedef hud_spr_sheet_t sheet_t;
typedef hud_spr_meter_t meter_t;
typedef hud_pip_t pip_t;   /* a meter threshold's band, 0..1 of the sprite */
#define RUN_TEXT 160   /* the longest message run of any map is 139 characters (a30 dia_evade): a run was cut at 39 */
typedef struct { int icon; char text[RUN_TEXT]; } dc_run_t;   /* icon < 0: text, may hold '\n' */

static blob_t blobs[MAX_BLOBS];
static int blob_count;
static uint8_t *sprite_file;
static hud_sprites_t spr;   /* hud_sprites.pak, parsed in place */
static int ready, tried;
static float squeeze = 1.0f;
static float next_z;
static int covered;   /* hud_game_cover: a menu is the top layer, no messages */
static int messages_early;   /* MSGFIRST: this frame's messages were drawn at the head of the translucent list (hud_game_messages_first) */

static uint32_t wphi_veh[WPN_MAX_VEHICLE_WEAPONS];         /* the vehicle guns' hud interfaces (weapon records WPN_TYPES..), HUD_NONE where the map has none */
static uint32_t wphi_for[WPN_TYPES];                     /* each weapon's hud interface (weapons.bin) */
static uint32_t wphi_empty = HUD_NONE;                   /* ui\hud\empty: hudg defaults.default_weapon_hud, a unit with no weapon */
static const char *fail_reason;
static uint32_t grhi_plasma_tag = HUD_NONE;   /* matg grenades[1].hud interface: ui\hud\plasma_flare */
static uint32_t unhi_tag = HUD_NONE, grhi_tag = HUD_NONE, digits_tag = HUD_NONE, hudg_tag = HUD_NONE;
static uint32_t sniper_bars_tag = HUD_NONE, sniper_caption_tag = HUD_NONE;   /* drawn as generated shapes / text, never uploaded (sniper_bars_draw, sniper_caption_draw) */
static int help_flash_on, help_flash_start;
static uint32_t help_text_tag = HUD_NONE;
static uint32_t custom_names_tag = HUD_NONE;   /* levels\<map>\custom_object_names (ustr): the scenario's custom names, a control's custom_device prompt */
static uint32_t hmt_level_tag = HUD_NONE, hmt_default_tag = HUD_NONE, items_tag = HUD_NONE, alt_text_tag = HUD_NONE, blip_tag = HUD_NONE;
static hud_state_t state;
static hud_weapon_state_t weapon_state;
static hud_unit_state_t unit_state;
static hud_sensor_t sensor;
static float sensor_prev[HUD_SENSOR_UNITS][3];
static int sensor_prev_tick = -1;
static hud_sensor_unit_t sensor_units[HUD_SENSOR_UNITS];
static int last_weapon = -2;
static float beat_shield = -1.0f;   /* hud_game_shield_beat: the shield (0..1) while the heartbeat should run, -1 off */
static int beat_on;
static hud_sound_t sounds;   /* play_hud_sounds: started flags, each loop's next re-trigger tick and channel */
static char help_name[40];
static int swap_remind;   /* swap_item names the weapon of remind_to_switch_weapons, not of swap_weapon */
static char skull_name[24];   /* #33: the skull on offer / in hand (hud_game_skull_prompt), empty none */
static int skull_drop_prompt;   /* 1: the prompt is the drop one */
static int swap_item = -1;   /* items string of the weapon the player may swap for (hud_game_swap_prompt), -1 none */
/* Halo: DCE DEPARTURE: OpenCE prints "<unknown>" (string index NONE) or the tag's "<need a string entry" placeholder where a prompt has no real word; the player gets the generic verb instead. */
#define PROMPT_FALLBACK "activate"
static int veh_prompt, veh_arg0 = -1, veh_arg1 = -1;   /* hud_game_vehicle_prompt: 0 none, 1 enter_vehicle, 2 exit_vehicle, 3 custom_device, 4 touch_device, 5 flip_vehicle, and the alternate icon text strings of its arguments */
static struct { char text[192]; int start, valid, announced; } log_lines[MAX_LOG];
static struct { int on, start, done; } saving;   /* F-SAVING-LINE (#9): the SAVING line, hud_game_saving; done -1 while the VMU write runs */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static char mp_state_text[96];   /* MULTIPLAYER: the game engine's state text (hud_set_state_text), hud_game_mp_state; MP ELF only */
#include "hud_item_own.h"
/* #551: an items string, the tag's or past it one of hud_item_own.h, as the units hud_string_get gives (one at a time: the caller reads it before the next). */
static int item_string(const uint8_t *b, uint32_t size, int index, const uint16_t **text, int *length) {
    static uint16_t units[48];
    const int own = index - HUD_ITEM_OWN;
    if (own < 0 || own >= 2 * (int)(sizeof(hud_item_own) / sizeof(hud_item_own[0]))) return hud_string_get(b, size, index, text, length);
    const char *s = hud_item_own[own >> 1][own & 1];
    int n = 0;
    while (s[n] && n < (int)(sizeof(units) / sizeof(units[0]))) { units[n] = (uint16_t)(unsigned char)s[n]; n++; }
    *text = units; *length = n;
    return 1;
}
#else
#define item_string hud_string_get
#endif
/* MSGDIAG: what the message layer did, kept for the VERBOSE row and printed to the serial line on a change (never per frame), so a real-hardware boot says whether a
 * message was queued, drawn or dropped and why. */
static struct {
    unsigned help_set, item_set, help_shown, item_shown, dropped;
    char last_help[40], last_shown[40], last_drop[40], last_item[48];
    unsigned last_text_chars, frame_chars, vtx_kb, vtx_total_kb, verts_left;
    int tags_missing;   /* bit per message tag that did not load: 1 level hmt, 2 default hmt, 4 items, 8 alternate icon text, 16 help screens */
} diag;

void hud_game_set_aspect(float s) { squeeze = s; }
void hud_game_set_margin(int level) { level = level < 0 ? 0 : level > 3 ? 3 : level; hud_layout_set_inset(level * 12, level * 9); }

static const uint8_t *tag_blob(void *user, uint32_t index, uint32_t *size) {
    (void)user;
    for (int i = 0; i < blob_count; i++)
        if (blobs[i].index == index) { if (size) *size = blobs[i].size; return blobs[i].data; }
    return NULL;
}

static uint32_t find_tag(const char cls[4], const char *name) {
    for (uint32_t i = 0; i < asset_tag_count(); i++) {
        const char *c = asset_tag_class(i), *n = asset_tag_name(i);
        if (c && n && !memcmp(c, cls, 4) && !strcmp(n, name)) return i;
    }
    return HUD_NONE;
}

/* Loads a tag blob and, for a weapon HUD, its parent chain. */
static void load_tag(const asset_pak *pak, uint32_t index, int weapon_chain) {
    while (index != HUD_NONE) {
        if (tag_blob(NULL, index, NULL)) return;
        if (blob_count >= MAX_BLOBS) { printf("HUD: tag %u not loaded: the %d blob slots are full\n", (unsigned)index, MAX_BLOBS); return; }
        const asset_entry *e = asset_pak_find(pak, index);
        uint8_t *data = e ? asset_pak_load(pak, e) : NULL;
        if (!data) {   /* MSGDIAG: never silent (a missing message tag draws no message and nothing else) */
            const char *n = asset_tag_name(index);
            printf("HUD: tag %u %s not loaded: %s\n", (unsigned)index, n ? n : "?", !e ? "not in tags.pak" : "read or allocation failed");
            return;
        }
        blobs[blob_count].index = index; blobs[blob_count].data = data; blobs[blob_count].size = e->size; blob_count++;
        if (!weapon_chain || e->size < sizeof(hud_wphi_t)) return;
        index = ((const hud_wphi_t *)data)->parent.index;
    }
}

static int load_sprites(void) {
    char path[64];
    snprintf(path, sizeof(path), "%s/hud_sprites.pak", map_root());
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    sprite_file = n > 0 ? malloc((size_t)n) : NULL;
    if (!sprite_file || fread(sprite_file, 1, (size_t)n, f) != (size_t)n) { fclose(f); return -1; }
    fclose(f);
    return hud_sprites_parse(sprite_file, (uint32_t)n, &spr);   /* checks the magic and that the tables fill the file */
}

static const sheet_t *sheet_for(uint32_t tag) {
    for (uint32_t i = 0; i < spr.sheet_count; i++)
        if (spr.sheets[i].tag == tag) return &spr.sheets[i];
    return NULL;
}

static int sprite_index(uint32_t bitmap, int sequence, int frame) {
    const sheet_t *sh = sheet_for(bitmap);
    if (!sh || sequence < 0 || (uint32_t)sequence >= sh->seq_count) return -1;
    const hud_spr_seq_t *q = &spr.seqs[sh->first_seq + (uint32_t)sequence];
    if (!q->count || frame < 0) return -1;
    return (int)(q->first + (uint32_t)frame % q->count);
}

static int frame_count(void *user, uint32_t bitmap, int sequence) {
    (void)user;
    const sheet_t *sh = sheet_for(bitmap);
    if (!sh || sequence < 0 || (uint32_t)sequence >= sh->seq_count) return 0;
    return (int)spr.seqs[sh->first_seq + (uint32_t)sequence].count;
}

static const meter_t *meter_for(int sprite) {
    for (uint32_t i = 0; i < spr.meter_count; i++)
        if ((int)spr.meters[i].sprite == sprite) return &spr.meters[i];
    return NULL;
}

static uint32_t lerp_rgb(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0xff000000u;
    for (int shift = 16; shift >= 0; shift -= 8) {
        float ca = (float)((a >> shift) & 255), cb = (float)((b >> shift) & 255);
        out |= (uint32_t)(shz_lerpf(ca, cb, t)) << shift;
    }
    return out;
}

/* One strip of four vertices under the polygon header already submitted (the TA keeps a header's state across strips: each strip
 * ends in its own EOL vertex). */
static void quad_verts(const float x[4], const float y[4], float u0, float v0, float u1, float v1, uint32_t argb_left, uint32_t argb_right) {
    /* Straight into the store queues (pvr_dr_target / pvr_dr_commit), oargb 0. A full bar is about 1260 pips of four vertices. Their cost was the colour work, not
     * the vertex send (PERF_NOTES Boot D, HUDSPLIT): hud_meter_pip_prepare unpacks a meter's colours once, and pip_cache resends an unchanged band with a new z only. */
    const float z = next_z;
    next_z += 0.01f;
    for (int k = 0; k < 4; k++) {   /* top left, top right, bottom left, bottom right */
        pvr_vertex_t *d = pvr_dr_target();
        d->flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        d->x = (shz_lerpf(320.0f, x[k], squeeze)) * hud_scale_x + hud_off;
        d->y = y[k] * hud_scale;
        d->z = z;
        d->u = (k & 1) ? u1 : u0;
        d->v = (k & 2) ? v1 : v0;
        d->argb = (k & 1) ? argb_right : argb_left;
        d->oargb = 0;
        pvr_dr_commit(d);
    }
}

static void quad(const pvr_poly_hdr_t *hdr, const float x[4], const float y[4], float u0, float v0, float u1, float v1,
                 uint32_t argb_left, uint32_t argb_right) {
    pvr_prim((void *)hdr, sizeof(*hdr));
    quad_verts(x, y, u0, v0, u1, v1, argb_left, argb_right);
}

/* OpenCE's meter blend (rasterizer_xbox_dynavobgeom.c:433-436): src * tint (1 - opacity, folded into the pip colour) + dst * src alpha,
 * so a lit pip dims what is behind it to `fade` and the background to 255 - empty alpha. Flat: the pip colour is the combiner's output. */
/* PERF_PLAN diagnosis (VERBOSE HUDSPLIT row): microseconds per section of hud_game_frame and in draw_pips, and the pips drawn, summed
 * since the last hud_game_profile read. Boot C/D: the HUD cost follows the lit pip count (3.8 ms full shield, 0.8 ms empty) but did not move
 * when the pip vertices went to the store queues, so the time is somewhere else in the pip path or the sections around it. */
static uint32_t prof_us[HUD_PROF_SLOTS], prof_pips;
static uint64_t prof_mark;
static void prof_lap(int slot) { uint64_t now = timer_us_gettime64(); prof_us[slot] += (uint32_t)(now - prof_mark); prof_mark = now; }
void hud_game_profile(uint32_t us[HUD_PROF_SLOTS], uint32_t *pips) {
    dce_memcpy(us, prof_us, sizeof(prof_us)); *pips = prof_pips;
    dce_memset(prof_us, 0, sizeof(prof_us)); prof_pips = 0;
}

static const pvr_poly_hdr_t *meter_header(void) {
    static pvr_poly_hdr_t header;
    static int built;
    if (!built) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.blend.src = PVR_BLEND_ONE;
        c.blend.dst = PVR_BLEND_SRCALPHA;
        pvr_poly_compile(&header, &c);
        built = 1;
    }
    return &header;
}

/* The pips of one meter with a threshold alpha in (above, up_to], as flat quads inside the sprite's screen quad (x, y: its corners),
 * each in its own combiner colour (hud_meter_pip_argb: gradient and flash by the pip's intensity, scaled by its coverage). */
/* Pip cache (PERF_NOTES 2026-10-19): a meter band's pips only change when its inputs do (value, colours, flash state, screen quad, aspect,
 * scale), which is rarely, but recomputing them was ~3 us a pip, 2.8 ms for a full shield and health bar. A band keeps its finished screen
 * corners and colours, keyed by every input; a frame with the same key resends them, only the z (the HUD's running draw order) is fresh. */
#define PIP_CACHE_SLOTS 8
typedef struct {
    const meter_t *mt; int above, up_to; float x[4], y[4], squeeze, scale, scale_x, off; hud_pip_colors_t colors;
} pip_key_t;
typedef struct { float x[4], y[4]; uint32_t argb; } pip_out_t;
static struct { pip_key_t key; pip_out_t *out; uint32_t count, cap, used; uint8_t valid; } pip_cache[PIP_CACHE_SLOTS];
static uint32_t pip_cache_clock;

static void pip_send(const pip_out_t *p) {
    const float z = next_z;
    next_z += 0.01f;
    for (int k = 0; k < 4; k++) {
        pvr_vertex_t *d = pvr_dr_target();
        d->flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        d->x = p->x[k]; d->y = p->y[k]; d->z = z;
        d->u = 0; d->v = 0;
        d->argb = p->argb; d->oargb = 0;
        pvr_dr_commit(d);
    }
}

/* A traced sprite's band (export_hud_sprites.py SHAPE_TAGS: the crosshairs) in the meter blend: src ONE + dst SRCALPHA, so the colour
 * is the tint times its alpha and the band's coverage, and the vertex alpha is what stays of the frame behind it. */
static uint32_t shape_argb(uint32_t argb, int coverage) {
    float a = (float)(argb >> 24) * (1.0f / 255.0f) * (float)coverage * (1.0f / 255.0f);
    uint32_t out = (uint32_t)((1.0f - a) * 255.0f + 0.5f) << 24;
    for (int shift = 16; shift >= 0; shift -= 8) out |= (uint32_t)((float)((argb >> shift) & 255) * a + 0.5f) << shift;
    return out;
}

/* shape: NULL for a meter (the bands from above to up_to, the meter's colours); else the tint of a traced sprite, every band drawn. */
static void draw_pips(const meter_t *mt, int above, int up_to, const float x[4], const float y[4], const hud_draw_t *d, const uint32_t *shape) {
    uint32_t first = 0, n = shape ? mt->count : hud_pip_range(&spr.pips[mt->first], mt->count, above, up_to, &first);   /* ascending alphas: a binary search */
    if (!n) return;
    uint64_t pip_t0 = timer_us_gettime64();
    prof_pips += n;
    pip_key_t key;
    dce_memset(&key, 0, sizeof(key));   /* padding too: the key is compared with memcmp */
    key.mt = mt; key.above = shape ? INT32_MIN : above; key.up_to = shape ? (int)*shape : up_to;   /* a shape keys on its tint */
    key.squeeze = squeeze; key.scale = hud_scale; key.scale_x = hud_scale_x; key.off = hud_off;
    dce_memcpy(key.x, x, sizeof(key.x)); dce_memcpy(key.y, y, sizeof(key.y));
    if (!shape) hud_meter_pip_prepare(d, &key.colors);   /* the meter's colours unpacked once, not per pip */
    const pvr_poly_hdr_t *hdr = meter_header();
    pvr_prim((void *)hdr, sizeof(*hdr));   /* one header for the whole range: a pip is just its four vertices */
    pip_cache_clock++;
    int slot = -1, oldest = 0;
    for (int s = 0; s < PIP_CACHE_SLOTS; s++) {
        if (pip_cache[s].valid && pip_cache[s].count == n && !memcmp(&pip_cache[s].key, &key, sizeof(key))) { slot = s; break; }
        if (pip_cache[s].used < pip_cache[oldest].used) oldest = s;
    }
    if (slot >= 0) {   /* same band as before: resend */
        pip_cache[slot].used = pip_cache_clock;
        for (uint32_t k = 0; k < n; k++) pip_send(&pip_cache[slot].out[k]);
        prof_us[HUD_PROF_PIPS] += (uint32_t)(timer_us_gettime64() - pip_t0);
        return;
    }
    pip_out_t *out = NULL;   /* rebuild into the least recently used slot (or straight out if it cannot grow) */
    if (pip_cache[oldest].cap < n) {
        pip_out_t *grown = realloc(pip_cache[oldest].out, n * sizeof(pip_out_t));
        if (grown) { pip_cache[oldest].out = grown; pip_cache[oldest].cap = n; }
    }
    if (pip_cache[oldest].cap >= n) out = pip_cache[oldest].out;
    pip_cache[oldest].valid = 0;
    for (uint32_t k = 0; k < n; k++) {
        const pip_t *p = &spr.pips[mt->first + first + k];
        float c[4] = { p->xl0, p->xr0, p->xl1, p->xr1 }, fy[4] = { p->y0, p->y0, p->y1, p->y1 };
        pip_out_t o;
        for (int i = 0; i < 4; i++) {   /* bilinear into the sprite's quad (top left, top right, bottom left, bottom right) */
            float tx = shz_lerpf(x[0], x[1], c[i]), bx = shz_lerpf(x[2], x[3], c[i]);
            float ty = shz_lerpf(y[0], y[1], c[i]), by = shz_lerpf(y[2], y[3], c[i]);
            float px = shz_lerpf(tx, bx, fy[i]), py = shz_lerpf(ty, by, fy[i]);
            o.x[i] = (shz_lerpf(320.0f, px, squeeze)) * hud_scale_x + hud_off;   /* quad_verts' screen mapping */
            o.y[i] = py * hud_scale;
        }
        o.argb = shape ? shape_argb(*shape, p->coverage) : hud_meter_pip_argb_prepared(&key.colors, p->alpha, p->coverage);
        if (out) out[k] = o;
        pip_send(&o);
    }
    if (out) {
        pip_cache[oldest].key = key;
        pip_cache[oldest].count = n;
        pip_cache[oldest].used = pip_cache_clock;
        pip_cache[oldest].valid = 1;
    }
    prof_us[HUD_PROF_PIPS] += (uint32_t)(timer_us_gettime64() - pip_t0);   /* inside the render sections too: a share of them, not extra */
}

/* The sniper's zoomed bars and its TARGET labels without their bitmaps (2026-10-27: 122 KB of VRAM on a30 / a50 / b40 / c40 / d20; docs/archive/feature/HUD.md
 * "Sniper scope bars and labels"). OpenCE draws them as wphi crosshair items (interface/hud_weapon.c crosshairs_draw :960, item loop :1013-1322): the bars are crosshair
 * [2], AIM, NOT_A_SPRITE (:1065, the bitmap is the item's sequence index, :1232-1234), NOT_ON_DEFAULT_ZOOM (:1048-1052), tint 0x78000000; the labels crosshair [5], a
 * sprite with FLASHES (:1080-1094: the flash colour only at an autoaim lock). The port keeps those gates and placements (hud_layout.c) and replaces the texels: the
 * shapes below are the bitmaps' own, measured in their original texels (64x256 tick bars, 128x8 lines, 8x128 stalk; the tint is black, so only the texel alpha
 * shows), drawn as flat alpha-blended quads at alpha = tint alpha x texel alpha. Dreamcast departure (VRAM): exact texel edges and the slab's white bevel are not
 * reproduced; the labels are the HUD's small font, not the bitmap's lettering. */
static const pvr_poly_hdr_t *blend_header(void);
static void sniper_rect(const float x[4], const float y[4], float w, float h, float tx0, float ty0, float tx1, float ty1, uint32_t argb) {
    float qx[4], qy[4];
    for (int i = 0; i < 4; i++) {   /* top left, top right, bottom left, bottom right (hud_quad) */
        const float u = ((i & 1) ? tx1 : tx0) / w, v = ((i & 2) ? ty1 : ty0) / h;
        qx[i] = shz_lerpf(x[0], x[1], u) + (x[2] - x[0]) * v;
        qy[i] = shz_lerpf(y[0], y[1], u) + (y[2] - y[0]) * v;
    }
    quad_verts(qx, qy, 0, 0, 0, 0, argb, argb);
}
static uint32_t sniper_alpha(uint32_t tint, unsigned texel_alpha) {
    return ((((tint >> 24) & 0xffu) * texel_alpha / 255u) << 24) | (tint & 0x00ffffffu);
}
static void sniper_bars_draw(const hud_draw_t *d, unsigned data_index) {
    unsigned w, h;
    if (!level_hud_size(d->bitmap, data_index, &w, &h)) return;
    float x[4], y[4];
    hud_quad(d, (float)w, (float)h, x, y);
    const uint32_t tint = hud_color_alpha(d->argb);
    if (((tint >> 24) & 0xffu) < 2u) return;
    pvr_prim((void *)blend_header(), sizeof(pvr_poly_hdr_t));
    const float W = (float)w, Hh = (float)h;
    if (data_index <= 1) {   /* the tick bars, 64 x 256: a slab cols 26..37 rows 36..219 with chamfered ends, 17 ticks 2 rows tall; d1 is d0 mirrored (ticks face out) */
        static const uint8_t ticks[17] = { 54, 64, 72, 82, 90, 100, 108, 118, 126, 136, 144, 154, 162, 172, 180, 190, 198 };
        const int m = data_index == 1;
        const float sx = W / 64.0f, sy = Hh / 256.0f;
        #define SX(c) (m ? (64.0f - (c)) * sx : (c) * sx)
        const uint32_t slab = sniper_alpha(tint, 136), tick = sniper_alpha(tint, 119);
        sniper_rect(x, y, W, Hh, m ? SX(38) : SX(26), 52 * sy, m ? SX(26) : SX(38), 204 * sy, slab);
        for (int e = 0; e < 2; e++) {   /* the chamfers: 16 rows each, two steps wide */
            const float y0 = e ? 204 : 36, y1 = e ? 220 : 52;
            sniper_rect(x, y, W, Hh, m ? SX(38) : SX(32), y0 * sy, m ? SX(32) : SX(38), y1 * sy, slab);
            sniper_rect(x, y, W, Hh, m ? SX(32) : SX(26), (e ? y0 : y0 + 8) * sy, m ? SX(26) : SX(32), (e ? y1 - 8 : y1) * sy, slab);
        }
        for (int t = 0; t < 17; t++)
            sniper_rect(x, y, W, Hh, m ? SX((t & 1) ? 62 : 56) : SX(50), ticks[t] * sy, m ? SX(50) : SX((t & 1) ? 62 : 56), (ticks[t] + 2) * sy, tick);
        #undef SX
    } else if (data_index <= 3) {   /* the side lines, 128 x 8: a bright 1 row line cols 0..91 on row 3 and a soft block cols 0..39 rows 1..5; d3 is d2 mirrored */
        const int m = data_index == 3;
        const float sx = W / 128.0f, sy = Hh / 8.0f;
        #define LX(c) (m ? (128.0f - (c)) * sx : (c) * sx)
        const uint32_t block = sniper_alpha(tint, 78), line = sniper_alpha(tint, 178);
        sniper_rect(x, y, W, Hh, m ? LX(40) : LX(0), 1 * sy, m ? LX(0) : LX(40), 3 * sy, block);
        sniper_rect(x, y, W, Hh, m ? LX(40) : LX(0), 4 * sy, m ? LX(0) : LX(40), 6 * sy, block);
        sniper_rect(x, y, W, Hh, m ? LX(92) : LX(0), 3 * sy, m ? LX(0) : LX(92), 4 * sy, line);
        #undef LX
    } else {   /* the stalk, 8 x 128: solid cols 1..5 rows 80..127, a faint col 3 rows 28..79 */
        const float sx = W / 8.0f, sy = Hh / 128.0f;
        sniper_rect(x, y, W, Hh, 1 * sx, 80 * sy, 6 * sx, 128 * sy, sniper_alpha(tint, 153));
        sniper_rect(x, y, W, Hh, 3 * sx, 28 * sy, 4 * sx, 80 * sy, sniper_alpha(tint, 19));
    }
}
static void sniper_caption_draw(const hud_draw_t *d) {
    const uint32_t c = hud_color_alpha(d->argb);
    if (((c >> 24) & 0xffu) < 8u) return;   /* the tag's off colour is alpha 1: nothing to see until the lock */
    float x[4], y[4];
    hud_quad(d, 128.0f, 32.0f, x, y);   /* sequence 0: the top 128 x 32 of the 128 x 128 bitmap */
    /* The bitmap's capitals sit on rows 0-9 and 15-24, the rows of the two zoomed numbers; the small font's capitals start 4 rows into its cell.
     * Its text ends at column 118: the labels end there too (our font is wider), so the gap to the numbers stays as in Halo CE in every language. */
    const char *distance = "TARGET DISTANCE:", *elevation = "TARGET ELEVATION:";
    const float right = x[0] + 118.0f;
    hud_small_text(right - hud_small_text_width(distance), y[0] - 4.0f, distance, c);   /* the tag's lock colour with its alpha (0x78): never brighter than OpenCE */
    hud_small_text(right - hud_small_text_width(elevation), y[0] + 11.0f, elevation, c);
}

/* hud_draw_bitmap_internal :1548 on the PVR. Colour alpha 0 in a tag means "unused" (docs/archive/feature/HUD.md). */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #530 dual wield: the left gun's block mirrors the right one's box across HUD_LEFT_BLOCK_AXIS (320: the screen middle), so it sits as far from the left edge as the right block from the right
 * edge, at the same height, its contents in the same order. sink_measure: a dry pass of the Halo CE block that only takes its box (min and max of its quads). */
#define HUD_LEFT_BLOCK_AXIS 320.0f
static float sink_min_x, sink_max_x, sink_min_y, sink_max_y;
static int sink_measure;
static int sink_log;                 /* the next measure pass prints its elements (FULL log, once a load) */
/* F-H2-GUN-ICONS, decided 2026-12-10: a Halo 2 gun has its own ammo block (h2_block below) in the place of the Halo CE block: a slanted box, the loaded count on the left, the reserve small beside it,
 * a thin divider, the gun's icon on the right (bitmaps.pak tag H2_GUN_ICONS_TAG, data index 0; 64 x 16 cells, 2 columns, cell = kind - WPN_CE_TYPES). Halo CE guns keep the Halo CE block. */
#define H2_GUN_ICONS_TAG 0x00F9FE00u
#define H2_GUN_ICON_CELLS 12
#endif
#if WPN_PC_KINDS == 2 && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static int pc_is_motion_panel_draw(const hud_draw_t *d) {
    if (d->corner != HUD_ANCHOR_BOTTOM_LEFT || d->has_point || d->sequence < 0)
        return 0;
    uint32_t usz = 0;
    const hud_unhi_t *u = (const hud_unhi_t *)tag_blob(NULL, unhi_tag, &usz);
    if (!u || usz < sizeof(*u))
        return 0;
    return (d->bitmap == u->motion.background.bitmap.index && d->sequence == u->motion.background.sequence) ||
           (d->bitmap == u->motion.foreground.bitmap.index && d->sequence == u->motion.foreground.sequence);
}

static const pvr_poly_hdr_t *pc_motion_sweeper_header(void) {
    static pvr_poly_hdr_t header;
    static int built;
    if (!built) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.shading = PVR_SHADE_GOURAUD;
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = PVR_BLEND_ONE;
        pvr_poly_compile(&header, &c);
        built = 1;
    }
    return &header;
}

static void pc_motion_sweeper_ring_strip(float cx, float cy, float r0, float r1, uint32_t argb0, uint32_t argb1,
                                         const float *cs, const float *sn, int segs) {
    const float z = next_z;
    next_z += 0.01f;
    for (int i = 0; i <= segs; i++) {
        const float px0 = cx + r0 * cs[i], py0 = cy + r0 * sn[i];
        const float px1 = cx + r1 * cs[i], py1 = cy + r1 * sn[i];
        pvr_vertex_t *d = pvr_dr_target();
        d->flags = PVR_CMD_VERTEX;
        d->x = (shz_lerpf(320.0f, px0, squeeze)) * hud_scale_x + hud_off;
        d->y = py0 * hud_scale;
        d->z = z;
        d->u = 0.0f; d->v = 0.0f;
        d->argb = argb0; d->oargb = 0;
        pvr_dr_commit(d);
        d = pvr_dr_target();
        d->flags = i == segs ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        d->x = (shz_lerpf(320.0f, px1, squeeze)) * hud_scale_x + hud_off;
        d->y = py1 * hud_scale;
        d->z = z;
        d->u = 0.0f; d->v = 0.0f;
        d->argb = argb1; d->oargb = 0;
        pvr_dr_commit(d);
    }
}

/* Exact OpenCE motion_sensor.c:786-803 + rasterizer_xbox_motion_sensor.c:453-590 blue radar sweep
 * ring (hud_sweeper * hud_sweeper_mask tinted RGB(117, 186, 255) = 0x75BAFF, 2.1s cycle, 0 B VRAM). */
static void pc_motion_sweeper_draw(int cx, int cy, int32_t now) {
    enum { SWEEP_SEGS = 32 };
    static float cs[SWEEP_SEGS + 1], sn[SWEEP_SEGS + 1];
    static int trig_ready;
    if (!trig_ready) {
        const float step = 6.2831853f / (float)SWEEP_SEGS;
        for (int i = 0; i < SWEEP_SEGS; i++) {
            float a = (float)i * step;
            cs[i] = shz_cosf(a);
            sn[i] = shz_sinf(a);
        }
        cs[SWEEP_SEGS] = cs[0];
        sn[SWEEP_SEGS] = sn[0];
        trig_ready = 1;
    }
    const float sweep_time = shz_wrapf((float)now * (1.0f / (float)HUD_TICKS), 0.0f, 2.1f);
    const float sweep_scale = sweep_time < 2.0375f ? 1.0f / ((sweep_time + 0.0625f) * 1.1f) : 0.4f;
    const float fcx = (float)cx + 1.0f * hud_size;
    const float fcy = (float)cy - 0.25f * hud_size;
    const float r_max = 40.5f * hud_size;
    const float inv_s = 1.0f / sweep_scale;
    const float r_in = 0.76f * inv_s * r_max;
    const float r_pk = 0.92f * inv_s * r_max;
    const float r_out = 0.98f * inv_s * r_max;
    if (r_in >= r_max) return;
    const float r_pk_c = r_pk < r_max ? r_pk : r_max;
    const float r_out_c = r_out < r_max ? r_out : r_max;
    const float mask = shz_saturatef((1.0f - r_pk_c / r_max) * (1.0f / 0.39f));
    const uint32_t alpha_pk = (uint32_t)(0.337f * mask * 255.0f + 0.5f);
    if (!alpha_pk) return;
    const uint32_t rgb = 0x0075BAFFu;
    const uint32_t argb_pk = (alpha_pk << 24) | rgb;
    const pvr_poly_hdr_t *hdr = pc_motion_sweeper_header();
    pvr_prim((void *)hdr, sizeof(*hdr));
    if (r_pk_c > r_in)
        pc_motion_sweeper_ring_strip(fcx, fcy, r_in, r_pk_c, rgb, argb_pk, cs, sn, SWEEP_SEGS);
    if (r_out_c > r_pk_c)
        pc_motion_sweeper_ring_strip(fcx, fcy, r_pk_c, r_out_c, argb_pk, rgb, cs, sn, SWEEP_SEGS);
}
#endif
static void sink_draw(void *user, const hud_draw_t *d) {
    (void)user;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#endif
    if (d->bitmap == sniper_bars_tag && d->sequence < 0) { sniper_bars_draw(d, (unsigned)(d->frame < 0 ? 0 : d->frame)); return; }
    if (d->bitmap == sniper_caption_tag) { sniper_caption_draw(d); return; }
    unsigned data_index, w, h;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    int sp = -1;
    if (d->sequence >= 0) {
        sp = sprite_index(d->bitmap, d->sequence, d->frame);
        if (sp < 0) return;
        data_index = spr.sprites[sp].bitmap;
        u0 = spr.sprites[sp].left; v0 = spr.sprites[sp].top; u1 = spr.sprites[sp].right; v1 = spr.sprites[sp].bottom;
    } else {
        data_index = (unsigned)(d->frame < 0 ? 0 : d->frame);
    }
    /* a meter is flat pips: only its bitmap's pixel size is needed, not an uploaded texture (a failed upload must not drop the meter).
     * So is a traced sprite (the crosshairs, docs/archive/feature/HUD.md "Crosshairs as shapes"): its bands, never its texture. */
    const meter_t *shape = !d->meter && sp >= 0 ? meter_for(sp) : NULL;
    const pvr_poly_hdr_t *hdr = NULL;
    if (d->meter || shape) {
        if (!level_hud_size(d->bitmap, data_index, &w, &h)) return;
    } else {
        hdr = level_hud_texture(d->bitmap, data_index, &w, &h);
        if (!hdr) return;
    }
    float x[4], y[4];
    hud_quad(d, (u1 - u0) * (float)w, (v1 - v0) * (float)h, x, y);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (sink_measure) {
        for (int i = 0; i < 4; i++) { if (x[i] < sink_min_x) sink_min_x = x[i]; if (x[i] > sink_max_x) sink_max_x = x[i]; if (y[i] < sink_min_y) sink_min_y = y[i]; if (y[i] > sink_max_y) sink_max_y = y[i]; }
        if (sink_log && serial_out_tier() >= SERIAL_FULL)   /* #530: once a load, every element of the block (finds the gun icon's bitmap and sequence) */
            printf("HUD BLOCK: bitmap 0x%08x seq %d frame %d meter %d box %.0f,%.0f-%.0f,%.0f\n", (unsigned)d->bitmap, (int)d->sequence, (int)d->frame, (int)d->meter, x[0], y[0], x[3], y[3]);
        return;
    }
#endif
    if (shape) {
        uint32_t tint = hud_color_alpha(d->argb);
#if WPN_PC_KINDS == 2 && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        extern int level_map_is_pc(void);
        if (level_map_is_pc() && (d->argb >> 24) == 0u) {
            /* Additive OpenCE PC shape: convert dim RGB with A=0 (e.g. "Reload" pulse fade)
             * into normalized translucent alpha so it fades smoothly instead of drawing black. */
            uint32_t r = (d->argb >> 16) & 0xffu, g = (d->argb >> 8) & 0xffu, b = d->argb & 0xffu;
            uint32_t m = r > g ? r : g;
            if (b > m) m = b;
            if (m == 0u) return;
            tint = (m << 24) | (((r * 255u) / m) << 16) | (((g * 255u) / m) << 8) | ((b * 255u) / m);
        }
#endif
        draw_pips(shape, 0, 0, x, y, d, &tint);
        return;
    }
    if (!d->meter) {
        uint32_t c = hud_color_alpha(d->argb);
        /* Dreamcast 565/TV readability: counter digits get a one-pixel dark shadow.
         * Keep the authored positions, colour and flashing; no extra texture. */
        uint32_t digits_size;
        const hud_digits_t *counter = (const hud_digits_t *)tag_blob(NULL, digits_tag, &digits_size);
        if (counter && digits_size >= sizeof(*counter) && d->bitmap == counter->bitmap.index) {
            float sx[4], sy[4];
            for (int i = 0; i < 4; i++) { sx[i] = x[i] + 1.0f; sy[i] = y[i] + 1.0f; }
            quad(hdr, sx, sy, u0, v0, u1, v1, 0xe0000000u, 0xe0000000u);
            c |= 0xff000000u;
        }
#if WPN_PC_KINDS == 2 && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (pc_is_motion_panel_draw(d)) {
            /* Exact OpenCE _shader_framebuffer_blend_function_alpha_multiply_add:
             * D3DBLEND_ONE, D3DBLEND_INVSRCALPHA (rasterizer_xbox.c:2170,2183),
             * matching h2hud_draw_tracker (src/hud_game.c:1022). */
            pvr_poly_hdr_t mh = *hdr;
            mh.mode2 &= ~(uint32_t)(PVR_TA_PM2_SRCBLEND_MASK | PVR_TA_PM2_DSTBLEND_MASK);
            mh.mode2 |= (uint32_t)PVR_BLEND_ONE << PVR_TA_PM2_SRCBLEND_SHIFT;
            mh.mode2 |= (uint32_t)PVR_BLEND_INVSRCALPHA << PVR_TA_PM2_DSTBLEND_SHIFT;
            quad(&mh, x, y, u0, v0, u1, v1, c, c);
            return;
        }
#endif
        quad(hdr, x, y, u0, v0, u1, v1, c, c);
        return;
    }
    /* meter: the texel intensity is the fill threshold (rasterizer_xbox_dynavobgeom.c:422); the PVR cannot test it per texel, so the
     * exporter's pip bands draw exactly the texels that pass: up to alpha_flash lit (gradient, flash), the rest the background */
    const meter_t *mt = meter_for(sp);
    if (!mt) {   /* no pip table: one piece, lit */
        if (d->alpha_lit > 0) quad(level_hud_flat(), x, y, 0, 0, 0, 0, lerp_rgb(d->argb_min, d->argb_max, 0.0f), lerp_rgb(d->argb_min, d->argb_max, 1.0f));
        return;
    }
    hud_meter_band_t bands[3];
    int count = hud_meter_bands(d, bands);
    for (int i = 0; i < count; i++) draw_pips(mt, bands[i].above, bands[i].up_to, x, y, d, NULL);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The Halo 2 ammo block (layout px, every offset times hud_size from the box's top right corner; x grows left as negative). The box is 126 x 19 with an 8 px slant, its bottom right corner
 * where the Halo CE block's box ends, so both sit at the same inset. Flat quads for the box (a stretched sprite would blur its 1 px edge), the Halo CE number digits at their own size. */
#define H2B_W 126.0f
#define H2B_H 19.0f
#define H2B_SLANT 8.0f
#define H2B_FILL 0x5A787878u
#define H2B_EDGE 0xAAFFFFFFu
#define H2B_LOADED_X (-112.0f)
#define H2B_LOADED_Y 1.0f
#define H2B_LOADED_ARGB 0xFFFFF0E6u
#define H2B_RESERVE_X (-88.0f)          /* 8 px further right with a 3 digit magazine */
#define H2B_RESERVE_Y 3.0f
#define H2B_RESERVE_SCALE 0.75f
#define H2B_RESERVE_ARGB 0xE62896FFu
#define H2B_DIVIDER_X (-62.0f)
#define H2B_DIVIDER_Y0 3.0f
#define H2B_DIVIDER_Y1 17.0f
#define H2B_DIVIDER_ARGB 0x96FFFFFFu
#define H2B_ICON_X (-66.0f)
#define H2B_ICON_Y 1.0f
#define H2B_ICON_ARGB 0xFF2896FFu
#define H2B_HOT_ARGB 0xFFFF5050u        /* a charge gun's percent above 85 % heat */
static const pvr_poly_hdr_t *flat_header(void) {
    static pvr_poly_hdr_t header;
    static int built;
    if (!built) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&header, &c);
        built = 1;
    }
    return &header;
}
static void h2_rect(float x0, float y0, float x1, float y1, uint32_t argb) {
    const float x[4] = { x0, x1, x0, x1 }, y[4] = { y0, y0, y1, y1 };
    quad(flat_header(), x, y, 0, 0, 0, 0, argb, argb);
}
/* Up to `count` digits of `value`, right aligned in the field whose top left is (x, y). */
static void h2_digits(const hud_sink_t *sk, float x, float y, int value, int count, float scale, uint32_t argb) {
    uint32_t size;
    const hud_digits_t *dg = (const hud_digits_t *)tag_blob(NULL, digits_tag, &size);
    if (!dg || size < sizeof(*dg) || dg->bitmap.index == HUD_NONE) return;
    const float advance = (float)dg->screen_width * scale;
    if (value < 0) value = 0;
    float cx = x + (float)(count - 1) * advance;
    for (int i = 0; i < count; i++) {
        if (i && !value) break;
        hud_draw_t d;
        dce_memset(&d, 0, sizeof(d));
        d.bitmap = dg->bitmap.index; d.sequence = 0; d.frame = value % 10; d.corner = HUD_ANCHOR_TOP_LEFT; d.has_point = 1;
        d.px = (int)cx; d.py = (int)y; d.scale = scale; d.argb = argb;
        sk->draw(sk->user, &d);
        cx -= advance; value /= 10;
    }
}
/* One Halo 2 gun's block, its box's top right corner at (right, top). A gun with no magazine (a charge gun) shows its battery percent in the loaded count's place and no reserve. */
static void h2_block(const hud_sink_t *sk, float right, float top, int kind, int mag, int mag_capacity, int reserve, float heat, float age, int overheated) {
    const float k = hud_size, bottom = top + H2B_H * k;
    {   /* the box: its fill, then its four edges */
        const float x[4] = { right - (H2B_W - H2B_SLANT) * k, right, right - H2B_W * k, right - H2B_SLANT * k }, y[4] = { top, top, bottom, bottom };
        quad(flat_header(), x, y, 0, 0, 0, 0, H2B_FILL, H2B_FILL);
        h2_rect(x[0], top, x[1], top + 1.0f, H2B_EDGE);
        h2_rect(x[2], bottom - 1.0f, x[3], bottom, H2B_EDGE);
        const float lx[4] = { x[0], x[0] + 1.0f, x[2], x[2] + 1.0f }, rx[4] = { x[1] - 1.0f, x[1], x[3] - 1.0f, x[3] };
        quad(flat_header(), lx, y, 0, 0, 0, 0, H2B_EDGE, H2B_EDGE);
        quad(flat_header(), rx, y, 0, 0, 0, 0, H2B_EDGE, H2B_EDGE);
    }
    if (mag_capacity > 0) {
        const int wide = mag_capacity >= 100;
        h2_digits(sk, right + H2B_LOADED_X * k, top + H2B_LOADED_Y * k, mag, wide ? 3 : 2, k, H2B_LOADED_ARGB);
        h2_digits(sk, right + (H2B_RESERVE_X + (wide ? 8.0f : 0.0f)) * k, top + H2B_RESERVE_Y * k, reserve, reserve >= 100 ? 3 : 2, k * H2B_RESERVE_SCALE, H2B_RESERVE_ARGB);
    } else {
        const int percent = (int)((1.0f - shz_saturatef(age)) * 100.0f + 0.5f);
        h2_digits(sk, right + H2B_LOADED_X * k, top + H2B_LOADED_Y * k, percent, 3, k, overheated || heat > 0.85f ? H2B_HOT_ARGB : H2B_LOADED_ARGB);
    }
    h2_rect(right + H2B_DIVIDER_X * k, top + H2B_DIVIDER_Y0 * k, right + (H2B_DIVIDER_X + 1.0f) * k, top + H2B_DIVIDER_Y1 * k, H2B_DIVIDER_ARGB);
    const int i = kind - WPN_CE_TYPES;
    unsigned w, h;
    const pvr_poly_hdr_t *hdr = i >= 0 && i < H2_GUN_ICON_CELLS ? level_hud_texture(H2_GUN_ICONS_TAG, 0, &w, &h) : NULL;
    if (hdr) {
        const float u0 = (float)(i % 2) * 0.5f, v0 = (float)(i / 2) * 0.125f, ix = right + H2B_ICON_X * k, iy = top + H2B_ICON_Y * k;
        const float x[4] = { ix, ix + 64.0f * k, ix, ix + 64.0f * k }, y[4] = { iy, iy, iy + 16.0f * k, iy + 16.0f * k };
        quad(hdr, x, y, u0, v0, u0 + 0.5f, v0 + 0.125f, H2B_ICON_ARGB, H2B_ICON_ARGB);
    }
}
/* One block's box (a dry pass of its quads): 0 when it draws nothing. */
static int block_box(hud_state_t *st, const hud_sink_t *sk, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now, uint32_t digits) {
    sink_measure = 1; sink_min_x = sink_min_y = 1e9f; sink_max_x = sink_max_y = -1e9f;
    hud_weapon_render(st, sk, wphi, ws, now, digits);
    sink_measure = 0; sink_log = 0;
    return sink_max_x > sink_min_x;
}

/* Halo 2 shield meter and motion tracker on a Halo 2 arena, in place of the Halo CE unit HUD.
 * <folder>/h2hud.pak holds a few widgets and a 4 bit coverage atlas tinted by the vertex colour;
 * the tracker picture comes from the arena's bitmaps (H2HUD_TRACKER_TAG). Each widget sits at
 * the bottom left corner plus its offset, one texel a pixel times HUD SIZE. */
#define H2HUD_TRACKER_TAG 0x00F9FC00u   /* tools/assets/h2_hud.py TRACKER_TAG */
#define H2HUD_PAL_BANK 29               /* hud.c HUD_PAL_BANK: the linear coverage ramp */
#define H2HUD_VERSION 1
#define H2HUD_MAX_WIDGETS 8
#define H2HUD_MAX_COLUMNS 128
#define H2HUD_PAK_MAX (16u * 1024u)
#define H2HUD_ANCHOR_BOTTOM_LEFT 2
#define H2HUD_SHIELD_LEVELS 5           /* shield plus four overshield levels */
#define H2HUD_FULL 255                  /* a column's threshold scale */
#define H2_TEXTURE_MIN 8                /* PVR texture side, texels */
#define H2_TEXTURE_MAX 1024
#define H2_SECTION_ALIGN 32u            /* PVR-DMA source alignment */
#define H2_PATH_MAX 96
#define H2_ALPHA_SHIFT 24               /* ARGB8888 channels */
#define H2_OPAQUE 0xFF000000u
#define H2_CHANNEL_BITS 8
#define H2_CHANNEL_MAX 255u
#define H2_ARGB_BITS 32
#define H2_BYTES_PER_KB 1024
#define H2_STATE_ALIGN 32              /* KOS writes the poly headers by movca.l */

enum {
    H2HUD_SHIELD = 1,
    H2HUD_DEPLETED = 2,
    H2HUD_TRACKER = 3,
};

enum {
    H2HUD_FROM_ATLAS = 0,
    H2HUD_FROM_TEXTURE = 1,
};

/* unit state bits of a widget's YES / NO masks */
enum {
    H2U_DEFAULT = 0x1,
    H2U_SINGLE = 0x10,
    H2U_DUAL = 0x20,
    H2U_UNZOOMED = 0x40,
    H2U_ZOOM1 = 0x80,
    H2U_ZOOM2 = 0x100,
    H2U_SENSOR = 0x800,
    H2U_SHIELD = 0x1000,
};

/* tools/assets/h2_hud.py HEADER, read in place (the buffer is 32 byte aligned) */
typedef struct {
    char magic[4];
    uint16_t version;
    uint16_t count;
    uint16_t atlas_w;
    uint16_t atlas_h;
    uint32_t atlas_at;
    uint32_t atlas_bytes;
} h2hud_header_t;
_Static_assert(sizeof(h2hud_header_t) == 20, "tools/assets/h2_hud.py HEADER");

/* tools/assets/h2_hud.py WIDGET */
typedef struct {
    uint8_t kind;
    uint8_t source;      /* H2HUD_FROM_* */
    uint16_t data;       /* the tracker's sequence */
    uint16_t yes;
    uint16_t no;
    int16_t x;
    int16_t y;
    uint8_t anchor;
    uint8_t pad0;
    uint16_t pad1;
    uint16_t w;
    uint16_t h;
    uint16_t ax;         /* place in the atlas */
    uint16_t ay;
    uint32_t argb;
    uint32_t dim;
    uint32_t columns;    /* file offset of the shield's per column thresholds, 0 none */
} h2hud_widget_t;
_Static_assert(sizeof(h2hud_widget_t) == 36, "tools/assets/h2_hud.py WIDGET");

typedef struct {
    float u0;
    float v0;
    float u1;
    float v1;
} h2hud_uv_t;

static struct h2hud_state {
    int on;
    int tracker_drawn;   /* the tracker drawn this frame, and its centre: the blips' place */
    int cx;
    int cy;
    unsigned count;
    unsigned skipped;
    h2hud_widget_t w[H2HUD_MAX_WIDGETS];
    h2hud_uv_t uv[H2HUD_MAX_WIDGETS];
    uint8_t columns[H2HUD_MAX_WIDGETS][H2HUD_MAX_COLUMNS];
    float du;            /* one atlas texel in u */
    unsigned tracker_tw; /* the tracker texture's size its UVs were made for */
    unsigned tracker_th;
    h2hud_uv_t tracker_uv;
    pvr_ptr_t mem;
    pvr_poly_hdr_t hdr;
} h2hud __attribute__((aligned(H2_STATE_ALIGN)));
_Static_assert(sizeof(h2hud) % H2_STATE_ALIGN == 0, "shz_memset8 clears it");

/* overshield colours, one per shield level above the first */
static const uint32_t h2hud_over[H2HUD_SHIELD_LEVELS] = {
    0x000000u,
    0xFF0000u,
    0x00FF00u,
    0xFFFF00u,
    0x7F00FFu,
};

static void h2hud_release(void) {
    if (h2hud.mem)
        pvr_mem_free(h2hud.mem);
    shz_memset8(&h2hud, 0, sizeof(h2hud));
}

/* a texture side PVR takes: a power of two from H2_TEXTURE_MIN to max */
static int h2_pow2(unsigned v, unsigned max) {
    return v >= H2_TEXTURE_MIN && v <= max && !(v & (v - 1));
}

static uint32_t h2_4bpp_bytes(unsigned w, unsigned h) {
    return (uint32_t)w * h / 2u;
}

/* bytes [at, at + len) lie inside a file of size bytes; no sum that can wrap */
static int h2_span_ok(uint32_t at, uint32_t len, uint32_t size) {
    return at <= size && len <= size - at;
}

/* a pak file read whole into a 32 byte aligned buffer, the PVR-DMA source */
typedef struct {
    uint8_t *buf;            /* NULL when not read */
    uint32_t size;
    const char *why;         /* why not read */
} h2_pak_t;

/* the file's size, -1 when a seek fails */
static long h2_file_size(FILE *f) {
    if (fseek(f, 0, SEEK_END))
        return -1;
    const long n = ftell(f);
    if (fseek(f, 0, SEEK_SET))
        return -1;
    return n;
}

static void h2_read_open(h2_pak_t *pak, FILE *f, uint32_t min, uint32_t max) {
    const long n = h2_file_size(f);
    if (n < 0) {
        pak->why = "seek";
        return;
    }
    if (n < (long)min || (unsigned long)n > max) {
        pak->why = "size";
        return;
    }
    uint8_t *buf = memalign(SH4DER_PVRX_DMA_UNIT, (size_t)n);
    if (!buf) {
        pak->why = "RAM";
        return;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        pak->why = "read";
        return;
    }
    pak->buf = buf;
    pak->size = (uint32_t)n;
}

/* <folder>/<stem><id>.pak, its size in [min, max] */
static h2_pak_t h2_read_pak(const char *stem, const char *id, uint32_t min, uint32_t max) {
    h2_pak_t pak = { .buf = NULL, .size = 0, .why = "missing" };
    char path[H2_PATH_MAX];
    const int len = snprintf(path, sizeof(path), "%s/%s%s.pak", map_root(), stem, id);
    if (len < 0 || len >= (int)sizeof(path)) {
        pak.why = "path";
        return pak;
    }
    FILE *f = fopen(path, "rb");
    if (!f)
        return pak;
    h2_read_open(&pak, f, min, max);
    fclose(f);
    return pak;
}

static const char *h2hud_check_header(const h2hud_header_t *hd, uint32_t size) {
    const uint32_t widget_bytes = sizeof(h2hud_widget_t) * hd->count;
    if (strncmp(hd->magic, "H2HD", sizeof(hd->magic)) || hd->version != H2HUD_VERSION)
        return "magic";
    if (!hd->count || hd->count > H2HUD_MAX_WIDGETS)
        return "widgets";
    if (!h2_span_ok(sizeof(*hd), widget_bytes, size))
        return "widgets";
    if (!h2_pow2(hd->atlas_w, H2_TEXTURE_MAX) || !h2_pow2(hd->atlas_h, hd->atlas_w))
        return "atlas";
    if (hd->atlas_bytes != h2_4bpp_bytes(hd->atlas_w, hd->atlas_h))
        return "atlas";
    if (hd->atlas_at % H2_SECTION_ALIGN || !h2_span_ok(hd->atlas_at, hd->atlas_bytes, size))
        return "atlas";
    return NULL;
}

/* copies the widgets and their thresholds out of the file, and makes their atlas UVs */
static const char *h2hud_take_widgets(const uint8_t *buf, const h2hud_header_t *hd, uint32_t size) {
    const float du = shz_invf((float)hd->atlas_w);   /* once at load */
    const float dv = shz_invf((float)hd->atlas_h);
    shz_memcpy4(h2hud.w, buf + sizeof(*hd), sizeof(h2hud_widget_t) * hd->count);
    for (unsigned i = 0; i < hd->count; i++) {
        const h2hud_widget_t *w = &h2hud.w[i];
        if (w->kind == H2HUD_SHIELD && !w->columns)
            return "columns";
        if (w->columns) {
            if (w->w > H2HUD_MAX_COLUMNS || !h2_span_ok(w->columns, w->w, size))
                return "columns";
            shz_memcpy1(h2hud.columns[i], buf + w->columns, w->w);   /* bytes, no alignment */
        }
        if (w->source != H2HUD_FROM_ATLAS)
            continue;
        if (w->ax + w->w > hd->atlas_w || w->ay + w->h > hd->atlas_h)
            return "atlas place";
        h2hud.uv[i].u0 = (float)w->ax * du;
        h2hud.uv[i].v0 = (float)w->ay * dv;
        h2hud.uv[i].u1 = (float)(w->ax + w->w) * du;
        h2hud.uv[i].v1 = (float)(w->ay + w->h) * dv;
    }
    h2hud.du = du;
    return NULL;
}

/* RAM to video memory by vram_copy, between scenes: the loads (src 32 byte aligned,
 * bytes a multiple of 32). 0 copied, -1 not. */
static int h2_upload_now(pvr_ptr_t vram, const void *src, uint32_t bytes) {
    if (vram_copy(vram, src, bytes) != VRAM_COPY_DONE)
        return -1;
    return 0;
}

static void h2hud_compile(unsigned w, unsigned h) {
    pvr_poly_cxt_t c;
    const int format = PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(H2HUD_PAL_BANK)
                     | PVR_TXRFMT_TWIDDLED;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, format, w, h, h2hud.mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&h2hud.hdr, &c);
}

static const char *h2hud_take_vram(const uint8_t *buf, const h2hud_header_t *hd) {
    h2hud.mem = pvr_mem_malloc(hd->atlas_bytes);
    if (!h2hud.mem)
        return "VRAM";
    if (h2_upload_now(h2hud.mem, buf + hd->atlas_at, hd->atlas_bytes) < 0)
        return "upload";
    return NULL;
}

static void h2hud_load(void) {
    h2hud_release();
    const map_mp_t *mm = map_mp(map_current());
    if (!mm || !strcmp(mm->folder, mm->info.id))
        return;   /* a Halo CE map: its own HUD */
    const h2_pak_t pak = h2_read_pak("h2hud", "", sizeof(h2hud_header_t), H2HUD_PAK_MAX);
    if (!pak.buf) {
        printf("H2HUD: h2hud.pak not read (%s), the Halo CE HUD\n", pak.why);
        return;
    }
    uint8_t *buf = pak.buf;
    const h2hud_header_t *hd = (const h2hud_header_t *)buf;
    const char *why = h2hud_check_header(hd, pak.size);
    if (!why)
        why = h2hud_take_widgets(buf, hd, pak.size);
    if (!why)
        why = h2hud_take_vram(buf, hd);
    if (why) {
        printf("H2HUD: h2hud.pak not used (%s), the Halo CE HUD\n", why);
        free(buf);
        h2hud_release();
        return;
    }
    h2hud_compile(hd->atlas_w, hd->atlas_h);
    h2hud.count = hd->count;
    h2hud.on = 1;
    printf("H2HUD: %u widgets, atlas %u x %u %lu B VRAM, VRAM %lu KB free\n",
           (unsigned)hd->count, (unsigned)hd->atlas_w, (unsigned)hd->atlas_h,
           (unsigned long)hd->atlas_bytes, (unsigned long)(pvr_mem_available() / H2_BYTES_PER_KB));
    free(buf);
}

/* A Halo CE unit HUD panel (background, shield, health, motion sensor): not kept on a Halo 2
 * arena, whose unit HUD is the Halo 2 one. */
static int h2hud_ce_unit_sprite(uint32_t tag, uint32_t sequence) {
    uint32_t size;
    if (!h2hud.on)
        return 0;
    const hud_unhi_t *u = (const hud_unhi_t *)tag_blob(NULL, unhi_tag, &size);
    if (!u || size < sizeof(*u))
        return 0;
    const hud_static_t *panels[] = {
        &u->background,
        &u->shield.background,
        &u->health.background,
        &u->motion.background,
        &u->motion.foreground,
    };
    for (unsigned i = 0; i < sizeof(panels) / sizeof(panels[0]); i++) {
        const hud_static_t *p = panels[i];
        if (p->bitmap.index == tag && p->sequence >= 0 && (uint32_t)p->sequence == sequence)
            return 1;
    }
    return 0;
}

static unsigned h2hud_zoom_bits(int zoom_level) {
    if (zoom_level < 0)
        return H2U_UNZOOMED;
    if (zoom_level == 0)
        return H2U_ZOOM1;
    return H2U_ZOOM2;
}

static unsigned h2hud_unit_bits(const hud_frame_t *f) {
    unsigned b = H2U_DEFAULT | H2U_SHIELD;   /* every match player has a shield */
    b |= h2hud_zoom_bits(f->zoom_level);
    b |= f->off_active ? H2U_DUAL : H2U_SINGLE;
    if (f->motion_sensor)
        b |= H2U_SENSOR;
    return b;
}

/* columns [c0, c1) of an atlas widget at (x, y), under the atlas header already sent */
static void h2hud_columns(int i, float x, float y, int c0, int c1, uint32_t argb) {
    const h2hud_widget_t *w = &h2hud.w[i];
    const h2hud_uv_t *uv = &h2hud.uv[i];
    const float k = hud_size;
    const float l = shz_fmaf((float)c0, k, x);
    const float r = shz_fmaf((float)c1, k, x);
    const float b = shz_fmaf((float)w->h, k, y);
    const float sx[4] = { l, r, l, r };
    const float sy[4] = { y, y, b, b };
    const float u0 = shz_fmaf((float)c0, h2hud.du, uv->u0);
    const float u1 = shz_fmaf((float)c1, h2hud.du, uv->u0);
    quad_verts(sx, sy, u0, uv->v0, u1, uv->v1, argb, argb);
}

/* The run of columns from start whose thresholds lie on the same side of cut: its end in *end,
 * and 1 when it is lit (threshold at or under cut). A shield or heat meter draws one quad a run. */
static int h2_column_run(const uint8_t *col, int count, int start, int cut, int *end) {
    const int lit = col[start] <= cut;
    int c = start + 1;
    while (c < count && (col[c] <= cut) == lit)
        c++;
    *end = c;
    return lit;
}

static void h2hud_shield(int i, float x, float y, float fill, uint32_t lit, uint32_t unlit) {
    const h2hud_widget_t *w = &h2hud.w[i];
    const uint8_t *col = h2hud.columns[i];
    const int cut = (int)shz_fmaf(shz_saturatef(fill), (float)H2HUD_FULL, 0.5f);
    for (int start = 0; start < w->w;) {
        int end;
        const uint32_t argb = h2_column_run(col, w->w, start, cut, &end) ? lit : unlit;
        if (argb >> H2_ALPHA_SHIFT)
            h2hud_columns(i, x, y, start, end, argb);
        start = end;
    }
}

static void h2hud_draw_shield(int i, float x, float y, float shield) {
    const h2hud_widget_t *w = &h2hud.w[i];
    pvr_prim((void *)&h2hud.hdr, sizeof(h2hud.hdr));
    h2hud_shield(i, x, y, shield, w->argb, w->dim);
    for (int level = 1; level < H2HUD_SHIELD_LEVELS && shield > (float)level; level++)
        h2hud_shield(i, x, y, shield - (float)level, H2_OPAQUE | h2hud_over[level], 0);
}

static void h2hud_draw_depleted(int i, float x, float y) {
    pvr_prim((void *)&h2hud.hdr, sizeof(h2hud.hdr));
    h2hud_columns(i, x, y, 0, h2hud.w[i].w, h2hud.w[i].argb);
}

/* the tracker's UVs, made once for the texture size the cache reports */
static const h2hud_uv_t *h2hud_tracker_uv(const h2hud_widget_t *w, unsigned tw, unsigned th) {
    if (tw != h2hud.tracker_tw || th != h2hud.tracker_th) {
        h2hud.tracker_tw = tw;
        h2hud.tracker_th = th;
        h2hud.tracker_uv.u1 = shz_divf((float)w->w, (float)tw);
        h2hud.tracker_uv.v1 = shz_divf((float)w->h, (float)th);
    }
    return &h2hud.tracker_uv;
}

static void h2hud_draw_tracker(const h2hud_widget_t *w, float x, float y) {
    unsigned tw;
    unsigned th;
    const pvr_poly_hdr_t *t = level_hud_texture(H2HUD_TRACKER_TAG, w->data, &tw, &th);
    if (!t || !tw || !th)
        return;
    const h2hud_uv_t *uv = h2hud_tracker_uv(w, tw, th);
    pvr_poly_hdr_t h = *t;   /* premultiplied: src ONE, dst 1 - src alpha */
    h.mode2 &= ~(uint32_t)(PVR_TA_PM2_SRCBLEND_MASK | PVR_TA_PM2_DSTBLEND_MASK);
    h.mode2 |= (uint32_t)PVR_BLEND_ONE << PVR_TA_PM2_SRCBLEND_SHIFT;
    h.mode2 |= (uint32_t)PVR_BLEND_INVSRCALPHA << PVR_TA_PM2_DSTBLEND_SHIFT;
    const float k = hud_size;
    const float r = shz_fmaf((float)w->w, k, x);
    const float b = shz_fmaf((float)w->h, k, y);
    const float sx[4] = { x, r, x, r };
    const float sy[4] = { y, y, b, b };
    quad(&h, sx, sy, 0.0f, 0.0f, uv->u1, uv->v1, w->argb, w->argb);
    h2hud.tracker_drawn = 1;
    h2hud.cx = (int)shz_lerpf(x, r, 0.5f);
    h2hud.cy = (int)shz_lerpf(y, b, 0.5f);
}

static int h2hud_hidden(const hud_frame_t *f, const h2hud_widget_t *w) {
    if (w->kind == H2HUD_TRACKER)
        return (f->hide & HUD_PIECE_MOTION) != 0;
    return (f->hide & HUD_PIECE_SHIELD) != 0;
}

static void h2hud_draw(const hud_frame_t *f) {
    h2hud.tracker_drawn = 0;
    hud_large_header();   /* the coverage palette in the entry format in use */
    const unsigned bits = h2hud_unit_bits(f);
    for (unsigned i = 0; i < h2hud.count; i++) {
        const h2hud_widget_t *w = &h2hud.w[i];
        if (!(w->yes & bits) || (w->no & bits))
            continue;
        if (w->anchor != H2HUD_ANCHOR_BOTTOM_LEFT || h2hud_hidden(f, w))
            continue;
        int px;
        int py;
        /* the Halo 2 offset's y grows down, the corner's up */
        hud_calculate_point(HUD_ANCHOR_BOTTOM_LEFT, w->x, -w->y, &px, &py);
        const float x = (float)px;
        const float y = (float)py;
        if (w->kind == H2HUD_SHIELD)
            h2hud_draw_shield((int)i, x, y, f->shield);
        else if (w->kind == H2HUD_DEPLETED && f->shield <= 0.0f)
            h2hud_draw_depleted((int)i, x, y);
        else if (w->kind == H2HUD_TRACKER && w->source == H2HUD_FROM_TEXTURE)
            h2hud_draw_tracker(w, x, y);
    }
}

/* Each Halo 2 gun's own HUD on a Halo 2 arena: crosshair, ammo backdrop and icon, bullet or heat
 * meter, ammo number, and the carried second gun's backpack icon. <folder>/h2guns_<arena>.pak
 * (tools/assets/h2_hud_guns.py) stays in RAM and is read in place. Video memory holds a shared
 * page (digits, backpack icons) and H2GUNS_SLOTS slots; a gun's block of pictures is copied
 * into a free slot when a hand takes the gun up. No file: the Halo CE crosshair and ammo block. */
#define H2GUNS_VERSION 3
#define H2GUNS_PAK_MAX (160u * 1024u)
#define H2GUNS_GUNS 12              /* tools/assets/mp_h2_guns.py GUNS */
#define H2GUNS_SLOTS 3              /* right hand, left hand, one spare */
#define H2GUNS_SLOT_MAX (16u * 1024u)   /* tools/assets/h2_hud_guns.py SLOT_MAX: 256 x 128 */
#define H2GUNS_IN_FLIGHT 2          /* frames the PVR may still read: double-buffered vertices */
#define H2GUNS_UPLOAD_FRAMES 4      /* a hand waits this long for its block, then the CE HUD */
#define H2GUNS_RETRY_FRAMES 30      /* no new upload this long after one failed */
#define H2GUNS_DIGIT_GLYPHS 10
#define H2GUNS_PAL_FORMAT_MASK 3u   /* PVR_PALETTE_CFG: the entry format */
#define H2GUNS_NO_TABLE 0xFFFFu
#define H2GUNS_NO_BLOCK 0xFFu
#define H2GUNS_PAL_BANK 28          /* a free 4 bit bank in a level, beside hud.c's bank 29 */
#define H2GUNS_PAL_ENTRIES 16
#define H2GUNS_BASELINE 16          /* px from the number widget's point down to the baseline */
#define H2GUNS_NUMBER_MAX 9999
#define H2GUNS_NUMBER_DIGITS 4
#define H2GUNS_FULL 255             /* a meter's threshold scale */
#define H2GUNS_PERCENT 100
#define H2GUNS_RADIX 10u
#define H2GUNS_HALVES 2             /* a meter fill counts in half steps to round */
#define H2GUNS_CENTRE_X (HUD_WIDTH / 2)
#define H2GUNS_CENTRE_Y (HUD_HEIGHT / 2)

enum {
    H2G_PIECE = 1,
    H2G_METER = 2,
    H2G_HEAT = 3,
    H2G_NUMBER = 4,
};

enum {
    H2G_ADD = 1,
    H2G_FLASH_AIM = 2,
    H2G_FUSED = 8,
};

/* a page's three polygon headers */
enum {
    H2G_MODE_BLEND = 0,     /* coverage ramp, blended */
    H2G_MODE_ADD = 1,       /* coverage ramp, added */
    H2G_MODE_BACKDROP = 2,  /* backdrop palette, premultiplied */
    H2G_MODES = 3,
};

enum {
    H2G_SHARED = 0,
    H2G_BLOCK = 1,
};

enum {
    H2G_ANCHOR_TOP_RIGHT = 0,
    H2G_ANCHOR_TOP_LEFT = 1,
    H2G_ANCHOR_CENTRE = 4,
};

enum {
    H2G_IN_CLIP = 0x30,
    H2G_IN_BATTERY = 0x32,
    H2G_IN_BATTERY_FRACTION = 0x38,
};

/* weapon state bits */
enum {
    H2W_PRIMARY = 0x1,
    H2W_SECONDARY = 0x2,
    H2W_BACKPACK = 0x4,
    H2W_OVERHEATED = 0x40,
    H2W_EMPTY = 0x80,
};

/* game engine state bits */
enum {
    H2E_FFA = 0x4,
    H2E_TEAM = 0x8,
};

/* the hands, as h2guns_draw reports them drawn */
enum {
    H2GUNS_RIGHT = 0,
    H2GUNS_LEFT = 1,
    H2GUNS_HANDS = 2,
};

enum {
    H2GUNS_DREW_RIGHT = 1 << H2GUNS_RIGHT,
    H2GUNS_DREW_LEFT = 1 << H2GUNS_LEFT,
};

/* the four state masks of a widget */
enum {
    H2G_STATE_UNIT = 0,
    H2G_STATE_EXTRA = 1,
    H2G_STATE_WEAPON = 2,
    H2G_STATE_ENGINE = 3,
    H2G_STATES = 4,
};

/* The file's rows (tools/assets/h2_hud_guns.py), read in place: the buffer is 32 byte aligned and
 * every section starts on a 32 byte boundary, checked at load. */
typedef struct {
    char magic[4];
    uint16_t version;
    uint16_t widget_count;
    uint16_t shared_w;
    uint16_t shared_h;
    uint16_t block_count;
    uint16_t pad;
    uint32_t slot_bytes;     /* the largest block */
    uint32_t guns_at;
    uint32_t blocks_at;
    uint32_t widgets_at;
    uint32_t digits_at;
    uint32_t tables_at;
    uint32_t shared_at;
    uint32_t palette[H2GUNS_PAL_ENTRIES];   /* backdrop palette, ARGB8888 premultiplied */
} h2guns_header_t;
_Static_assert(sizeof(h2guns_header_t) == 108, "tools/assets/h2_hud_guns.py HEADER");

typedef struct {
    uint16_t first;          /* the gun's widgets: one run */
    uint16_t count;
    uint8_t block;           /* H2GUNS_NO_BLOCK: none */
    uint8_t pad[3];
} h2guns_gun_t;
_Static_assert(sizeof(h2guns_gun_t) == 8, "tools/assets/h2_hud_guns.py GUN");

typedef struct {
    uint16_t w;
    uint16_t h;
    uint32_t at;
} h2guns_block_t;
_Static_assert(sizeof(h2guns_block_t) == 8, "tools/assets/h2_hud_guns.py BLOCK");

typedef struct {
    uint8_t kind;            /* H2G_PIECE .. H2G_NUMBER */
    uint8_t input;
    uint8_t flags;           /* H2G_ADD, H2G_FLASH_AIM, H2G_FUSED */
    uint8_t anchor;
    uint8_t page;            /* H2G_SHARED or H2G_BLOCK */
    uint8_t pad0;
    uint16_t table;          /* offset in the tables, H2GUNS_NO_TABLE none */
    uint16_t yes[H2G_STATES];
    uint16_t no[H2G_STATES];
    int16_t x;               /* screen offset from the anchor to the top left (number: centre) */
    int16_t y;
    uint16_t w;              /* texels */
    uint16_t h;
    float u0;
    float v0;
    float u1;
    float v1;
    uint32_t argb;           /* lit */
    uint32_t other;          /* unlit, or the aim assist colour */
    uint32_t empty;          /* heat meter, unfilled */
    uint32_t pad1;
} h2guns_widget_t;
_Static_assert(sizeof(h2guns_widget_t) == 64, "tools/assets/h2_hud_guns.py WIDGET");

typedef struct {
    float u0;
    float v0;
    float u1;
    float v1;
    uint8_t w;
    uint8_t h;
    int8_t left;             /* from the pen */
    int8_t top;              /* from the baseline */
    uint8_t advance;
    uint8_t pad[3];
} h2guns_digit_t;
_Static_assert(sizeof(h2guns_digit_t) == 24, "tools/assets/h2_hud_guns.py DIGIT");

/* an ammo meter's table: the count, then H2GUNS_BULLET_BYTES a bullet */
typedef struct {
    uint16_t count;
    uint16_t pad;
} h2guns_meter_t;

/* a bullet's bytes: its texel box and its threshold */
enum {
    H2GUNS_BULLET_X0 = 0,
    H2GUNS_BULLET_Y0 = 1,
    H2GUNS_BULLET_X1 = 2,
    H2GUNS_BULLET_Y1 = 3,
    H2GUNS_BULLET_THRESHOLD = 4,
    H2GUNS_BULLET_BYTES = 5,
};

typedef struct {
    pvr_poly_hdr_t hdr[H2G_MODES];
    float du;                /* one texel in u */
    float dv;                /* one texel in v */
} h2guns_page_t;

typedef struct {
    pvr_ptr_t mem;
    int block;               /* block held, -1 none */
    int filling;             /* its upload is queued or runs */
    unsigned started;        /* frame its upload started, or was last counted late */
    vram_job_t copy;         /* the queued upload (vram_copy.h) */
    unsigned used;           /* last frame drawn from */
    h2guns_page_t page;
} h2guns_slot_t;

/* one hand's gun, as the widgets read it */
typedef struct {
    unsigned gun;            /* place in the gun table */
    int mag;
    int capacity;
    int reserve;
    float heat;
    float battery;           /* 0 empty .. 1 full */
    unsigned state[H2G_STATES];
} h2guns_hand_t;

typedef struct __attribute__((aligned(H2_STATE_ALIGN))) {
    int on;
    unsigned skipped;
    uint8_t *file;
    uint32_t tables_bytes;
    const h2guns_header_t *head;
    const h2guns_gun_t *guns;
    const h2guns_block_t *blocks;
    const h2guns_widget_t *widgets;
    const h2guns_digit_t *digits;
    const uint8_t *tables;
    pvr_ptr_t shared_mem;
    h2guns_page_t shared;
    h2guns_slot_t slot[H2GUNS_SLOTS];
    uint32_t pal_format;
    unsigned frame;
    unsigned retry_at;       /* no upload starts before this frame */
    int held[H2GUNS_HANDS];  /* the slot each hand last drew from, -1 none */
    int waiting[H2GUNS_HANDS];
    unsigned wait_from[H2GUNS_HANDS];   /* frame the hand's block was first missing */
    unsigned uploads;
    unsigned waits;          /* hand draws whose block was not in video memory yet */
    unsigned stuck;          /* uploads still running H2GUNS_UPLOAD_FRAMES after the start */
    unsigned refused;        /* uploads the queue refused or failed */
    unsigned fallbacks;      /* hand draws on the Halo CE crosshair and ammo block */
    unsigned wait_block[H2GUNS_HANDS];  /* the block each waiting hand waits for */
} h2guns_state_t;
_Static_assert(sizeof(h2guns_state_t) % H2_STATE_ALIGN == 0, "shz_memset8 clears it");

static h2guns_state_t *h2g;   /* on the heap from match load to release; NULL on a CE map */

static int h2guns_on(void) {
    return h2g && h2g->on;
}

/* Between scenes: every queued upload ends. 1 when none still runs; an upload that has not
 * ended keeps its source and its slot, so it never lands in a freed block. */
static int h2guns_uploads_ended(void) {
    vram_job_stop();
    int ended = 1;
    for (unsigned s = 0; s < H2GUNS_SLOTS; s++) {
        h2guns_slot_t *slot = &h2g->slot[s];
        if (vram_job_poll(&slot->copy) != VRAM_JOB_RUNNING)
            continue;
        vram_job_cancel(&slot->copy);
        slot->mem = NULL;
        ended = 0;
    }
    if (!ended)
        printf("H2GUNS: an upload had not ended at the unload; its RAM and VRAM are kept\n");
    return ended;
}

static void h2guns_release(void) {
    if (!h2g)
        return;
    if (h2g->on) {
        printf("H2GUNS: %u block uploads, %u hand draws waited; PVR-DMA: %u late, "
               "%u refused; %u hand draws on the Halo CE HUD\n",
               h2g->uploads, h2g->waits, h2g->stuck, h2g->refused, h2g->fallbacks);
    }
    const int ended = h2guns_uploads_ended();
    if (h2g->shared_mem)
        pvr_mem_free(h2g->shared_mem);
    for (unsigned s = 0; s < H2GUNS_SLOTS; s++) {
        if (h2g->slot[s].mem)
            pvr_mem_free(h2g->slot[s].mem);
    }
    if (ended)
        free(h2g->file);
    free(h2g);
    h2g = NULL;
}

static int h2guns_section_ok(uint32_t at, uint32_t bytes, uint32_t size) {
    return !(at % H2_SECTION_ALIGN) && h2_span_ok(at, bytes, size);
}

/* an arena without gun blocks has no slots: slot_bytes 0 */
static int h2guns_slots_ok(const h2guns_header_t *hd) {
    if (hd->slot_bytes % H2_SECTION_ALIGN || hd->slot_bytes > H2GUNS_SLOT_MAX)
        return 0;
    const int has_slots = hd->slot_bytes != 0;
    const int has_blocks = hd->block_count != 0;
    return has_slots == has_blocks;
}

static const char *h2guns_check_header(const h2guns_header_t *hd, uint32_t size) {
    const uint32_t shared_bytes = h2_4bpp_bytes(hd->shared_w, hd->shared_h);
    const uint32_t widget_bytes = sizeof(h2guns_widget_t) * hd->widget_count;
    const uint32_t digit_bytes = sizeof(h2guns_digit_t) * H2GUNS_DIGIT_GLYPHS;
    if (strncmp(hd->magic, "H2GN", sizeof(hd->magic)) || hd->version != H2GUNS_VERSION)
        return "magic";
    if (!hd->widget_count || hd->block_count > H2GUNS_GUNS)
        return "counts";
    if (!h2guns_section_ok(hd->guns_at, sizeof(h2guns_gun_t) * H2GUNS_GUNS, size))
        return "gun table";
    if (!h2guns_section_ok(hd->blocks_at, sizeof(h2guns_block_t) * hd->block_count, size))
        return "block table";
    if (!h2guns_section_ok(hd->widgets_at, widget_bytes, size))
        return "widgets";
    if (!h2guns_section_ok(hd->digits_at, digit_bytes, size))
        return "digits";
    if (!h2guns_section_ok(hd->tables_at, 0, size) || hd->tables_at > hd->blocks_at)
        return "tables";
    if (!h2_pow2(hd->shared_w, H2_TEXTURE_MAX) || !h2_pow2(hd->shared_h, hd->shared_w))
        return "shared page";
    if (!h2guns_section_ok(hd->shared_at, shared_bytes, size))
        return "shared page";
    if (!h2guns_slots_ok(hd))
        return "slots";
    return NULL;
}

static const char *h2guns_check_blocks(const h2guns_header_t *hd, uint32_t size) {
    for (unsigned b = 0; b < hd->block_count; b++) {
        const h2guns_block_t *k = &h2g->blocks[b];
        const uint32_t bytes = h2_4bpp_bytes(k->w, k->h);
        if (!h2_pow2(k->w, H2_TEXTURE_MAX) || !h2_pow2(k->h, k->w) || bytes > hd->slot_bytes)
            return "blocks";
        if (!h2guns_section_ok(k->at, bytes, size))
            return "blocks";
    }
    for (unsigned g = 0; g < H2GUNS_GUNS; g++) {
        const h2guns_gun_t *gun = &h2g->guns[g];
        if (gun->block != H2GUNS_NO_BLOCK && gun->block >= hd->block_count)
            return "gun table";
        if ((unsigned)gun->first + gun->count > hd->widget_count)
            return "gun table";
    }
    return NULL;
}

static int h2guns_table_ok(const h2guns_widget_t *w) {
    const uint32_t bytes = h2g->tables_bytes;
    if (w->kind == H2G_HEAT)
        return w->table != H2GUNS_NO_TABLE && w->w && h2_span_ok(w->table, w->w, bytes);
    if (w->kind != H2G_METER)
        return 1;
    const uint32_t head = sizeof(h2guns_meter_t);
    if (w->table == H2GUNS_NO_TABLE || w->table % sizeof(uint32_t))
        return 0;
    if (!h2_span_ok(w->table, head, bytes))
        return 0;
    const h2guns_meter_t *m = (const h2guns_meter_t *)(h2g->tables + w->table);
    return h2_span_ok(w->table + head, H2GUNS_BULLET_BYTES * m->count, bytes);
}

static const char *h2guns_check_widgets(const h2guns_header_t *hd) {
    for (unsigned i = 0; i < hd->widget_count; i++) {
        const h2guns_widget_t *w = &h2g->widgets[i];
        if (w->kind < H2G_PIECE || w->kind > H2G_NUMBER || w->page > H2G_BLOCK)
            return "widget";
        if (!h2guns_table_ok(w))
            return "table";
    }
    return NULL;
}

/* the file's sections, pointed at in place */
static void h2guns_point_sections(uint8_t *buf) {
    const h2guns_header_t *hd = (const h2guns_header_t *)buf;
    h2g->file = buf;
    h2g->head = hd;
    h2g->guns = (const h2guns_gun_t *)(buf + hd->guns_at);
    h2g->blocks = (const h2guns_block_t *)(buf + hd->blocks_at);
    h2g->widgets = (const h2guns_widget_t *)(buf + hd->widgets_at);
    h2g->digits = (const h2guns_digit_t *)(buf + hd->digits_at);
    h2g->tables = buf + hd->tables_at;
    h2g->tables_bytes = hd->blocks_at - hd->tables_at;
}

static void h2guns_page_init(h2guns_page_t *pg, pvr_ptr_t mem, unsigned w, unsigned h) {
    for (int mode = 0; mode < H2G_MODES; mode++) {
        const int bank = mode == H2G_MODE_BACKDROP ? H2GUNS_PAL_BANK : H2HUD_PAL_BANK;
        const int format = PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(bank) | PVR_TXRFMT_TWIDDLED;
        pvr_poly_cxt_t c;
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, format, w, h, mem, PVR_FILTER_BILINEAR);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        if (mode == H2G_MODE_ADD)
            c.blend.dst = PVR_BLEND_ONE;
        if (mode == H2G_MODE_BACKDROP) {
            c.blend.src = PVR_BLEND_ONE;
            c.blend.dst = PVR_BLEND_INVSRCALPHA;
        }
        pvr_poly_compile(&pg->hdr[mode], &c);
    }
    pg->du = shz_invf((float)w);   /* once per page, at load or on a copy */
    pg->dv = shz_invf((float)h);
}

static const char *h2guns_take_slots(const h2guns_header_t *hd) {
    for (unsigned s = 0; s < H2GUNS_SLOTS; s++)
        h2g->slot[s].block = -1;
    if (!hd->slot_bytes)
        return NULL;   /* no gun blocks on this arena */
    for (unsigned s = 0; s < H2GUNS_SLOTS; s++) {
        h2g->slot[s].mem = pvr_mem_malloc(hd->slot_bytes);
        if (!h2g->slot[s].mem)
            return "VRAM";
    }
    return NULL;
}

static const char *h2guns_take_vram(const h2guns_header_t *hd) {
    const uint32_t shared_bytes = h2_4bpp_bytes(hd->shared_w, hd->shared_h);
    h2g->shared_mem = pvr_mem_malloc(shared_bytes);
    if (!h2g->shared_mem)
        return "VRAM";
    const char *why = h2guns_take_slots(hd);
    if (why)
        return why;
    if (h2_upload_now(h2g->shared_mem, h2g->file + hd->shared_at, shared_bytes) < 0)
        return "upload";
    h2guns_page_init(&h2g->shared, h2g->shared_mem, hd->shared_w, hd->shared_h);
    return NULL;
}

/* no Halo 2 HUD this frame, or a new match: neither hand waits or holds a slot */
static void h2guns_stop_waiting(void) {
    h2g->waiting[H2GUNS_RIGHT] = 0;
    h2g->waiting[H2GUNS_LEFT] = 0;
    h2g->held[H2GUNS_RIGHT] = -1;
    h2g->held[H2GUNS_LEFT] = -1;
}

static void h2guns_load(void) {
    h2guns_release();
    const map_mp_t *mm = map_mp(map_current());
    if (!mm || !strcmp(mm->folder, mm->info.id))
        return;   /* a Halo CE map: its own HUD */
    const h2_pak_t pak = h2_read_pak("h2guns_", mm->info.id, sizeof(h2guns_header_t),
                                     H2GUNS_PAK_MAX);
    if (!pak.buf) {
        printf("H2GUNS: h2guns_%s.pak not read (%s), the Halo CE crosshair and ammo block\n",
               mm->info.id, pak.why);
        return;
    }
    h2g = memalign(H2_STATE_ALIGN, sizeof(*h2g));
    if (!h2g) {
        printf("H2GUNS: no RAM for its %u B state, the Halo CE crosshair and ammo block\n",
               (unsigned)sizeof(*h2g));
        free(pak.buf);
        return;
    }
    shz_memset8(h2g, 0, sizeof(*h2g));
    uint8_t *buf = pak.buf;
    const uint32_t size = pak.size;
    const h2guns_header_t *hd = (const h2guns_header_t *)buf;
    const char *why = h2guns_check_header(hd, size);
    if (!why) {
        h2guns_point_sections(buf);
        buf = NULL;   /* owned by the gun HUD state now */
        why = h2guns_check_blocks(hd, size);
    }
    if (!why)
        why = h2guns_check_widgets(hd);
    if (!why)
        why = h2guns_take_vram(hd);
    if (why) {
        printf("H2GUNS: h2guns_%s.pak not used (%s)\n", mm->info.id, why);
        free(buf);
        h2guns_release();
        return;
    }
    const uint32_t vram = h2_4bpp_bytes(hd->shared_w, hd->shared_h)
                        + H2GUNS_SLOTS * hd->slot_bytes;
    h2g->frame = H2GUNS_IN_FLIGHT;
    h2g->retry_at = h2g->frame;
    h2guns_stop_waiting();
    h2g->pal_format = ~0u;
    h2g->on = 1;
    printf("H2GUNS: %u widgets, %u blocks, VRAM %lu B, RAM %lu B, VRAM %lu KB free\n",
           (unsigned)hd->widget_count, (unsigned)hd->block_count, (unsigned long)vram,
           (unsigned long)size, (unsigned long)(pvr_mem_available() / H2_BYTES_PER_KB));
}

/* ARGB8888 to ARGB4444: the top four bits of each channel */
enum {
    H2_NIBBLE = 0xF,
    H2_8888_A_TOP = 28,      /* shift that brings a channel's top four bits down */
    H2_8888_R_TOP = 20,
    H2_8888_G_TOP = 12,
    H2_8888_B_TOP = 4,
    H2_4444_A = 12,          /* each channel's place in ARGB4444 */
    H2_4444_R = 8,
    H2_4444_G = 4,
};

static uint16_t h2guns_argb4444(uint32_t c) {
    const uint32_t a = c >> H2_8888_A_TOP;
    const uint32_t r = (c >> H2_8888_R_TOP) & H2_NIBBLE;
    const uint32_t g = (c >> H2_8888_G_TOP) & H2_NIBBLE;
    const uint32_t b = (c >> H2_8888_B_TOP) & H2_NIBBLE;
    return (uint16_t)(a << H2_4444_A | r << H2_4444_R | g << H2_4444_G | b);
}

/* the backdrop palette in the entry format in use (one register, shared with the sun ramp and
 * the scenes): rewritten only when the format changes */
static void h2guns_pal_sync(void) {
    const uint32_t format = PVR_GET(PVR_PALETTE_CFG) & H2GUNS_PAL_FORMAT_MASK;
    if (format == h2g->pal_format)
        return;
    h2g->pal_format = format;
    for (unsigned i = 0; i < H2GUNS_PAL_ENTRIES; i++) {
        const uint32_t c = h2g->head->palette[i];
        const uint32_t entry = format == PVR_PAL_ARGB8888 ? c : h2guns_argb4444(c);
        pvr_set_pal_entry(H2GUNS_PAL_BANK * H2GUNS_PAL_ENTRIES + i, entry);
    }
}

/* A Halo CE picture only the Halo CE guns' HUDs use: not kept while the Halo 2 guns draw their
 * own HUD (every Halo 2 arena places Halo 2 guns only). */
static int h2guns_ce_gun_picture(uint32_t tag) {
    const char *name = h2guns_on() ? asset_tag_name(tag) : NULL;
    return name && !strcmp(name, "ui\\hud\\bitmaps\\combined\\hud_ammo_alphas");
}

static int h2guns_is_h2_gun(int kind) {
    return kind >= WPN_CE_TYPES && kind < WPN_BASE_TYPES && kind - WPN_CE_TYPES < H2GUNS_GUNS;
}

/* a Halo 2 gun with widgets of its own on this arena */
static int h2guns_has_hud(int kind) {
    return h2guns_is_h2_gun(kind) && h2g->guns[kind - WPN_CE_TYPES].count;
}

/* after a failed upload, none starts for H2GUNS_RETRY_FRAMES frames */
static void h2guns_back_off(void) {
    h2g->retry_at = h2g->frame + H2GUNS_RETRY_FRAMES;
}

static int h2guns_backing_off(void) {
    return (int)(h2g->retry_at - h2g->frame) > 0;
}

static int h2guns_upload_stuck(const h2guns_slot_t *slot) {
    return h2g->frame - slot->started > H2GUNS_UPLOAD_FRAMES;
}

/* An upload still running H2GUNS_UPLOAD_FRAMES after its start is counted late and holds
 * new uploads back; it is never stopped. */
static void h2guns_late(h2guns_slot_t *slot) {
    if (!h2guns_upload_stuck(slot))
        return;
    slot->started = h2g->frame;
    h2g->stuck++;
    h2guns_back_off();
}

/* Once a frame: a finished upload makes its slot drawable, a failed one frees its slot. */
static void h2guns_settle(void) {
    vram_job_pump();
    for (int s = 0; s < H2GUNS_SLOTS; s++) {
        h2guns_slot_t *slot = &h2g->slot[s];
        if (!slot->filling)
            continue;
        const int state = vram_job_poll(&slot->copy);
        if (state == VRAM_JOB_RUNNING) {
            h2guns_late(slot);
            continue;
        }
        if (state != VRAM_JOB_DONE) {
            slot->block = -1;
            h2g->refused++;
            h2guns_back_off();
        }
        slot->filling = 0;
    }
}

/* One upload at a time: 1 while a slot is still filling. */
static int h2guns_any_filling(void) {
    for (int s = 0; s < H2GUNS_SLOTS; s++) {
        if (h2g->slot[s].filling)
            return 1;
    }
    return 0;
}

/* Queues block b's upload into slot s. A full queue tries again a later frame; a refusal
 * holds uploads back. */
static void h2guns_upload(int s, unsigned b) {
    const h2guns_block_t *k = &h2g->blocks[b];
    h2guns_slot_t *slot = &h2g->slot[s];
    const uint32_t bytes = h2_4bpp_bytes(k->w, k->h);
    if (h2guns_backing_off() || h2guns_any_filling())
        return;
    const int got = vram_job_start_lazy(&slot->copy, slot->mem, h2g->file + k->at, bytes, NULL);
    if (got == VRAM_COPY_BUSY)
        return;
    if (got != VRAM_COPY_RUNNING) {
        h2g->refused++;
        h2guns_back_off();
        return;
    }
    slot->filling = 1;
    h2guns_page_init(&slot->page, slot->mem, k->w, k->h);
    slot->block = (int)b;
    slot->started = h2g->frame;
    h2g->uploads++;
}

static int h2guns_find(unsigned b) {
    for (int s = 0; s < H2GUNS_SLOTS; s++) {
        if (h2g->slot[s].block == (int)b)
            return s;
    }
    return -1;
}

/* A slot is free when neither hand draws from it, no upload fills it, and no frame in flight
 * drew from it, so an upload never changes a picture the PVR may still read. -1: none. */
static int h2guns_free_slot(int keep_a, int keep_b) {
    for (int s = 0; s < H2GUNS_SLOTS; s++) {
        const h2guns_slot_t *slot = &h2g->slot[s];
        if (s == keep_a || s == keep_b || slot->filling)
            continue;
        if (h2g->frame - slot->used >= H2GUNS_IN_FLIGHT)
            return s;
    }
    return -1;
}

/* the slot holding block b, ready to draw; -1 while it is not in video memory yet (its upload
 * starts when a slot is free) */
static int h2guns_ready_slot(unsigned b, int other) {
    int s = h2guns_find(b);
    if (s < 0) {
        s = h2guns_free_slot(other, -1);
        if (s >= 0)
            h2guns_upload(s, b);
        return -1;
    }
    return h2g->slot[s].filling ? -1 : s;
}

/* the carried gun's block goes up ahead of a swap, into the slot neither hand holds */
static void h2guns_prefetch(int kind) {
    if (!h2guns_is_h2_gun(kind))
        return;
    const unsigned b = h2g->guns[kind - WPN_CE_TYPES].block;
    if (b == H2GUNS_NO_BLOCK || h2guns_find(b) >= 0)
        return;
    const int s = h2guns_free_slot(h2g->held[H2GUNS_RIGHT], h2g->held[H2GUNS_LEFT]);
    if (s >= 0)
        h2guns_upload(s, b);
}

static int h2guns_shows(const h2guns_widget_t *w, const unsigned state[H2G_STATES]) {
    unsigned yes = 0;
    unsigned no = 0;
    for (int m = 0; m < H2G_STATES; m++) {
        yes |= w->yes[m] & state[m];
        no |= w->no[m] & state[m];
    }
    return yes && !no;
}

static void h2guns_point(const h2guns_widget_t *w, float k, float *x, float *y) {
    if (w->anchor == H2G_ANCHOR_CENTRE) {
        *x = shz_fmaf((float)w->x, k, (float)H2GUNS_CENTRE_X);
        *y = shz_fmaf((float)w->y, k, (float)H2GUNS_CENTRE_Y);
        return;
    }
    int px;
    int py;
    if (w->anchor == H2G_ANCHOR_TOP_RIGHT)   /* a right corner counts its offset leftward */
        hud_calculate_point(HUD_ANCHOR_TOP_RIGHT, -w->x, w->y, &px, &py);
    else
        hud_calculate_point(HUD_ANCHOR_TOP_LEFT, w->x, w->y, &px, &py);
    *x = (float)px;
    *y = (float)py;
}

/* texel columns [x0, x1) and rows [y0, y1) of a widget at (x, y), under the header already sent */
static void h2guns_part(const h2guns_page_t *pg, const h2guns_widget_t *w, float x, float y,
                        int x0, int y0, int x1, int y1, uint32_t argb) {
    const float k = hud_size;
    const float l = shz_fmaf((float)x0, k, x);
    const float r = shz_fmaf((float)x1, k, x);
    const float t = shz_fmaf((float)y0, k, y);
    const float b = shz_fmaf((float)y1, k, y);
    const float sx[4] = { l, r, l, r };
    const float sy[4] = { t, t, b, b };
    const float u0 = shz_fmaf((float)x0, pg->du, w->u0);
    const float u1 = shz_fmaf((float)x1, pg->du, w->u0);
    const float v0 = shz_fmaf((float)y0, pg->dv, w->v0);
    const float v1 = shz_fmaf((float)y1, pg->dv, w->v0);
    quad_verts(sx, sy, u0, v0, u1, v1, argb, argb);
}

static int h2guns_mode(const h2guns_widget_t *w) {
    if (w->flags & H2G_FUSED)
        return H2G_MODE_BACKDROP;
    if (w->flags & H2G_ADD)
        return H2G_MODE_ADD;
    return H2G_MODE_BLEND;
}

static void h2guns_piece(const h2guns_page_t *pg, const h2guns_widget_t *w, float x, float y,
                         uint32_t argb) {
    const float k = hud_size;
    const float r = shz_fmaf((float)w->w, k, x);
    const float b = shz_fmaf((float)w->h, k, y);
    const float sx[4] = { x, r, x, r };
    const float sy[4] = { y, y, b, b };
    quad(&pg->hdr[h2guns_mode(w)], sx, sy, w->u0, w->v0, w->u1, w->v1, argb, argb);
}

/* A meter fill as a fraction num / den: a threshold t is lit while t <= num / den x 255,
 * rounded; tested as 2 t den <= 510 num + den, in integers. */
typedef struct {
    int scale;
    int limit;
} h2guns_fill_t;

static h2guns_fill_t h2guns_fill(int num, int den) {
    h2guns_fill_t f = { .scale = 1, .limit = -1 };   /* nothing lit */
    if (den > 0) {
        f.scale = H2GUNS_HALVES * den;
        f.limit = H2GUNS_HALVES * H2GUNS_FULL * num + den;
    }
    return f;
}

static int h2guns_lit(h2guns_fill_t f, int threshold) {
    return threshold * f.scale <= f.limit;
}

/* a bullet joins the run of first: the same row, lit the same way */
static int h2guns_same_run(h2guns_fill_t fill, const uint8_t *first, const uint8_t *next,
                           int lit) {
    if (next[H2GUNS_BULLET_Y0] != first[H2GUNS_BULLET_Y0])
        return 0;
    if (next[H2GUNS_BULLET_Y1] != first[H2GUNS_BULLET_Y1])
        return 0;
    return h2guns_lit(fill, next[H2GUNS_BULLET_THRESHOLD]) == lit;
}

/* an ammo meter: one quad per run of bullets in one row with one state */
static void h2guns_meter(const h2guns_page_t *pg, const h2guns_widget_t *w, float x, float y,
                         h2guns_fill_t fill) {
    const h2guns_meter_t *m = (const h2guns_meter_t *)(h2g->tables + w->table);
    const uint8_t *b = (const uint8_t *)(m + 1);
    pvr_prim((void *)&pg->hdr[H2G_MODE_BLEND], sizeof(pg->hdr[0]));
    for (unsigned i = 0; i < m->count;) {
        const uint8_t *first = b + H2GUNS_BULLET_BYTES * i;
        const int lit = h2guns_lit(fill, first[H2GUNS_BULLET_THRESHOLD]);
        unsigned j = i + 1;
        while (j < m->count && h2guns_same_run(fill, first, b + H2GUNS_BULLET_BYTES * j, lit))
            j++;
        const uint8_t *last = b + H2GUNS_BULLET_BYTES * (j - 1);
        const uint32_t argb = lit ? w->argb : w->other;
        h2guns_part(pg, w, x, y, first[H2GUNS_BULLET_X0], first[H2GUNS_BULLET_Y0],
                    last[H2GUNS_BULLET_X1], first[H2GUNS_BULLET_Y1], argb);
        i = j;
    }
}

/* per channel lerp of two ARGB colours, alpha too (SH4ZAM has no packed colour lerp) */
static uint32_t h2guns_lerp_argb(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int shift = 0; shift < H2_ARGB_BITS; shift += H2_CHANNEL_BITS) {
        const float ca = (float)((a >> shift) & H2_CHANNEL_MAX);
        const float cb = (float)((b >> shift) & H2_CHANNEL_MAX);
        out |= (uint32_t)(shz_lerpf(ca, cb, t) + 0.5f) << shift;
    }
    return out;
}

/* a heat meter: a column is lit while its threshold is at or under the heat; one quad a run */
static void h2guns_heat(const h2guns_page_t *pg, const h2guns_widget_t *w, float x, float y,
                        float heat) {
    const uint8_t *col = h2g->tables + w->table;
    const float t = shz_saturatef(heat);
    const int cut = (int)shz_fmaf(t, (float)H2GUNS_FULL, 0.5f);
    const uint32_t lit = h2guns_lerp_argb(w->argb, w->other, t);
    pvr_prim((void *)&pg->hdr[H2G_MODE_ADD], sizeof(pg->hdr[0]));
    for (int start = 0; start < w->w;) {
        int end;
        const uint32_t argb = h2_column_run(col, w->w, start, cut, &end) ? lit : w->empty;
        h2guns_part(pg, w, x, y, start, 0, end, w->h, argb);
        start = end;
    }
}

/* the decimal digits of value (clamped to 0 .. H2GUNS_NUMBER_MAX), most significant first */
static int h2guns_decimal(int value, uint8_t out[H2GUNS_NUMBER_DIGITS]) {
    unsigned v = value < 0 ? 0u : (unsigned)value;
    if (v > H2GUNS_NUMBER_MAX)
        v = H2GUNS_NUMBER_MAX;
    uint8_t rev[H2GUNS_NUMBER_DIGITS];
    int n = 0;
    do {
        rev[n++] = (uint8_t)(v % H2GUNS_RADIX);   /* by a constant: a multiply, no divide */
        v /= H2GUNS_RADIX;
    } while (v);
    for (int i = 0; i < n; i++)
        out[i] = rev[n - 1 - i];
    return n;
}

/* a number centred on (x, y), its baseline H2GUNS_BASELINE px below */
static void h2guns_number(float x, float y, int value, uint32_t argb) {
    const float k = hud_size;
    uint8_t d[H2GUNS_NUMBER_DIGITS];
    const int n = h2guns_decimal(value, d);
    int width = 0;
    for (int i = 0; i < n; i++)
        width += h2g->digits[d[i]].advance;
    float pen = shz_fmaf((float)width, -0.5f * k, x);
    const float base = shz_fmaf((float)H2GUNS_BASELINE, k, y);
    pvr_prim((void *)&h2g->shared.hdr[H2G_MODE_BLEND], sizeof(h2g->shared.hdr[0]));
    for (int i = 0; i < n; i++) {
        const h2guns_digit_t *g = &h2g->digits[d[i]];
        const float l = shz_fmaf((float)g->left, k, pen);
        const float t = shz_fmaf((float)g->top, k, base);
        const float r = shz_fmaf((float)g->w, k, l);
        const float b = shz_fmaf((float)g->h, k, t);
        const float sx[4] = { l, r, l, r };
        const float sy[4] = { t, t, b, b };
        quad_verts(sx, sy, g->u0, g->v0, g->u1, g->v1, argb, argb);
        pen = shz_fmaf((float)g->advance, k, pen);
    }
}

static int h2guns_number_value(const h2guns_widget_t *w, const h2guns_hand_t *g) {
    if (w->input == H2G_IN_BATTERY)
        return (int)shz_fmaf(g->battery, (float)H2GUNS_PERCENT, 0.5f);
    if (w->input == H2G_IN_CLIP)
        return g->mag;
    return g->reserve;
}

static h2guns_fill_t h2guns_meter_fill(const h2guns_widget_t *w, const h2guns_hand_t *g) {
    if (w->input == H2G_IN_BATTERY_FRACTION)
        return h2guns_fill((int)shz_fmaf(g->battery, (float)H2GUNS_FULL, 0.5f), H2GUNS_FULL);
    return h2guns_fill(g->mag, g->capacity);
}

static uint32_t h2guns_piece_argb(const hud_frame_t *f, const h2guns_widget_t *w) {
    if ((w->flags & H2G_FLASH_AIM) && f->autoaim_level > 0.0f)
        return w->other;   /* the aim assist holds a target */
    return w->argb;
}

static int h2guns_crosshair_hidden(const hud_frame_t *f, const h2guns_widget_t *w) {
    if (w->anchor != H2G_ANCHOR_CENTRE)
        return 0;
    return (f->hide & HUD_PIECE_CROSSHAIR) || f->seat_no_crosshair;
}

/* one gun's widgets; block: its slot's page, NULL for shared page widgets only */
static void h2guns_draw_gun(const hud_frame_t *f, const h2guns_hand_t *g,
                            const h2guns_page_t *block) {
    const h2guns_gun_t *gun = &h2g->guns[g->gun];
    const h2guns_widget_t *w = &h2g->widgets[gun->first];
    const h2guns_widget_t *end = w + gun->count;
    const float k = hud_size;
    for (; w < end; w++) {
        if (w->page == H2G_BLOCK && !block)
            continue;
        if (!h2guns_shows(w, g->state) || h2guns_crosshair_hidden(f, w))
            continue;
        const h2guns_page_t *pg = w->page == H2G_SHARED ? &h2g->shared : block;
        float x;
        float y;
        h2guns_point(w, k, &x, &y);
        if (w->kind == H2G_METER)
            h2guns_meter(pg, w, x, y, h2guns_meter_fill(w, g));
        else if (w->kind == H2G_HEAT)
            h2guns_heat(pg, w, x, y, g->heat);
        else if (w->kind == H2G_NUMBER)
            h2guns_number(x, y, h2guns_number_value(w, g), w->argb);
        else
            h2guns_piece(pg, w, x, y, h2guns_piece_argb(f, w));
    }
}

#define H2GUNS_DIAG_FRAME 300u   /* the frame, counted from the match load, the row is printed on */

/* One row per number widget of the right hand's gun, once per match: what it shows and where. */
static void h2guns_number_diag(const hud_frame_t *f, const h2guns_hand_t *g) {
    if (h2g->frame != H2GUNS_IN_FLIGHT + H2GUNS_DIAG_FRAME)
        return;
    const h2guns_gun_t *gun = &h2g->guns[g->gun];
    const h2guns_widget_t *w = &h2g->widgets[gun->first];
    for (unsigned i = 0; i < gun->count; i++, w++) {
        if (w->kind != H2G_NUMBER)
            continue;
        float x;
        float y;
        h2guns_point(w, hud_size, &x, &y);
        printf("H2GUNS NUMBER: gun %u input 0x%02X shown %d value %d at %d,%d\n",
               g->gun, (unsigned)w->input, h2guns_shows(w, g->state) ? 1 : 0,
               h2guns_number_value(w, g), (int)x, (int)y);
    }
    printf("H2GUNS NUMBER: gun %u mag %d of %d reserve %d\n", g->gun, f->mag, f->mag_capacity,
           f->reserve);
}

static void h2guns_hand_init(h2guns_hand_t *g, int kind, unsigned hand_bit, unsigned unit,
                             unsigned engine) {
    g->gun = (unsigned)(kind - WPN_CE_TYPES);
    g->mag = 0;
    g->capacity = 0;
    g->reserve = 0;
    g->heat = 0.0f;
    g->battery = 0.0f;
    g->state[H2G_STATE_UNIT] = unit;
    g->state[H2G_STATE_EXTRA] = 0;
    g->state[H2G_STATE_WEAPON] = hand_bit;
    g->state[H2G_STATE_ENGINE] = engine;
}

/* a gun with a magazine is empty with no rounds left; a battery gun with no charge */
static int h2guns_hand_empty(const h2guns_hand_t *g) {
    if (g->capacity > 0)
        return g->mag <= 0 && g->reserve <= 0;
    return g->battery <= 0.0f;
}

static void h2guns_hand_ammo(h2guns_hand_t *g, int mag, int capacity, int reserve,
                             int overheated, float heat, float age) {
    g->mag = mag;
    g->capacity = capacity;
    g->reserve = reserve;
    g->heat = heat;
    g->battery = 1.0f - shz_saturatef(age);
    if (h2guns_hand_empty(g))
        g->state[H2G_STATE_WEAPON] |= H2W_EMPTY;
    if (overheated)
        g->state[H2G_STATE_WEAPON] |= H2W_OVERHEATED;
}

/* 1 once the hand has waited more than H2GUNS_UPLOAD_FRAMES frames for block b */
static int h2guns_waited_out(int hand, unsigned b) {
    if (!h2g->waiting[hand] || h2g->wait_block[hand] != b) {
        h2g->waiting[hand] = 1;
        h2g->wait_block[hand] = b;
        h2g->wait_from[hand] = h2g->frame;
    }
    return h2g->frame - h2g->wait_from[hand] > H2GUNS_UPLOAD_FRAMES;
}

/* A hand's gun, its block in a slot; 1 when its Halo 2 HUD was drawn. A block not up yet (a gun
 * just picked up) draws the shared page pieces for up to H2GUNS_UPLOAD_FRAMES frames; after
 * that the hand returns 0 and gets the Halo CE crosshair and ammo block until the block is up. */
static int h2guns_draw_hand(const hud_frame_t *f, const h2guns_hand_t *g, int hand) {
    const unsigned b = h2g->guns[g->gun].block;
    if (b == H2GUNS_NO_BLOCK) {
        h2g->held[hand] = -1;
        h2g->waiting[hand] = 0;
        h2guns_draw_gun(f, g, NULL);
        return 1;
    }
    /* the right hand draws first: the left hand's slot of the frame before stays protected */
    const int other = h2g->held[hand == H2GUNS_RIGHT ? H2GUNS_LEFT : H2GUNS_RIGHT];
    const int s = h2guns_ready_slot(b, other);
    h2g->held[hand] = h2guns_find(b);
    if (s >= 0) {
        h2g->waiting[hand] = 0;
        h2g->slot[s].used = h2g->frame;
        h2guns_draw_gun(f, g, &h2g->slot[s].page);
        return 1;
    }
    h2g->waits++;
    if (h2guns_waited_out(hand, b) || h2guns_backing_off()) {
        h2g->fallbacks++;
        return 0;
    }
    h2guns_draw_gun(f, g, NULL);
    return 1;
}

static void h2guns_frame_start(void) {
    h2g->frame++;
    h2guns_settle();
    hud_large_header();   /* the coverage palette in the entry format in use */
    h2guns_pal_sync();
}

/* The hands whose Halo 2 gun drew its own HUD here (H2GUNS_DREW_*); 0 when the right hand
 * holds no Halo 2 gun with one: the Halo CE crosshair and ammo block. */
static unsigned h2guns_draw(const hud_frame_t *f) {
    if (!h2guns_on())
        return 0;
    if (f->veh_weapon > 0 || !h2guns_has_hud(f->weapon_kind)) {
        h2guns_stop_waiting();
        return 0;
    }
    h2guns_frame_start();
    const unsigned unit = h2hud_unit_bits(f);
    const unsigned engine = f->team_game ? H2E_TEAM : H2E_FFA;
    unsigned drew = 0;
    h2guns_hand_t g;
    h2guns_hand_init(&g, f->weapon_kind, H2W_PRIMARY, unit, engine);
    h2guns_hand_ammo(&g, f->mag, f->mag_capacity, f->reserve, f->overheated, f->heat, f->age);
    h2guns_number_diag(f, &g);
    if (h2guns_draw_hand(f, &g, H2GUNS_RIGHT))
        drew |= H2GUNS_DREW_RIGHT;
    if (f->off_active && h2guns_has_hud(f->off_kind)) {
        h2guns_hand_init(&g, f->off_kind, H2W_SECONDARY, unit, engine);
        h2guns_hand_ammo(&g, f->off_mag, f->off_mag_capacity, f->off_reserve,
                         f->off_overheated, f->off_heat, f->off_age);
        if (h2guns_draw_hand(f, &g, H2GUNS_LEFT))
            drew |= H2GUNS_DREW_LEFT;
    } else {
        h2g->held[H2GUNS_LEFT] = -1;
        h2g->waiting[H2GUNS_LEFT] = 0;
    }
    if (h2guns_is_h2_gun(f->back_kind)) {
        h2guns_hand_init(&g, f->back_kind, H2W_BACKPACK, unit, engine);
        h2guns_draw_gun(f, &g, NULL);   /* its icon is in the shared page */
    }
    h2guns_prefetch(f->back_kind);
    return drew;
}
#endif

/* Every bitmap a sprite draw can ask level_hud_texture for: each non-meter sprite of each sheet (a meter or a traced crosshair is flat
 * pips, no texture; the messaging icons are text).
 * level.c uploads these before the world's textures and keeps them through a trim, so a full VRAM costs the world a texture, never the HUD
 * its crosshair, ammo and grenade counts. */
void hud_game_each_texture(void (*fn)(uint32_t tag, unsigned data_index, void *user), void *user) {
    if (!ready) return;
    uint32_t size, icons = HUD_NONE;   /* the messaging icon sheet: prompts are text on the Dreamcast (draw_runs), never drawn */
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    if (gb && size >= sizeof(hud_globals_t)) icons = ((const hud_globals_t *)gb)->messaging.icons.index;
    for (uint32_t s = 0; s < spr.sheet_count; s++) {
        const sheet_t *sh = &spr.sheets[s];
        if (sh->tag == icons) continue;
        for (uint32_t q = 0; q < sh->seq_count; q++) {
            const hud_spr_seq_t *seq = &spr.seqs[sh->first_seq + q];
            for (uint32_t k = 0; k < seq->count; k++) {
                uint32_t sp = seq->first + k;
                if (sp >= spr.sprite_count || meter_for((int)sp)) continue;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
                if (h2hud_ce_unit_sprite(sh->tag, q)) {
                    h2hud.skipped++;
                    continue;
                }
                if (h2guns_ce_gun_picture(sh->tag)) {
                    h2g->skipped++;
                    continue;
                }
#endif
                fn(sh->tag, spr.sprites[sp].bitmap, user);
            }
        }
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* the Halo 2 ammo block's icons (only Halo 2 hosts carry them); a gun with its own HUD has
     * its own */
    if (!h2guns_on())
        fn(H2_GUN_ICONS_TAG, 0, user);
    for (unsigned i = 0; i < h2hud.count; i++) {   /* the Halo 2 tracker */
        if (h2hud.w[i].source == H2HUD_FROM_TEXTURE)
            fn(H2HUD_TRACKER_TAG, h2hud.w[i].data, user);
    }
    if (h2hud.on)
        printf("H2HUD: %u Halo CE unit HUD sprites not kept\n", h2hud.skipped);
    h2hud.skipped = 0;
    if (h2guns_on()) {
        printf("H2GUNS: %u Halo CE gun HUD pictures and ammo block icons not kept\n",
               h2g->skipped);
        h2g->skipped = 0;
    }
#endif
}

/* Pixel size of one sprite: its rectangle times the bitmap's original size. */
static int sprite_size(void *user, uint32_t bitmap, int sequence, int frame, float *w, float *h) {
    (void)user;
    int sp = sprite_index(bitmap, sequence, frame);
    unsigned bw, bh;
    if (sp < 0 || !level_hud_size(bitmap, spr.sprites[sp].bitmap, &bw, &bh)) return 0;
    *w = (spr.sprites[sp].right - spr.sprites[sp].left) * (float)bw;
    *h = (spr.sprites[sp].bottom - spr.sprites[sp].top) * (float)bh;
    return 1;
}

static const hud_sink_t sink = { NULL, tag_blob, frame_count, sink_draw, sprite_size };

int hud_game_ready(void) {
    if (ready) return 0;
    if (tried) return -1;
    tried = 1;
    char path[64];
    snprintf(path, sizeof(path), "%s/tagindex.bin", map_root());
    if (!asset_tag_count() && asset_tagindex_open(path) < 0) { fail_reason = "tagindex.bin"; return -1; }
    asset_pak pak;
    snprintf(path, sizeof(path), "%s/tags.pak", map_root());
    if (asset_pak_open(&pak, path) < 0) { fail_reason = "tags.pak"; return -1; }
    /* the cyborg HUD, the default frag grenade HUD, every weapon's HUD (weapons.bin hud interface) and the globals */
    unhi_tag = find_tag("ihnu", "ui\\hud\\cyborg");
    grhi_tag = find_tag("ihrg", "ui\\hud\\default");
    grhi_plasma_tag = find_tag("ihrg", "ui\\hud\\plasma_flare");
    digits_tag = find_tag("#duh", "ui\\hud\\counter");
    hudg_tag = find_tag("gduh", "ui\\hud\\default");
    sniper_bars_tag = find_tag("mtib", "ui\\hud\\bitmaps\\sniper\\sniper_scope_crosshairs2");
    sniper_caption_tag = find_tag("mtib", "ui\\hud\\bitmaps\\sniper\\caption");
    for (unsigned k = 0; k < WPN_TYPES; k++) {
        uint32_t tag = weapon_def(k)->hud_interface;
        wphi_for[k] = tag == WPN_NONE ? HUD_NONE : tag;
    }
    for (unsigned i = 0; i < WPN_MAX_VEHICLE_WEAPONS; i++) {
        const wpn_def_t *d = weapon_def_any(WPN_TYPES + i);
        wphi_veh[i] = d && d->hud_interface != WPN_NONE ? d->hud_interface : HUD_NONE;
    }
    if (map_data()->loaded && map_data()->hud_messages != 0xFFFFFFFFu) hmt_level_tag = map_data()->hud_messages;
    else {   /* levels\<map>\hud messages */
        char name[64];
        snprintf(name, sizeof(name), "levels\\%s\\hud messages", map_info(map_current())->id);
        hmt_level_tag = find_tag(" tmh", name);
    }
    blip_tag = find_tag("mtib", "ui\\hud\\bitmaps\\hud_sensor_blip");
    {   /* ui\shell\solo_game\player_help\player_help_text_<map>: the strings display_scenario_help shows */
        char name[96];
        snprintf(name, sizeof(name), "ui\\shell\\solo_game\\player_help\\player_help_text_%s", map_info(map_current())->id);
        help_text_tag = find_tag("rtsu", name);
        snprintf(name, sizeof(name), "levels\\%s\\custom_object_names", map_info(map_current())->id);
        custom_names_tag = find_tag("rtsu", name);
        if (custom_names_tag == HUD_NONE) {   /* a50, b40, c10 and c40 name the tag with spaces: levels\<map>\custom object names (c40 / b40 boot: "Press X to <unknown>") */
            snprintf(name, sizeof(name), "levels\\%s\\custom object names", map_info(map_current())->id);
            custom_names_tag = find_tag("rtsu", name);
        }
    }
    load_tag(&pak, unhi_tag, 0);
    load_tag(&pak, grhi_tag, 0);
    load_tag(&pak, grhi_plasma_tag, 0);
    load_tag(&pak, digits_tag, 0);
    load_tag(&pak, hudg_tag, 0);
    load_tag(&pak, hmt_level_tag, 0);
    load_tag(&pak, help_text_tag, 0);
    load_tag(&pak, custom_names_tag, 0);
    for (unsigned k = 0; k < WPN_TYPES; k++) load_tag(&pak, wphi_for[k], 1);
    for (unsigned i = 0; i < WPN_MAX_VEHICLE_WEAPONS; i++) load_tag(&pak, wphi_veh[i], 1);
    wphi_empty = find_tag("ihpw", "ui\\hud\\empty");
    load_tag(&pak, wphi_empty, 1);
    uint32_t size;
    const uint8_t *g = tag_blob(NULL, hudg_tag, &size);
    if (g && size >= sizeof(hud_globals_t)) {   /* the message tags the globals name */
        const hud_globals_t *hg = (const hud_globals_t *)g;
        hmt_default_tag = hg->messaging.messages.index;
        items_tag = hg->messaging.item_messages.index;
        alt_text_tag = hg->messaging.alternate_icon_text.index;
        load_tag(&pak, hmt_default_tag, 0);
        load_tag(&pak, items_tag, 0);
        load_tag(&pak, alt_text_tag, 0);
    }
    asset_pak_close(&pak);
    diag.tags_missing = (tag_blob(NULL, hmt_level_tag, NULL) ? 0 : 1) | (tag_blob(NULL, hmt_default_tag, NULL) ? 0 : 2) | (tag_blob(NULL, items_tag, NULL) ? 0 : 4) |
                        (tag_blob(NULL, alt_text_tag, NULL) ? 0 : 8) | (tag_blob(NULL, help_text_tag, NULL) ? 0 : 16);
    printf("HUD: message tags level hmt %s, default hmt %s, items %s, icon text %s, help screens %s; %d of %d blobs; font atlases %s\n",
           diag.tags_missing & 1 ? "MISSING" : "ok", diag.tags_missing & 2 ? "MISSING" : "ok", diag.tags_missing & 4 ? "MISSING" : "ok", diag.tags_missing & 8 ? "MISSING" : "ok",
           diag.tags_missing & 16 ? "MISSING" : "ok", blob_count, MAX_BLOBS, hud_text_ready() ? "ok" : "MISSING");
    if (!tag_blob(NULL, unhi_tag, NULL)) { hud_game_release(); tried = 1; fail_reason = "unit hud tag not found"; return -1; }
    if (load_sprites() < 0) { hud_game_release(); tried = 1; fail_reason = "hud_sprites.pak"; return -1; }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    h2hud_load();   /* a Halo 2 arena's shield and tracker */
    h2guns_load();  /* its Halo 2 guns' HUD */
#endif
    hud_state_init(&state);
    hud_sensor_reset(&sensor);
    ready = 1;
    return 0;
}

void hud_game_release(void) {
    hud_game_silence();
    for (int i = 0; i < blob_count; i++) free(blobs[i].data);
    blob_count = 0;
    free(sprite_file);
    sprite_file = NULL;
    dce_memset(&spr, 0, sizeof(spr));
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    h2hud_release();
    h2guns_release();
#endif
    for (int s = 0; s < PIP_CACHE_SLOTS; s++) { pip_cache[s].valid = 0; free(pip_cache[s].out); pip_cache[s].out = NULL; pip_cache[s].cap = 0; }   /* the cached bands point into the sprite tables just freed; their buffers (27 KB a full band, grown mid-level) would splinter the next load's holes (F-HEAP-GATE) */
    ready = tried = 0;
    last_weapon = -2;
}

void hud_game_reset(void) {
    if (ready) { hud_state_init(&state); hud_sensor_reset(&sensor); }
    last_weapon = -2;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    sink_log = 1;
#endif
    hud_game_silence();
    hud_sound_reset(&sounds);
    beat_on = 0; beat_shield = -1.0f;
    sensor_prev_tick = -1;
    help_name[0] = 0;
    swap_item = -1; swap_remind = 0; skull_name[0] = 0;
    veh_prompt = 0; veh_arg0 = veh_arg1 = -1;
    dce_memset(log_lines, 0, sizeof(log_lines));
    hud_game_screen_reset();
}

/* ---- messages (hud_messaging.c:1378) ---- */
static void trim_press_word(dc_run_t *prev);   /* #516: defined below, used by the help line first */
static void to_ascii(const uint16_t *s, int n, char *out, int cap) {
    int k = 0;
    for (int i = 0; i < n && k < cap - 1; i++) {
        unsigned c = s[i];
        if (c == '|' && i + 1 < n && s[i + 1] == 'n') { out[k++] = '\n'; i++; continue; }
        char a[3];
        const int m = hud_ascii_unit(c, a);   /* hud_layout.h: the typographic quotes, dashes and the objective's » as ASCII */
        for (int j = 0; j < m && k < cap - 1; j++) out[k++] = a[j];
    }
    out[k] = 0;
}

/* The pad is not the Xbox's: an icon the message names becomes this port's control (docs/archive/feature/HUD.md): a stick or D-pad, the
 * face buttons by their letters, a chord for the grenade. */
static void put_icon(dc_run_t *r, int icon) { r->icon = icon; r->text[0] = 0; }
/* A messaging icon number (hud_messaging.c:204: 0 A, 1 B, 2 X, 3 Y, 6 left trigger, 7 right trigger, 12 start) as the text a prompt
 * shows for it; NULL for a number no prompt here puts as an icon. */
static const char *button_label(int icon) {
    switch (icon) {
    case 0: return "[A]";
    case 1: return "[B]";
    case 2: return "[X]";
    case 3: return "[Y]";
    case 6: return "[LT]";
    case 7: return "[RT]";
    case 12: return "[START]";
    }
    return NULL;
}
static void put_text(dc_run_t *r, const char *text) {
    r->icon = -1;
    text_put(r->text, 0, sizeof(r->text), text);
}
static int hp_kind;         /* #516: the last expand_action named a [Tap ..] (1) or [Hold ..] (2) input, 0 none: the "Press " before it goes */
static int hp_force_hold;   /* #516: the put-down prompt names the HOLD of the action button */

static int expand_icon(int data, const char *message, dc_run_t *out);
/* #33: "Press [action] to pick up the X skull." / "Hold [action] to put down the X skull." (Gouache's words): the action button is the swap message's own (icon 18, OpenCE's X button, also reload). */
static int skull_prompt_runs(dc_run_t *runs) {
    char text[RUN_TEXT];
    put_text(&runs[0], skull_drop_prompt ? "Hold " : "Press ");
    hp_kind = 0;
    hp_force_hold = skull_drop_prompt;   /* #516: the action button has a HOLD of its own: the pick-up is its tap, the put-down its long press */
    int count = 1 + expand_icon(18, "swap_weapon", &runs[1]);
    hp_force_hold = 0;
    if (hp_kind) trim_press_word(&runs[0]);   /* #516: the bracket ("[Tap X]" / "[Hold X]") carries the verb */
    const char *verb = LH(skull_drop_prompt ? "put down" : "pick up");
    const char *args[] = { verb, LH(skull_name) };
    text_fill(text, sizeof(text), LH(" to %s the %s skull"), args, 2u);
    put_text(&runs[count], text);
    return count + 1;
}

static const controls_map_t *controls_map;   /* what the player's buttons do now: set every frame from the current scheme */
static int keyboard_mouse;

/* The first input an action is bound to (the primary slot, else the second). */
static const controls_binding_t *primary(int action) {
    if (!controls_map) return NULL;
    for (int k = 0; k < CONTROLS_SLOTS; k++)
        if (controls_map->slot[action][k].input) return &controls_map->slot[action][k];
    return NULL;
}

static int is_stick(unsigned id, int second) {
    unsigned first = IN_PAD + (second ? PAD_RS_UP : PAD_LS_UP);
    return id >= first && id < first + 4;
}

/* The one word for a set of actions all on one stick or the mouse, else NULL. */
static const char *describe_whole(int all_stick, int all_second, int all_mouse) {
    if (all_stick)
        return "STICK";
    if (all_second)
        return "2ND STICK";
    if (all_mouse)
        return "MOUSE";
    return NULL;
}

/* The input names one after another with `gap` between them. */
static void describe_list(char name[][24], int n, const char *gap, char *out, unsigned cap) {
    unsigned at = 0;
    for (int i = 0; i < n; i++) {
        if (i)
            at = text_put(out, at, cap, gap);
        at = text_put(out, at, cap, name[i]);
    }
}

/* "UP/DOWN" style text for several actions: what the player presses for them, short. The pairs that share a device read as one control
 * (a stick, the mouse, "D-PAD UP/DOWN"); letters of a keyboard read as "W A S D". */
static void describe(const int *actions, int n, char *out, size_t size) {
    const unsigned cap = (unsigned)size;
    unsigned id[4];
    int all_stick = 1, all_second = 1, all_mouse = 1, all_letters = 1;
    char name[4][24];
    out[0] = 0;
    for (int i = 0; i < n; i++) {
        const controls_binding_t *b = primary(actions[i]);
        id[i] = b ? b->input : 0;
        if (!id[i]) {
            text_put(out, 0, cap, "NOT SET");
            return;
        }
        all_stick &= is_stick(id[i], 0);
        all_second &= is_stick(id[i], 1);
        all_mouse &= id[i] >= IN_MOUSE + MOUSE_MOVE_LEFT && id[i] <= IN_MOUSE + MOUSE_MOVE_DOWN;
        all_letters &= id[i] >= IN_KEY + 0x04 && id[i] <= IN_KEY + 0x27;
        controls_input_name(id[i], name[i], sizeof(name[i]));
    }
    const char *whole = describe_whole(all_stick, all_second, all_mouse);
    if (whole) {
        text_put(out, 0, cap, whole);
        return;
    }
    if (all_letters) {
        describe_list(name, n, " ", out, cap);
        return;
    }
    if (n == 2) {   /* "D-PAD UP" + "D-PAD DOWN" -> "D-PAD UP/DOWN" */
        const char *x = name[0], *y = name[1];
        size_t common = 0;
        for (size_t i = 0; x[i] && x[i] == y[i]; i++) if (x[i] == ' ') common = i + 1;
        if (common && strlen(x + common) <= 6 && strlen(y + common) <= 6) {
            unsigned at = text_put_n(out, 0, cap, x, (unsigned)common);
            at = text_put(out, at, cap, x + common);
            at = text_put(out, at, cap, "/");
            text_put(out, at, cap, y + common);
            return;
        }
    }
    describe_list(name, n, " / ", out, cap);
}

/* "D-PAD LEFT" as "D-Pad Left": the words of an ASCII name past two letters take a small tail (LT, RT, X and the translations stay as they are). */
static void title_case(char *name) {
    for (char *w = name; *w;) {
        char *e = w;
        while (*e && *e != ' ' && *e != '-') e++;
        int upper = e - w > 2;
        for (char *c = w; c < e; c++) if ((unsigned char)*c >= 0x80 || (*c >= 'a' && *c <= 'z')) upper = 0;
        if (upper) for (char *c = w + 1; c < e; c++) *c = (char)(*c + ('a' - 'A'));
        w = *e ? e + 1 : e;
    }
}
/* #516: an action on a button that also has a TAP / HOLD partner names the exact input: "[Tap D-Pad Left]", "[Hold X]" (the same button's other action is a different prompt). */
static int hold_prompt(int action, dc_run_t *out) {
    if (!controls_map) return 0;
    const unsigned hold = controls_action_input(controls_map, action, 1), tap = hold ? 0 : controls_action_tap_deferred(controls_map, action) ? controls_action_input(controls_map, action, 0) : 0;
    if (!hold && !tap) return 0;
    const int as_hold = hold || hp_force_hold;
    char name[24], text[RUN_TEXT];
    controls_input_name_lang(hold ? hold : tap, name, sizeof(name));
    title_case(name);
    const char *format = as_hold ? LH("[Hold %s]") : LH("[Tap %s]");
    const char *args[] = { name };
    text_fill(text, sizeof(text), format, args, 1u);
    hp_kind = as_hold ? 2 : 1;
    put_text(&out[0], text);
    return 1;
}
/* The sentence before a [Tap ..] / [Hold ..] says "Press " or "Hold ": the bracket carries that word, so it goes (prev is the run before). */
static void trim_press_word(dc_run_t *prev) {
    if (!prev || prev->icon >= 0) return;
    const size_t n = strlen(prev->text);
    if (n >= 6 && !strcasecmp(prev->text + n - 6, "press ")) prev->text[n - 6] = 0;
    else if (n >= 5 && !strcasecmp(prev->text + n - 5, "hold ")) prev->text[n - 5] = 0;
}

/* One action: a pad button's own icon where it has one, a chord as its two icons, anything else as text. */
static int expand_action(int action, dc_run_t *out) {
    hp_kind = 0;
    if (hold_prompt(action, out)) return 1;
    const controls_binding_t *b = primary(action);
    if (!b) { put_text(&out[0], "NOT SET"); return 1; }
    int icon = controls_input_icon(controls_bind_input(b->input)), mod = b->modifier ? controls_input_icon(b->modifier) : -1;
    if (icon >= 0 && (!b->modifier || mod >= 0)) {
        int n = 0;
        if (b->modifier) { put_icon(&out[n++], mod); put_text(&out[n++], "+"); }
        put_icon(&out[n++], icon);
        return n;
    }
    char text[40];
    controls_binding_text(controls_map, action, text, sizeof(text));
    put_text(&out[0], text);
    return 1;
}

static int expand_actions(const int *actions, int n, dc_run_t *out) {
    char text[40];
    describe(actions, n, text, sizeof(text));
    put_text(&out[0], text);
    return 1;
}

/* A help message names an Xbox control by icon number (hud_messaging.c:204). What it stands for here is what the current scheme binds to
 * the action the sentence is about: the icon's own sentence decides (the left stick can be "turn left and right" or "move forward and
 * backward"), so the message name is part of the lookup. */
static int expand_icon(int data, const char *message, dc_run_t *out) {
    const char *ui_text = controls_ui_icon_text(data, keyboard_mouse);
    if (ui_text) { put_text(&out[0], ui_text); return 1; }
    data = controls_ui_icon(data);
    static const int look4[] = { ACT_LOOK_UP, ACT_LOOK_DOWN, ACT_LOOK_LEFT, ACT_LOOK_RIGHT };
    static const int move4[] = { ACT_FORWARD, ACT_BACK, ACT_STRAFE_LEFT, ACT_STRAFE_RIGHT };
    static const int turn2[] = { ACT_LOOK_LEFT, ACT_LOOK_RIGHT }, pitch2[] = { ACT_LOOK_UP, ACT_LOOK_DOWN };
    static const int walk2[] = { ACT_FORWARD, ACT_BACK }, side2[] = { ACT_STRAFE_LEFT, ACT_STRAFE_RIGHT };
    switch (data) {
    case 0: case 1: case 2: case 3: case 6: case 7: case 12: put_icon(&out[0], data); return 1;   /* plain button icons */
    case 4: put_text(&out[0], "BLACK"); return 1;
    case 5: put_text(&out[0], "WHITE"); return 1;
    case 8: put_text(&out[0], "D-PAD UP"); return 1;
    case 9: put_text(&out[0], "D-PAD DOWN"); return 1;
    case 10: put_text(&out[0], "D-PAD LEFT"); return 1;
    case 11: put_text(&out[0], "D-PAD RIGHT"); return 1;
    case 13: put_text(&out[0], "BACK"); return 1;
    case 16:   /* left stick */
        if (!strncmp(message, "tutorial_looking", 16)) return expand_actions(turn2, 2, out);
        return expand_actions(walk2, 2, out);
    case 17:   /* right stick */
        if (!strcmp(message, "tutorial_moving_1l")) return expand_actions(side2, 2, out);
        return expand_actions(pitch2, 2, out);
    case 18: return expand_action(ACT_RELOAD, out);   /* action: OpenCE's X button, also reload */
    case 19: return expand_action(ACT_GRENADE, out);
    case 21: return expand_action(ACT_FLASHLIGHT, out);   /* integrated light: OpenCE's WHITE button (#276) */
    case 20: return expand_action(ACT_FIRE, out);
    case 22: return expand_action(ACT_JUMP, out);
    case 23: return expand_action(ACT_MELEE, out);
    case 24: return expand_action(ACT_SWITCH_WEAPON, out);
    case 25: return expand_action(ACT_SWITCH_GRENADE, out);
    case 26: return expand_action(ACT_CROUCH, out);
    case 27: return expand_action(!strcmp(message, "moving_crouch_1") ? ACT_CROUCH : ACT_ZOOM, out);
    case 30: return expand_actions(move4, 4, out);
    case 31: return expand_actions(!strcmp(message, "tutorial_looking_2") ? pitch2 : look4, !strcmp(message, "tutorial_looking_2") ? 2 : 4, out);
    default: put_text(&out[0], "?"); return 1;
    }
}

static uint32_t argb_of(float c[4]) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) { float f = shz_saturatef(c[i]); v = (v << 8) | (uint32_t)(f * 255.0f + 0.5f); }
    return v;
}

static float text_line_height(void) { return hud_text_height(MSG_SCALE); }

/* Draws one run list at (x, y) (top of the first line). Returns the y below the last line. */
static float draw_runs(const dc_run_t *runs, int count, float x0, float y, uint32_t argb, const hud_globals_t *g) {
    float x = x0, line = text_line_height();
    for (int i = 0; i < count; i++) {
        if (runs[i].icon < 0) {
            const char *s = runs[i].text, *seg = s;
            for (;; s++) {
                if (*s == '\n' || !*s) {
                    char buf[RUN_TEXT];
                    size_t len = (size_t)(s - seg);
                    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
                    dce_memcpy(buf, seg, len); buf[len] = 0;
                    if (len) { hud_text(x, y, buf, MSG_SCALE, 60, argb); x += hud_text_width(buf, MSG_SCALE); }
                    if (!*s) break;
                    x = x0; y += line; seg = s + 1;   /* "|n": a new line */
                }
            }
        } else {
            /* OpenCE draws the Xbox glyph from messaging_icons (render_state_bitmap :522). The Dreamcast pad has no such buttons and the
             * glyph sheets cost 192 KB of VRAM, so the button is its letter in brackets in the message's own font and colour
             * (_hud_icon_use_color_bit kept). docs/archive/feature/HUD.md "Icons in messages". */
            const char *label = button_label(runs[i].icon);
            if (!label) continue;
            const hud_icon_t *icon = runs[i].icon < (int)g->messaging.button_icons.count ?
                hud_block_at((const uint8_t *)g, &g->messaging.button_icons, sizeof(hud_icon_t), runs[i].icon) : NULL;
            uint32_t c = icon && (icon->flags & 2) ? icon->color : argb;
            hud_text(x, y, label, MSG_SCALE, 60, c);
            x += hud_text_width(label, MSG_SCALE);
        }
    }
    return y + line;
}

static void draw_messages(int now) {
    if (covered) return;
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    if (!gb || size < sizeof(hud_globals_t)) {
        if (strcmp(diag.last_drop, "<globals>")) { printf("MSG DROPPED: the HUD globals tag is %s\n", gb ? "too small" : "not loaded"); snprintf(diag.last_drop, sizeof(diag.last_drop), "<globals>"); diag.dropped++; }
        return;
    }
    const hud_globals_t *g = (const hud_globals_t *)gb;
    int ox, oy;
    hud_calculate_point(g->messaging.absolute.corner, g->messaging.placement.x, g->messaging.placement.y, &ox, &oy);
    float y = (float)oy, line = text_line_height();
    int help_shown = 0;
    /* hud.c:473 _player_action_result_swap_for_weapon: the state message "swap_weapon" (hud message 4) with the weapon as argument 0
     * (icon 32). OpenCE shows the weapon's messaging icon; the port names it from the item message strings (the sprite sheet of the
     * messaging icons is not mapped here). It replaces the help text while it is up. */
    /* hud.c _player_action_result_enter_vehicle / exit_vehicle: the state messages "enter_vehicle" (hud message 6: the seat's and the vehicle's
     * alternate icon text as arguments 0 and 1) and "exit_vehicle" (hud message 7: the vehicle's, argument 0). They outrank the swap message the
     * way the actions do. */
    /* hud.c _player_action_result_touch_device: "custom_device" (hud message 3) when the control has a custom name, else "touch_device" (message 2, the tag's
     * alternate icon text); hud_set_state_message_text(..., TRUE) reads the custom name from the scenario's custom_object_names (hud_messaging.c :1629). */
    const char *message = veh_prompt == 1 ? "enter_vehicle" : veh_prompt == 2 ? "exit_vehicle" : veh_prompt == 3 ? "custom_device" : veh_prompt == 4 ? "touch_device" :
                          veh_prompt == 5 ? "flip_vehicle" :   /* CE fidelity G / V2: hud.c :580 _hud_message_flip_vehicle, argument 0 = the vehicle's icon text */
                          skull_name[0] ? "swap_weapon" : swap_item >= 0 ? (swap_remind ? "remind_to_switch_weapons" : "swap_weapon") : help_name;   /* a skull on offer: the swap message's button icon, the skull's own words */
    if (message[0]) {   /* help text: the level's hmt, drawn in the messaging colour (hud_messaging_update :1443) */
        const uint8_t *hmt = tag_blob(NULL, hmt_level_tag, &size);
        hud_run_t raw[12];
        int n = hmt ? hud_message_find(hmt, size, message, raw, 12) : 0;
        if (!n && hmt_default_tag != HUD_NONE) {
            hmt = tag_blob(NULL, hmt_default_tag, &size);
            n = hmt ? hud_message_find(hmt, size, message, raw, 12) : 0;
        }
        if (n) {
            dc_run_t runs[24];
            int count = 0;
            if (skull_name[0]) count = skull_prompt_runs(runs);
            else for (int i = 0; i < n && count < 20; i++) {
                if (raw[i].icon < 0) { to_ascii(raw[i].text, raw[i].length, runs[count].text, sizeof(runs[count].text)); runs[count++].icon = -1; }
                else if (raw[i].icon == 32 && veh_prompt == 3) {   /* argument 0 of custom_device: the control's custom name */
                    const uint8_t *names = tag_blob(NULL, custom_names_tag, &size);
                    const uint16_t *text;
                    int length;
                    runs[count].icon = -1;
                    if (veh_arg0 >= 0 && names && hud_string_get(names, size, veh_arg0, &text, &length)) to_ascii(text, length, runs[count].text, sizeof(runs[count].text));
                    else text_put(runs[count].text, 0, RUN_TEXT, PROMPT_FALLBACK);
                    count++;
                }
                else if ((raw[i].icon == 32 || raw[i].icon == 33) && veh_prompt) {   /* arguments 0 / 1 of a vehicle or touch_device message */
                    const uint8_t *alt = tag_blob(NULL, alt_text_tag, &size);
                    const uint16_t *text;
                    int length, arg = raw[i].icon == 32 ? veh_arg0 : veh_arg1;
                    runs[count].icon = -1;
                    if (veh_prompt == 2 && raw[i].icon == 32) arg = veh_arg0;
                    /* No string (hud_messaging.c: string_index NONE, OpenCE shows "<unknown>"),
                     * or string 0, the tag author's "<need a string entry" placeholder
                     * (the holo controls use index 0): the fallback. */
                    const int found = arg >= 0 && alt
                                      && hud_string_get(alt, size, arg, &text, &length);
                    if (found)
                        to_ascii(text, length, runs[count].text, RUN_TEXT);
                    else
                        text_put(runs[count].text, 0, RUN_TEXT, PROMPT_FALLBACK);
                    if (runs[count].text[0] == '<')
                        text_put(runs[count].text, 0, RUN_TEXT, PROMPT_FALLBACK);
                    count++;
                }
                else if (raw[i].icon == 32 && swap_item >= 0) {   /* argument 0: the weapon's name */
                    const uint8_t *items = tag_blob(NULL, items_tag, &size);
                    const uint16_t *text;
                    int length;
                    runs[count].icon = -1;
                    runs[count].text[0] = 0;
                    if (items && item_string(items, size, swap_item, &text, &length)) {
                        const int skip = hud_item_name_skip(text, length);   /* the pickup line names the weapon after "Picked up " */
                        to_ascii(text + skip, length - skip, runs[count].text, sizeof(runs[count].text));
                    }
                    count++;
                }
                else if (count < 18) {
                    const int first = count;
                    hp_kind = 0;
                    count += expand_icon(raw[i].icon, message, &runs[count]);
                    if (first > 0 && hp_kind) trim_press_word(&runs[first - 1]);   /* #516: an action named by [Tap ..] / [Hold ..] */
                }
            }
            /* a10 light_1 tutorial (OpenCE: "Press <integrated light> to use your flashlight", icon 21): a light on a button that has a TAP too reads "[Hold Y] to use your flashlight" (expand_action, #516). */
            /* hud_messaging.c:1463: flashing help takes get_flash_color of the messaging colour from the flash start */
            uint32_t color = help_flash_on && swap_item < 0 && !skull_name[0] && !veh_prompt ? hud_color_alpha(hud_flash_color(&g->messaging.color, help_flash_start, now))
                                                            : hud_color_alpha(g->messaging.color.color);
            y = draw_runs(runs, count, (float)ox, y, color, g);
            help_shown = 1;
            diag.help_shown++;
            if (strcmp(diag.last_shown, message)) {
                snprintf(diag.last_shown, sizeof(diag.last_shown), "%.39s", message);
                printf("MSG help shown '%s' at %d,%d (%d runs, %d drawn)\n", message, ox, oy, n, count);
            }
        } else if (strcmp(diag.last_drop, message)) {   /* MSGDIAG: asked for, not in either message tag */
            snprintf(diag.last_drop, sizeof(diag.last_drop), "%.39s", message);
            diag.dropped++;
            printf("MSG help DROPPED '%s': not in the level hmt (%s) nor the default hmt (%s)\n", message, diag.tags_missing & 1 ? "tag missing" : "loaded", diag.tags_missing & 2 ? "tag missing" : "loaded");
        }
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (!message[0] && mp_state_text[0]) {   /* hud.c:597: the game engine's state message where no action prompt is up, in the messaging colour; the item log below it */
        hud_text((float)ox, y, mp_state_text, MSG_SCALE, 60, hud_color_alpha(g->messaging.color.color));
        y += line;
        help_shown = 1;
    }
#endif
    /* the item log: four lines, newest first, up_time then fade_time (alpha * fade^1.9) */
    int order[MAX_LOG], n = 0;
    for (int i = 0; i < MAX_LOG; i++) if (log_lines[i].valid) order[n++] = i;
    for (int i = 1; i < n; i++)   /* compare_messages: newest first */
        for (int j = i; j > 0 && log_lines[order[j]].start > log_lines[order[j - 1]].start; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
    float line_top = help_shown ? y : (float)oy;
    for (int k = 0; k < n; k++) {
        int i = order[k];
        float elapsed = (float)(now - log_lines[i].start);
        float up = g->messaging.up_time * HUD_TICKS, fade_ticks = g->messaging.fade_time * HUD_TICKS;
        float alpha = g->messaging.text_color[0];   /* real_argb_color: alpha first */
        if (elapsed > up) {
            float f = 1.0f - (elapsed - up) / fade_ticks;
            f = shz_saturatef(f);
            alpha *= powf(f, 1.9f);
        }
        if (elapsed >= up + fade_ticks) {
            if (!log_lines[i].announced) {   /* MSGDIAG: never on screen: the clock the line was stamped with is not the one it is drawn with */
                diag.dropped++;
                printf("MSG item DROPPED '%s': expired before it was drawn (start %d, now %d, %d ticks)\n", log_lines[i].text, log_lines[i].start, now, now - log_lines[i].start);
            }
            log_lines[i].valid = 0; continue;
        }
        if (!log_lines[i].announced) {
            log_lines[i].announced = 1;
            diag.item_shown++;
            printf("MSG item shown '%s' at %d,%d (start %d, now %d)\n", log_lines[i].text, ox, (int)line_top, log_lines[i].start, now);
        }
        float c[4] = { alpha, g->messaging.text_color[1], g->messaging.text_color[2], g->messaging.text_color[3] };
        hud_text((float)ox, line_top, log_lines[i].text, MSG_SCALE, 60, argb_of(c));
        line_top += g->messaging.spacing * line;
    }
    if (saving.on) {   /* F-SAVING-LINE: the second line of the log (under "Checkpoint... done"), the item's font, colour and fade */
        const float up = (float)hud_game_saving_up(saving.start, saving.done), fade_ticks = g->messaging.fade_time * HUD_TICKS;
        const float elapsed = (float)(now - saving.start);
        float alpha = g->messaging.text_color[0] * HUD_SAVING_DIM;   /* Gouache: a whisper under the checkpoint line, never louder than it */
        if (saving.done >= 0 && elapsed > up) {
            float f = 1.0f - (elapsed - up) / (fade_ticks > 0.0f ? fade_ticks : 1.0f);
            f = shz_saturatef(f);
            alpha *= powf(f, 1.9f);
            if (f <= 0.0f) saving.on = 0;
        }
        if (saving.on) {
            float c[4] = { alpha, g->messaging.text_color[1], g->messaging.text_color[2], g->messaging.text_color[3] };
            hud_text((float)ox, (float)oy + g->messaging.spacing * line, "SAVING", MSG_SCALE, 60, argb_of(c));   /* fixed: the log's origin + one line step, never moved by the log (Cortana / Gouache) */
        }
    }
}

void hud_game_swap_prompt(int string_index) { swap_item = string_index; swap_remind = 0; }
void hud_game_skull_prompt(const char *name, int drop) {
    skull_drop_prompt = drop;
    if (!name) { skull_name[0] = 0; return; }
    text_put(skull_name, 0, sizeof(skull_name), name);
    for (char *c = skull_name; *c; c++) if ((unsigned char)*c == 0xF1u) *c = 'n';   /* Pinata: the HUD font has no n with a tilde */
}
void hud_game_remind_prompt(int string_index) { swap_item = string_index; swap_remind = string_index >= 0; }
void hud_game_vehicle_prompt(int kind, int arg0, int arg1) { veh_prompt = kind; veh_arg0 = arg0; veh_arg1 = arg1; }

void hud_game_help(const char *name) {
    if (!name) { help_name[0] = 0; return; }
    if (strncmp(name, help_name, sizeof(help_name) - 1)) { diag.help_set++; printf("MSG help queued '%s'\n", name); }
    strncpy(help_name, name, sizeof(help_name) - 1);
    help_name[sizeof(help_name) - 1] = 0;
}

static void clear_lines(void) {
    help_name[0] = 0;
    dce_memset(log_lines, 0, sizeof(log_lines));
}
void hud_game_clear(void) {
    clear_lines();
    saving.on = 0;
}

void hud_game_saving(int begin, int now) {
    if (begin < 0) saving.on = 0;   /* a load dropped the write: no line */
    else if (begin) { saving.on = 1; saving.start = now; saving.done = -1; }
    else if (saving.on && saving.done < 0) saving.done = now;
}

void hud_game_autosave(int begin, int now) {
    uint32_t size;
    const uint8_t *gb = hud_game_ready() < 0 || hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    const hud_globals_t *hg = gb && size >= sizeof(hud_globals_t) ? (const hud_globals_t *)gb : NULL;
    clear_lines();   /* hud_autosave clears the messages; the SAVING line stays (it outlives "Checkpoint... done" until the write returned) */
    if (!hg) return;
    if (begin && hg->checkpoint_sound.index != HUD_NONE) sfx_play(hg->checkpoint_sound.index, 255, 128);   /* hud.c:881 unspatialized_impulse_sound_new at scale 1.0: the gain is the sound's own (the index's gain table) */
    int index = begin ? hg->checkpoint_begin : hg->checkpoint_end;
    if (index >= 0) hud_game_item(index, 0, now);
}

void hud_game_help_flash(int on, int now) {
    if (on && !help_flash_on) help_flash_start = now;   /* scripted_hud_set_flashing_state: the start time is set on the rising edge */
    help_flash_on = on != 0;
}

int hud_game_help_screen_text(int index, char *out, int cap) {
    uint32_t size;
    const uint8_t *ustr = hud_game_ready() < 0 ? NULL : tag_blob(NULL, help_text_tag, &size);
    const uint16_t *text;
    int length;
    out[0] = 0;
    if (!ustr || !hud_string_get(ustr, size, index, &text, &length)) return 0;
    hud_help_expand(text, length, controls_map, out, cap);   /* hud_help.h: the %name tokens as this pad's controls */
    return 1;
}

void hud_game_help_message(int index) {
    uint32_t size;
    const uint8_t *hmt = hud_game_ready() < 0 || index < 0 ? NULL : tag_blob(NULL, hmt_level_tag, &size);
    char name[33];
    if (!hmt || !hud_message_name(hmt, size, index, name)) { help_name[0] = 0; return; }
    hud_game_help(name);
}

/* #305: an objective message's '|n' continuation lines (a '\n' then spaces) join the line above with one space; each line that starts with a bullet (» as '>', or '>>')
 * stays its own line without the bullet. In place, never longer: the pause panel wraps every '\n' line by words (menu_draw.c card_extra_wrapped). */
static void objective_lines(char *s) {
    char *w = s;
    int start = 1;   /* at the start of a line */
    for (const char *r = s; *r;) {
        if (*r == '\n') {
            const char *q = r + 1;
            while (*q == ' ') q++;
            if (*q == '>' || *q == 0) { if (w > s && w[-1] != '\n') *w++ = '\n'; start = 1; }
            else if (w > s && w[-1] != '\n' && w[-1] != ' ') *w++ = ' ';
            r = q;
            continue;
        }
        if (start && (*r == '>' || *r == ' ')) { r++; continue; }
        start = 0;
        *w++ = *r++;
    }
    while (w > s && (w[-1] == '\n' || w[-1] == ' ')) w--;
    *w = 0;
}

int hud_game_message_text(int index, char *out, int cap) {
    uint32_t size;
    const uint8_t *hmt = hud_game_ready() < 0 || index < 0 ? NULL : tag_blob(NULL, hmt_level_tag, &size);
    char name[33];
    hud_run_t runs[12];
    out[0] = 0;
    if (!hmt || !hud_message_name(hmt, size, index, name)) return 0;
    int n = hud_message_find(hmt, size, name, runs, 12), k = 0;
    for (int i = 0; i < n && k < cap - 1; i++) {
        if (runs[i].icon >= 0) continue;
        char piece[RUN_TEXT];
        to_ascii(runs[i].text, runs[i].length, piece, sizeof(piece));
        const char *p = piece;
        k += snprintf(out + k, (size_t)(cap - k), "%s", p);
    }
    objective_lines(out);   /* the » markers and '|n' lines of the objective messages */
    const char *tr = LH(out);   /* D2 T: the objective in the player's language (the pause draws it as is) */
    if (tr != out) snprintf(out, (size_t)cap, "%s", tr);
    return out[0] != 0;
}

void hud_game_item(int string_index, int quantity, int ticks) {
    if (hud_game_ready() < 0) return;
    uint32_t size;
    const uint8_t *items = tag_blob(NULL, items_tag, &size);
    const uint16_t *text;
    int length;
    if (!items || !item_string(items, size, string_index, &text, &length)) {
        diag.dropped++;
        printf("MSG item #%d DROPPED: %s\n", string_index, items ? "no such string in the item messages" : "the item messages tag is not loaded");
        return;
    }
    char raw[96], out[192];
    to_ascii(text, length, raw, sizeof(raw));
    const char *tr = LH(raw);   /* D2 T: the item line in the player's language before its count (the translation keeps the one %d) */
    if (tr != raw) snprintf(raw, sizeof(raw), "%s", tr);
    char *d = strstr(raw, "%d");
    if (d) { *d = 0; snprintf(out, sizeof(out), "%s%d%s", raw, quantity, d + 2); }
    else snprintf(out, sizeof(out), "%s", raw);
    int slot = 0, oldest = ticks + 1;   /* find_free_hud_message: a free line, else the oldest */
    for (int i = 0; i < MAX_LOG; i++) {
        if (!log_lines[i].valid) { slot = i; oldest = -1; break; }
        if (log_lines[i].start < oldest) { oldest = log_lines[i].start; slot = i; }
    }
    snprintf(log_lines[slot].text, sizeof(log_lines[slot].text), "%s", out);
    log_lines[slot].start = ticks;
    log_lines[slot].valid = 1;
    log_lines[slot].announced = 0;
    diag.item_set++;
    snprintf(diag.last_item, sizeof(diag.last_item), "%.47s", out);
    printf("MSG item queued #%d '%s' (tick %d)\n", string_index, out, ticks);
}

void hud_game_hit(int ticks, const float source[3], const float eye[3], const float right[3], const float forward[3], const float up[3]) {
    if (!ready) return;
    hud_damage_hit(&state, ticks, eye, right, forward, up, source);
}

/* ---- sounds (hud_unit.c:418 hud_play_unit_sounds, hud_sounds.c:55 hud_play_sound; the portable part is hud_sound.c) ----
 * OpenCE builds a flag word each frame and the unhi sounds block plays one sound per latched flag: an impulse (shield_hit, re-fired
 * on each new rising edge of its flag) or a loop (lsnd, plays while the flag stays set and is stopped when it clears). Confirmed
 * against a10's ui\hud\cyborg block: flag 1 shield recharging -> shield_charge, 2 shield damage -> shield_hit, 4 shield low ->
 * shield_low, 8 shield empty -> shield_depleted, 16 health low -> health_low_heart (the lsnd wrappers 1417/1419/1421/1423 only name
 * the snd! beside them). Flags follow the held last_shield (hud_unit_update), the script hide bits and the dead/visible gate.
 * Dreamcast adaptations: sfx.c has no looping voice, so a loop re-triggers its clip every clip length while the flag is set and is
 * stopped on its channel when the flag clears (only while the clip should still be running, the channel is reused), on death, hide,
 * reset and shutdown. The volumes (HUD_SND_VOL_*) are a Dreamcast mix choice, not tag data: the tag's per-sound scale (0.0 in a10,
 * hud_sounds.c:97,104) is not mapped to gain. */
static int snd_play(void *user, uint32_t tag, int volume) { (void)user; return sfx_play(tag, volume, 128); }
static void snd_stop(void *user, int chan) { (void)user; sfx_stop(chan); }
static uint32_t snd_ms(void *user, uint32_t tag) { (void)user; return sfx_duration_ms(tag); }
static const hud_sound_io_t sound_io = { NULL, snd_play, snd_stop, snd_ms };

static void play_hud_sounds(const hud_frame_t *f) {
    hud_sound_in_t in = { f->visible, f->dead, (f->hide & HUD_PIECE_ALL) != 0, (f->hide & HUD_PIECE_SHIELD) != 0, (f->hide & HUD_PIECE_HEALTH) != 0,
                          f->shield_charging, f->shield, f->health, state.last_shield };
    const uint32_t flags = hud_sound_flags(&in);
    hud_sound_update(&sounds, &sound_io, flags, f->ticks);
    /* F-RUMBLE-HEARTBEAT: the Jump Pack beats on the same alarm: it starts with shield low / empty (flags 4, 8: shield < 25 %), goes on while the shield recharges and ends when it is full, dead or hidden. */
    if (!f->visible || f->dead || (f->hide & (HUD_PIECE_ALL | HUD_PIECE_SHIELD))) beat_on = 0;
    else if (flags & ((1u << 2) | (1u << 3))) beat_on = 1;
    else if (f->shield >= 1.0f) beat_on = 0;
    beat_shield = beat_on ? f->shield : -1.0f;
}

float hud_game_shield_beat(void) { return beat_shield; }

void hud_game_silence(void) { hud_sound_stop_loops(&sounds, &sound_io); }

/* ---- screen effects: the letterbox, the chapter title and the fade ---- */
static struct { int on, last; float amount; } letterbox;
/* cinematics.c :263 cinematic_set_title_delayed: four title slots, each with its own layout from the scenario's chapter title (bounds, justification, colours, fade times). */
#define TITLE_SLOTS 4
static struct { int string, start, up, no_shadow, fade_in, fade_out, right; float left, top; uint32_t rgb; } titles[TITLE_SLOTS] = { { .string = -1 }, { .string = -1 }, { .string = -1 }, { .string = -1 } };
static struct { uint32_t rgb; int ticks, start, out, active; } fade;
static struct { uint32_t rgb; int ticks, start, active, fade; float intensity; } flash;   /* a damage effect's screen flash; fade: the jpt fade_function (OBJFUNC_TRANSITION_*) */

static const pvr_poly_hdr_t *blend_header(void) {   /* untextured, source alpha over what is behind */
    static pvr_poly_hdr_t header;
    static int built;
    if (!built) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = PVR_BLEND_INVSRCALPHA;
        pvr_poly_compile(&header, &c);
        built = 1;
    }
    return &header;
}

static void screen_rect(float x0, float y0, float x1, float y1, uint32_t argb) {
    float x[4] = { x0, x1, x0, x1 }, y[4] = { y0, y0, y1, y1 };
    quad(blend_header(), x, y, 0, 0, 0, 0, argb, argb);
}

static const pvr_poly_hdr_t *additive_header(void) {   /* untextured, source alpha added to what is behind (a lighten flash) */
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

void hud_game_screen_reset(void) {
    dce_memset(&flash, 0, sizeof(flash));
    dce_memset(&letterbox, 0, sizeof(letterbox));
    for (int i = 0; i < TITLE_SLOTS; i++) titles[i].string = -1;
    fade.active = 0;
}

void hud_game_screen(int kind, int arg, uint32_t rgb, int now) {
    if (kind == CAMP_SCREEN_LETTERBOX) { letterbox.on = arg != 0; letterbox.last = now; }
    else if (kind == CAMP_SCREEN_TITLE) {   /* arg = the string, rgb = the value: up_time ticks | no_shadow << 12 (0: a package from before MAP_STARTS P6, up 120 with a shadow) */
        hud_game_title(arg, rgb, NULL, now);
    }
    else if (kind == CAMP_SCREEN_FLASH) {   /* player_effects.c:792-794: lighten, intensity = transition_function_evaluate(fade_function, maximum * time left / duration) */
        flash.rgb = rgb & 0xffffff; flash.ticks = arg & 0xffff; flash.start = now; flash.intensity = (float)(arg >> 16 & 0xff) * (1.0f / 255.0f);
        flash.fade = (int)((unsigned)arg >> 24);   /* #349: bits 24-31; a package from before it writes 0 = linear (the old picture) */
        flash.active = flash.ticks > 0;
    }
    else if (kind == CAMP_SCREEN_FADE_IN || kind == CAMP_SCREEN_FADE_OUT) {
        fade.rgb = rgb & 0xffffff; fade.ticks = arg; fade.start = now; fade.out = kind == CAMP_SCREEN_FADE_OUT; fade.active = 1;
    }
}

/* cinematics.c:295 cinematic_render: bars of 12.5% of the screen that grow and shrink by a second; the title of the scenario's chapter
 * titles (every campaign title: top 425, right 597, right justified, plain, white clamped to 0.8, a black shadow unless the title's shadow alpha is 0,
 * fade in 30, full until up_time, fade out 30 ticks: cinematics.c:395-499, checked by the converter); player_effects.c screen_fade. */
/* The chapter title (cinematics.c:395-499): kept apart so a baked scene can draw it too (hud_game_scene_title). Each slot draws in its own layout: from its bounds' left (left
 * justified) or to the right edge, the title's own colour (white is clamped to 0.8), a black shadow unless the title's shadow alpha is 0. A fade out time of 0 ends the title at up_time. */
static void draw_title(int now) {
    uint32_t size;
    const uint8_t *ustr = NULL;
    for (int slot = 0; slot < TITLE_SLOTS; slot++) {
        if (titles[slot].string < 0) continue;
        float t = (float)(now - titles[slot].start), amount = 1.0f;
        const float up = (float)titles[slot].up, fade_in = (float)titles[slot].fade_in, fade_out = (float)titles[slot].fade_out;
        if (t >= up + fade_out) { titles[slot].string = -1; continue; }   /* cinematics.c:495: gone at up_time + fade_out_time */
        if (t < fade_in) amount = t / fade_in;
        else if (t > up) amount = 1.0f - (t - up) / fade_out;   /* :417 fades out from up_time */
        amount = shz_saturatef(amount);
        if (!ustr) ustr = hud_game_ready() < 0 ? NULL : tag_blob(NULL, help_text_tag, &size);
        const uint16_t *text;
        int length;
        if (ustr && hud_string_get(ustr, size, titles[slot].string, &text, &length)) {
            char line[96];
            to_ascii(text, length, line, sizeof(line));
            uint32_t a = (uint32_t)(amount * 255.0f + 0.5f);
            float x = titles[slot].right ? 597.0f - hud_text_width(line, MESSAGE_SCALE) : titles[slot].left;
            uint32_t rgb = titles[slot].rgb == 0xffffffu ? 0xccccccu : titles[slot].rgb;   /* white, clamped to 0.8 */
            if (!titles[slot].no_shadow) hud_text(x + 1.0f, titles[slot].top + 1.0f, line, MESSAGE_SCALE, 80, a << 24);   /* the shadow */
            hud_text(x, titles[slot].top, line, MESSAGE_SCALE, 80, (a << 24) | rgb);
        }
    }
}

/* cinematic_set_title: start a title in a free slot (else the oldest). value: up_time | no_shadow << 12; layout NULL: the standard one (top 425, right 597, right justified, white, fade 30 / 30),
 * else layout[0..5] = left, top, right justified (0 / 1), fade in, fade out, colour (0xrrggbb) as build_cinematics.py TITLE writes them. */
void hud_game_title(int string, uint32_t value, const float layout[6], int now) {
    int slot = 0;
    for (int i = 0; i < TITLE_SLOTS; i++) {
        if (titles[i].string < 0) { slot = i; break; }
        if (titles[i].start < titles[slot].start) slot = i;
    }
    titles[slot].string = string; titles[slot].no_shadow = (int)((value >> 12) & 1u); titles[slot].up = (value & 4095u) ? (int)(value & 4095u) : 120; titles[slot].start = now;
    titles[slot].left = 0.0f; titles[slot].top = 425.0f; titles[slot].right = 1; titles[slot].fade_in = 30; titles[slot].fade_out = 30; titles[slot].rgb = 0xffffffu;
    if (layout) {
        titles[slot].left = layout[0]; titles[slot].top = layout[1]; titles[slot].right = layout[2] != 0.0f;
        titles[slot].fade_in = (int)layout[3]; titles[slot].fade_out = (int)layout[4]; titles[slot].rgb = (uint32_t)layout[5] & 0xffffffu;
    }
}

/* A baked scene's chapter title (2026-10-30, c10's x50): the scene's own overlay calls this after hud_game_screen(2, ...) started the title. */
void hud_game_scene_title(int now) {
    if (ready) draw_title(now);
}

static void draw_screen_effects(int now) {
    /* Full screen effects reach both edges in widescreen: the squeeze maps x about 320, so the rect widens by 1/squeeze (4:3 unchanged); in the 768x480 mode
     * the frame is hud_off wider on each side, in HUD units hud_off / hud_scale_x. */
    const float half = 320.0f + hud_off / hud_scale_x;
    const float full_x0 = 320.0f - half / squeeze, full_x1 = 320.0f + half / squeeze;
    if (letterbox.on || letterbox.amount > 0.0f) {
        float elapsed = (float)(now - letterbox.last) * (1.0f / HUD_TICKS);
        letterbox.last = now;
        letterbox.amount += letterbox.on ? elapsed : -elapsed;
        letterbox.amount = shz_saturatef(letterbox.amount);
        if (letterbox.amount > 0.0f) {
            float bar = letterbox.amount * 0.125f * HUD_HEIGHT;
            screen_rect(full_x0, 0, full_x1, bar, 0xff000000);
            screen_rect(full_x0, HUD_HEIGHT - bar, full_x1, HUD_HEIGHT, 0xff000000);
        }
    }
    draw_title(now);
    if (flash.active) {
        float left = 1.0f - shz_divf_fsrra((float)(now - flash.start), (float)flash.ticks);
        if (left <= 0.0f) flash.active = 0;
        else {
            float quad_x[4] = { full_x0, full_x1, full_x0, full_x1 }, quad_y[4] = { 0, 0, HUD_HEIGHT, HUD_HEIGHT };
            uint32_t argb = ((uint32_t)(objfunc_transition(flash.fade, flash.intensity * left) * 255.0f + 0.5f) << 24) | flash.rgb;   /* #349: the curve of the maximum times the time left (:792-794) */
            quad(additive_header(), quad_x, quad_y, 0, 0, 0, 0, argb, argb);
        }
    }
    if (fade.active) {
        float alpha = 0.0f, t = (float)(now - fade.start);
        const float done = fade.ticks > 0 ? shz_divf_fsrra(t, (float)fade.ticks) : 1.0f;
        alpha = fade.out ? done : 1.0f - done;
        alpha = shz_saturatef(alpha);
        if (!fade.out && alpha <= 0.0f) fade.active = 0;
        else screen_rect(full_x0, 0, full_x1, HUD_HEIGHT, ((uint32_t)(alpha * 255.0f + 0.5f) << 24) | fade.rgb);
    }
}

/* The scope pictures (hud_scope.h): primitives only, no texture. OpenCE's screen effect (interface.c interface_draw_screen :567) runs when the player
 * is zoomed with a weapon that has one; the sniper's (rounded box) and the pistol's (round spot) are drawn. The green is the sniper's integrated night
 * vision, active zoomed with the sniper (level.c, units.c:2441); the pistol's effect has no tint. Drawn under the crosshairs and the rest of the HUD. */
static void draw_scope(int shape, float full_x0, float full_x1, int night_vision) {
    static hud_scope_t geo[HUD_SCOPE_SHAPES];
    static float built_x0[HUD_SCOPE_SHAPES], built_x1[HUD_SCOPE_SHAPES];
    static int built[HUD_SCOPE_SHAPES];
    if (!built[shape] || built_x0[shape] != full_x0 || built_x1[shape] != full_x1) {
        hud_scope_build(&geo[shape], shape, full_x0, full_x1);
        built_x0[shape] = full_x0; built_x1[shape] = full_x1; built[shape] = 1;
    }
    const hud_scope_t *g = &geo[shape];
    const float (*lists[3])[2] = { g->outside, g->outline, g->fill };
    const unsigned char *ends[3] = { g->outside_end, g->outline_end, g->fill_end };
    const int counts[3] = { g->outside_count, g->outline_count, night_vision ? g->fill_count : 0 };
    const uint32_t colours[3] = { HUD_SCOPE_DIM_ARGB, HUD_SCOPE_OUTLINE_ARGB, HUD_SCOPE_GREEN_ARGB };
    for (int l = 0; l < 3; l++) {
        if (counts[l] < 3) continue;
        pvr_prim((void *)blend_header(), sizeof(pvr_poly_hdr_t));   /* #576: one header per list; its strips share their vertices, none repeats one (hud_scope.h) */
        const float z = next_z;
        next_z += 0.01f;
        for (int i = 0; i < counts[l]; i++) {   /* straight into the store queues, as quad_verts */
            pvr_vertex_t *d = pvr_dr_target();
            d->flags = ends[l][i] ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;   /* the TA keeps the header across strips */
            d->x = (shz_lerpf(320.0f, lists[l][i][0], squeeze)) * hud_scale_x + hud_off;
            d->y = lists[l][i][1] * hud_scale;
            d->z = z;
            d->u = 0.0f; d->v = 0.0f;
            d->argb = colours[l];
            d->oargb = 0;
            pvr_dr_commit(d);
        }
    }
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && WPN_H2_ON
#define H2_SCOPE_CENTRE_X 320.0f   /* the 640 x 480 HUD's centre */
#define H2_SCOPE_CENTRE_Y 240.0f
#define H2_SCOPE_MIRRORS 4          /* a mask is the top left quarter, drawn four times */
#define H2_SCOPE_ZOOM_LEVELS 2
#define H2_SCOPE_LAYER_Z 0.01f      /* each layer a little nearer than the last */
#define H2_SCOPE_STRIPS_HEAD 4u     /* u16 strips, u16 pad */
#define H2_SCOPE_RGB_MASK 0x00FFFFFFu
#define H2_SCOPE_BLUE_RGB 0x0075BAFFu   /* the HUD blue of the pieces on the aim shader */
#define H2_SCOPE_AIM_RGB 0x00FF0000u    /* the same shader's colour on a target */

/* x = sx + fx u, y = sy + fy v (h2_scopes.MIRRORS) */
static const float h2_scope_mirror[H2_SCOPE_MIRRORS][4] = {
    { 0, 1, 0, 1 },
    { 1, -1, 0, 1 },
    { 0, 1, 1, -1 },
    { 1, -1, 1, -1 },
};

/* one flat vertex at HUD position x, y, squeezed about the centre like draw_scope */
static inline void h2_scope_vertex(float x, float y, float z, uint32_t argb, int last) {
    pvr_vertex_t *d = pvr_dr_target();
    d->flags = last ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    d->x = shz_lerpf(H2_SCOPE_CENTRE_X, x, squeeze) * hud_scale_x + hud_off;
    d->y = y * hud_scale;
    d->z = z;
    d->u = 0.0f;
    d->v = 0.0f;
    d->argb = argb;
    d->oargb = 0;
    pvr_dr_commit(d);
}

/* a mask layer: its quarter strips, four times mirrored, stretched over full_x0 .. + width */
static void h2_scope_mask(const wpn_scope_layer_t *L, float z, float full_x0, float width) {
    const uint8_t *q = (const uint8_t *)(L + 1);
    const unsigned strips = *(const uint16_t *)q;
    const uint16_t *lens = (const uint16_t *)(q + H2_SCOPE_STRIPS_HEAD);
    const unsigned lens_bytes = (2u * strips + 3u) & ~3u;   /* padded to 4 B */
    const int16_t (*xy)[2] = (const int16_t (*)[2])(q + H2_SCOPE_STRIPS_HEAD + lens_bytes);
    const float unit = 1.0f / WPN_SCOPE_MASK_UNIT;
    for (int m = 0; m < H2_SCOPE_MIRRORS; m++) {
        const float *mr = h2_scope_mirror[m];
        unsigned at = 0;
        for (unsigned s = 0; s < strips; s++) {
            for (unsigned i = 0; i < lens[s]; i++) {
                const float u = mr[0] + mr[1] * (float)xy[at][0] * unit;
                const float v = mr[2] + mr[3] * (float)xy[at][1] * unit;
                const int last = i + 1 == lens[s];
                h2_scope_vertex(full_x0 + u * width, v * HUD_HEIGHT, z, L->argb, last);
                at++;
            }
        }
    }
}

/* A piece drawn in the HUD blue goes red while the aim assist holds a target, as Halo 2's
 * aim shader does; the alpha step of the layer stays. */
static uint32_t h2_scope_piece_argb(const wpn_scope_layer_t *L, int on_target) {
    if (on_target && (L->argb & H2_SCOPE_RGB_MASK) == H2_SCOPE_BLUE_RGB)
        return (L->argb & ~H2_SCOPE_RGB_MASK) | H2_SCOPE_AIM_RGB;
    return L->argb;
}

/* a piece layer: rectangles at their Halo 2 size about the screen's centre, one strip each */
static void h2_scope_piece(const wpn_scope_layer_t *L, float z, int on_target) {
    const uint32_t argb = h2_scope_piece_argb(L, on_target);
    const int16_t (*r)[4] = (const int16_t (*)[4])(L + 1);
    const float k = 1.0f / WPN_SCOPE_PIECE_UNIT;
    for (unsigned j = 0; j < L->count; j++) {
        const float x0 = H2_SCOPE_CENTRE_X + r[j][0] * k;
        const float y0 = H2_SCOPE_CENTRE_Y + r[j][1] * k;
        const float x1 = H2_SCOPE_CENTRE_X + r[j][2] * k;
        const float y1 = H2_SCOPE_CENTRE_Y + r[j][3] * k;
        h2_scope_vertex(x0, y0, z, argb, 0);
        h2_scope_vertex(x0, y1, z, argb, 0);
        h2_scope_vertex(x1, y0, z, argb, 0);
        h2_scope_vertex(x1, y1, z, argb, 1);
    }
}

/* A zoomed Halo 2 gun's own scope (weapon.h wpn_scope_layer_t): flat shapes in one colour a
 * layer, no texture, one header a layer (the TA keeps it; strips end with EOL). Returns 0 when
 * the gun has none. */
static int draw_h2_scope(int kind, int zoom_level, float full_x0, float full_x1, int on_target) {
    const unsigned layers = weapon_h2_scope_layers((unsigned)kind);
    if (!layers)
        return 0;
    if (zoom_level < 0 || zoom_level >= H2_SCOPE_ZOOM_LEVELS)
        return 1;
    const float width = full_x1 - full_x0;
    for (unsigned l = 0; l < layers; l++) {
        const wpn_scope_layer_t *L = weapon_h2_scope_layer((unsigned)kind, l);
        if (!(L->zoom & (1u << zoom_level)))
            continue;
        pvr_prim((void *)blend_header(), sizeof(pvr_poly_hdr_t));
        const float z = next_z;
        next_z += H2_SCOPE_LAYER_Z;
        if (L->kind == WPN_SCOPE_MASK)
            h2_scope_mask(L, z, full_x0, width);
        else
            h2_scope_piece(L, z, on_target);
    }
    return 1;
}

/* A zoomed Halo 2 gun's scope: its own; without one (a weapons.bin baked before them) a Halo CE
 * scope, the sniper's for the sniper and beam rifles, the pistol's for the battle rifle and
 * carbine, no night vision. The rocket launcher has none, as the Halo CE one. */
static void h2_scope_zoomed(const hud_frame_t *f) {
    const int kind = f->weapon_kind;
    if (f->veh_weapon > 0 || f->zoom_level < 0 || kind < WPN_CE_TYPES || kind >= WPN_BASE_TYPES)
        return;
    const float half = H2_SCOPE_CENTRE_X + shz_divf(hud_off, hud_scale_x);
    const float reach = shz_divf(half, squeeze);
    const float x0 = H2_SCOPE_CENTRE_X - reach;
    const float x1 = H2_SCOPE_CENTRE_X + reach;
    if (draw_h2_scope(kind, f->zoom_level, x0, x1, f->autoaim_level > 0.0f))
        return;
    const int sniper = kind == WPN_H2_SNIPER_RIFLE || kind == WPN_H2_BEAM_RIFLE;
    const int pistol = kind == WPN_H2_BATTLE_RIFLE || kind == WPN_H2_CARBINE;
    if (sniper)
        draw_scope(HUD_SCOPE_SNIPER, x0, x1, 0);
    else if (pistol)
        draw_scope(HUD_SCOPE_PISTOL, x0, x1, 0);
}
#endif

static void hud_game_frame_inner(const hud_frame_t *f);

void hud_game_timer(int ticks, int flash, int time_up, int corner, int x, int y, int reference, int now) {
    if (!ready) return;
    hud_timer_render(&sink, hudg_tag, digits_tag, ticks, flash, time_up, corner, x, y, reference, now);
}

void hud_game_cover(int on) { covered = on != 0; }

void hud_game_messages_first(void) {
    if (!HUD_MESSAGES_FIRST || !ready) return;
    draw_messages((int)(timer_ms_gettime64() * 30 / 1000));   /* the game tick hud_game_frame's f->ticks is */
    messages_early = 1;
}

void hud_game_frame(const hud_frame_t *f) {
    prof_mark = timer_us_gettime64();
    hud_game_frame_inner(f);
    messages_early = 0;
    prof_lap(HUD_PROF_MESSAGES);   /* whatever the inner frame did after its last lap (an early return lands here too) */
    if (ready) draw_screen_effects(f->ticks);
    prof_lap(HUD_PROF_SCREEN);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The Halo CE crosshair and weapon block, or for a Halo 2 gun without its own HUD the Halo 2
 * ammo block where the Halo CE block's box ends (a dry pass finds it). Dual wield: the left
 * gun's block at the top left, mirrored across HUD_LEFT_BLOCK_AXIS; one shared crosshair.
 * drew: the hands whose Halo 2 gun already drew its own HUD (H2GUNS_DREW_*), skipped here. */
static void hud_weapon_mp(const hud_frame_t *f, uint32_t wphi, int now, unsigned drew) {
    const int right_own = (drew & H2GUNS_DREW_RIGHT) != 0;
    const int left_own = (drew & H2GUNS_DREW_LEFT) != 0;
    if (!right_own && !(f->hide & HUD_PIECE_CROSSHAIR) && !f->seat_no_crosshair)
        hud_crosshairs_draw(&state, &sink, wphi, &weapon_state, now);
    const int right_h2 = !right_own && f->veh_weapon <= 0 && f->weapon_kind >= WPN_CE_TYPES
                      && f->weapon_kind < WPN_BASE_TYPES;
    const int left_h2 = !left_own && f->off_active && f->off_kind >= WPN_CE_TYPES
                     && f->off_kind < WPN_BASE_TYPES;
    if (right_own && !left_h2)
        return;
    int saved[HUD_FLASH_REFERENCES];
    shz_memcpy4(saved, state.weapon_flash, sizeof(saved));   /* the dry pass keeps the clocks */
    int have_box = 0;
    if (right_h2 || left_h2)
        have_box = block_box(&state, &sink, wphi, &weapon_state, now, digits_tag);
    shz_memcpy4(state.weapon_flash, saved, sizeof(saved));
    const float box_right = sink_max_x;
    const float box_top = sink_max_y - H2B_H * hud_size;
    if (!right_own && !right_h2) {
        hud_weapon_render(&state, &sink, wphi, &weapon_state, now, digits_tag);
    } else if (right_h2 && have_box) {
        h2_block(&sink, box_right, box_top, f->weapon_kind, f->mag, f->mag_capacity,
                 f->reserve, f->heat, f->age, f->overheated);
    }
    if (have_box && left_h2) {
        const float left = 2.0f * HUD_LEFT_BLOCK_AXIS - box_right + H2B_W * hud_size;
        h2_block(&sink, left, box_top, f->off_kind, f->off_mag, f->off_mag_capacity,
                 f->off_reserve, f->off_heat, f->off_age, f->off_overheated);
    }
}
#endif

static void hud_game_frame_inner(const hud_frame_t *f) {
    controls_map = f->controls;
    keyboard_mouse = f->keyboard_mouse;
    if (hud_game_ready() < 0) {   /* never hide a failure: say what could not be read */
        char text[96];
        /* LANG DEV BEGIN: a developer's line, English only (tools/lang_strings.py) */
        snprintf(text, sizeof(text), "HUD: cannot read %s", fail_reason ? fail_reason : "assets");
        /* LANG DEV END */
        hud_small_text(20, 20, text, 0xffff5050);
        return;
    }
    next_z = HUD_Z;
    int now = f->ticks;
    if (f->weapon_kind != last_weapon) {   /* hud_weapon.c:715-723: the crosshair state is cleared only when the unit changes to NO weapon; a swap keeps the latches and flash references */
        if (f->weapon_kind < 0) {
            for (int i = 0; i < HUD_CROSSHAIR_STATES; i++) state.crosshair[i] = -1;
            state.crosshair[XH_AIM] = state.crosshair[XH_ZOOM] = 0;
            for (int i = 0; i < HUD_FLASH_REFERENCES; i++) state.weapon_flash[i] = -1;
        }
        last_weapon = f->weapon_kind;
    }
    dce_memset(&weapon_state, 0, sizeof(weapon_state));
    weapon_state.has_weapon = f->weapon_kind >= 0 || f->veh_weapon > 0;
    weapon_state.magazine_count = f->mag_capacity > 0;
    weapon_state.heat = f->heat;
    weapon_state.age = f->age;
    weapon_state.overheated = f->overheated;
    weapon_state.mag[0].reloading = f->reloading;
    weapon_state.mag[0].can_fire = f->can_fire;
    weapon_state.mag[0].rounds_loaded = f->mag;
    weapon_state.mag[0].rounds_loaded_max = f->mag_capacity;
    weapon_state.mag[0].rounds_remaining = f->reserve;
    weapon_state.mag[0].rounds_remaining_max = f->reserve;
    weapon_state.primary_trigger = f->trigger_held;
    weapon_state.throw_grenade = f->throw_held;
    weapon_state.no_grenades = f->grenades_total == 0 && !f->throw_pending;
    weapon_state.zoom_level = f->zoom_level;
    weapon_state.autoaim_level = f->autoaim_level;
    weapon_state.target_distance = f->target_distance;
    weapon_state.target_height = f->target_height;
    unit_state.shield = f->shield;
    unit_state.body = f->health;
    unit_state.dead = f->dead;
    unit_state.shield_depleted = f->shield <= 0.0f;
    unit_state.light_on = f->light_on;
    unit_state.light_battery = f->light_battery;   /* #276 hud_unit.c:898 auxilary_values[0]: the battery (AUTO FLASHLIGHT has none: level.c sends 1) */
    unit_state.hide_health = (f->hide & HUD_PIECE_HEALTH) != 0;
    unit_state.hide_shield = (f->hide & HUD_PIECE_SHIELD) != 0;
    unit_state.hide_motion = (f->hide & HUD_PIECE_MOTION) != 0;
    unit_state.blink_health = (f->blink & HUD_PIECE_HEALTH) != 0;
    unit_state.blink_shield = (f->blink & HUD_PIECE_SHIELD) != 0;
    unit_state.blink_motion = (f->blink & HUD_PIECE_MOTION) != 0;

    uint32_t wphi = f->veh_weapon > 0 && f->veh_weapon - 1 - WPN_TYPES >= 0 && f->veh_weapon - 1 - WPN_TYPES < WPN_MAX_VEHICLE_WEAPONS ? wphi_veh[f->veh_weapon - 1 - WPN_TYPES] :
                    f->weapon_kind >= 0 && f->weapon_kind < WPN_TYPES ? wphi_for[f->weapon_kind] : wphi_empty;   /* a gunner seat's HUD is the vehicle weapon's (hud_weapon.c :1913-2090) */
    if (wphi == HUD_NONE && f->veh_weapon > 0) wphi = wphi_empty;
    if (wphi != HUD_NONE) hud_weapon_update(&state, &sink, wphi, &weapon_state, now);
    hud_unit_update(&state, &unit_state, now);
    play_hud_sounds(f);   /* after the update: the flags read the held last_shield (hud.c:1510 vs hud_unit.c:790 order does not change it) */

    /* motion sensor inputs: moving or shooting units, from the actors' positions once a tick (should_draw_object :1011) */
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    const hud_globals_t *hg = gb && size >= sizeof(hud_globals_t) ? (const hud_globals_t *)gb : NULL;
    hud_sensor_in_t in;
    dce_memset(&in, 0, sizeof(in));
    if (hg && f->motion_sensor) {
        in.range = hg->motion_sensor_range; in.scale = hg->motion_sensor_scale; in.velocity_sensitivity = hg->motion_sensor_velocity_sensitivity;
        int count = f->unit_count > HUD_SENSOR_UNITS ? HUD_SENSOR_UNITS : f->unit_count;
        for (int i = 0; i < count; i++) {
            hud_sensor_unit_t *u = &sensor_units[i];
            u->valid = (f->unit_flags[i] & HUD_UNIT_VALID) != 0;
            dce_memcpy(u->pos, f->unit_pos[i], sizeof(u->pos));
            u->enemy = (f->unit_flags[i] & HUD_UNIT_ENEMY) != 0;
            u->self = (f->unit_flags[i] & HUD_UNIT_SELF) != 0;
            u->size = (f->unit_flags[i] >> HUD_UNIT_SIZE_SHIFT) & 3;
            if (sensor_prev_tick != now) {   /* velocity per tick against the previous tick's position */
                float dx = u->pos[0] - sensor_prev[i][0], dy = u->pos[1] - sensor_prev[i][1], dz = u->pos[2] - sensor_prev[i][2];
                const float gap = sensor_prev_tick >= 0 && now > sensor_prev_tick ? (float)(now - sensor_prev_tick) : 1.0f;   /* OpenCE reads the velocity per tick: a slow frame spans several */
                u->moving = sensor_prev_tick >= 0 && (shz_mag_sqr3f(dx, dy, dz)) / (gap * gap) >= in.velocity_sensitivity;
                dce_memcpy(sensor_prev[i], u->pos, sizeof(u->pos));
            }
            if (f->unit_flags[i] & HUD_UNIT_FIRING) u->moving = 1;
        }
        sensor_prev_tick = now;
        in.units = sensor_units; in.unit_count = count;
        dce_memcpy(in.eye, f->eye, sizeof(in.eye)); in.yaw = f->yaw;
        hud_sensor_tick(&sensor, now, &in);
    }

    prof_lap(HUD_PROF_UPDATE);
    if (!f->visible || (f->hide & HUD_PIECE_ALL)) { if (!messages_early) draw_messages(now); return; }   /* hud.c:1502, messaging runs either way (:1457) */
    if ((f->weapon_kind == WPN_SNIPER || f->weapon_kind == WPN_PISTOL) && f->zoom_level >= 0) {   /* the scope picture, under the crosshairs */
        const float half = 320.0f + hud_off / hud_scale_x;
        draw_scope(f->weapon_kind == WPN_SNIPER ? HUD_SCOPE_SNIPER : HUD_SCOPE_PISTOL, 320.0f - half / squeeze, 320.0f + half / squeeze, f->weapon_kind == WPN_SNIPER);
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && WPN_H2_ON
    else
        h2_scope_zoomed(f);   /* a Halo 2 gun's scope */
#endif
    if (wphi != HUD_NONE) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        /* a Halo 2 gun with its own HUD on this arena draws it; the rest is the Halo CE one */
        hud_weapon_mp(f, wphi, now, h2guns_draw(f));
#else
        if (!(f->hide & HUD_PIECE_CROSSHAIR) && !f->seat_no_crosshair)
            hud_crosshairs_draw(&state, &sink, wphi, &weapon_state, now);
        hud_weapon_render(&state, &sink, wphi, &weapon_state, now, digits_tag);
#endif
        if (!f->grenade_hidden) hud_grenade_render(&state, &sink, f->grenade_type == 1 && grhi_plasma_tag != HUD_NONE ? grhi_plasma_tag : grhi_tag, f->grenades, now, digits_tag);
    }
    prof_lap(HUD_PROF_WEAPON);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (h2hud.on)
        h2hud_draw(f);   /* the Halo 2 shield and tracker in place of the Halo CE unit HUD */
    else
#endif
    hud_unit_render(&state, &sink, unhi_tag, &unit_state, now, f->motion_sensor);
    prof_lap(HUD_PROF_UNIT);
    if (hg && f->motion_sensor && !(f->hide & HUD_PIECE_MOTION)) {
        const hud_unhi_t *u = (const hud_unhi_t *)tag_blob(NULL, unhi_tag, &size);
        int cx, cy;
        hud_calculate_point(HUD_ANCHOR_BOTTOM_LEFT, u->blip.x, u->blip.y, &cx, &cy);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (h2hud.on) { cx = h2hud.cx; cy = h2hud.cy; }   /* the Halo 2 tracker's centre (its radius, 41.5 px, is the Halo CE panel's 42) */
        if (!h2hud.on || h2hud.tracker_drawn)
#endif
        {
            int blip_cx = cx;
#if WPN_PC_KINDS == 2 && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            if (!h2hud.on)
                blip_cx = cx + (int)(hud_size + 0.5f);
#endif
            hud_sensor_draw(&sensor, &in, &sink, blip_tag, blip_cx, cy, now);
        }
#if WPN_PC_KINDS == 2 && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (!h2hud.on)
            pc_motion_sweeper_draw(cx, cy, now);
#endif
    }
    prof_lap(HUD_PROF_SENSOR);
    if (f->nav_count > 0) {   /* hud.c:1512: after the unit interface, before the damage indicators */
        hud_nav_view_t view;
        dce_memcpy(view.eye, f->eye, sizeof(view.eye)); dce_memcpy(view.right, f->right, sizeof(view.right));
        dce_memcpy(view.forward, f->forward, sizeof(view.forward)); dce_memcpy(view.up, f->up, sizeof(view.up));
        view.focal = f->focal;
        hud_nav_render(&sink, hudg_tag, digits_tag, &view, f->nav, f->nav_count > HUD_MAX_NAV ? HUD_MAX_NAV : f->nav_count);
    }
    prof_lap(HUD_PROF_NAV);
    hud_damage_render(&state, &sink, hudg_tag, now);
    if (!messages_early) draw_messages(now);
}

/* ---- MSGDIAG (real-hardware report, 2026-10-23: tutorial / checkpoint / objective text never showed on a console) ---- */
void hud_game_diag(unsigned vtx_used, unsigned vtx_total, unsigned verts_left, int now) {
    static int next_check;
    unsigned calls, chars;
    hud_text_counts(&calls, &chars);
    (void)calls;
    diag.frame_chars = chars - diag.last_text_chars;
    diag.last_text_chars = chars;
    diag.vtx_kb = vtx_used / 1024; diag.vtx_total_kb = vtx_total / 1024; diag.verts_left = verts_left;
    if (now < next_check && now > next_check - 600) return;
    next_check = now + 60;   /* two seconds: the TA vertex buffer takes the lists in submission order and the HUD text is the last of the translucent list, so a full buffer drops it first */
    if (vtx_total && vtx_used * 100u >= vtx_total * 94u)
        printf("HUD: TA vertex buffer %u of %u KB used last frame (TR budget left %u): the end of the translucent list, where the HUD text is drawn, may be dropped\n", diag.vtx_kb, diag.vtx_total_kb, verts_left);
}

/* LANG DEV BEGIN: DEBUG INFO's HUD row, English only */
void hud_game_diag_row(char *out, int cap) {
    snprintf(out, (size_t)cap, "MSG help q %u shown %u  item q %u shown %u  dropped %u  tags miss %02x  atlas %s  glyphs %u  VTX %u/%u KB  last '%.20s'", diag.help_set, diag.help_shown,
             diag.item_set, diag.item_shown, diag.dropped, (unsigned)diag.tags_missing, hud_text_ready() ? "ok" : "NO", diag.frame_chars, diag.vtx_kb, diag.vtx_total_kb,
             diag.last_item[0] ? diag.last_item : diag.last_shown);
}
/* LANG DEV END */

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "level_mp.h"   /* MP block's own header after discio_route.h: no file reads in it (tests/test_discio.py rule) */
/* MULTIPLAYER (F15 S5b, MP ELF only; last in the file so the campaign's text is the same): the bots' radar reads what the player's motion tracker reads
 * (should_draw_object, interface/motion_sensor.c:1011; the hud globals tag, interface/hud_definitions.h:111). */
int hud_game_motion_sensor(float *range, float *velocity_sensitivity) {
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    const hud_globals_t *hg = gb && size >= sizeof(hud_globals_t) ? (const hud_globals_t *)gb : NULL;
    if (!hg) return 0;
    *range = hg->motion_sensor_range;
    *velocity_sensitivity = hg->motion_sensor_velocity_sensitivity;
    return 1;
}

/* F15.mode9 goal waypoints: the hudg waypoint arrow of this exact name (interface/hud_nav_points.c:225-251 find_nav_point), its index for a hud_nav_point_t; -1 none. */
int hud_game_nav_arrow(const char *name) {
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    if (!gb || size < sizeof(hud_globals_t)) return -1;
    const hud_waypoint_t *w = &((const hud_globals_t *)gb)->waypoint;
    for (int i = 0; i < w->arrows.count; i++) {
        const hud_waypoint_arrow_t *a = hud_block_at(gb, &w->arrows, sizeof(hud_waypoint_arrow_t), i);
        if (a && !strncmp(a->name, name, sizeof(a->name))) return i;
    }
    return -1;
}

/* F15.names: hud_get_text_color (interface/hud_messaging.c:1226), whole (hud.c:1114 hud_player_name_color: an ally's name over the head); 0 no globals. */
uint32_t hud_game_text_argb(void) {
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    if (!gb || size < sizeof(hud_globals_t)) return 0;
    float c[4] = { 1.0f, ((const hud_globals_t *)gb)->messaging.text_color[1], ((const hud_globals_t *)gb)->messaging.text_color[2], ((const hud_globals_t *)gb)->messaging.text_color[3] };
    return argb_of(c);
}

/* S6 HUD: hud_print_message (interface/hud_messaging.c:1241): a line of the item log (find_free_hud_message: a free line, else the oldest), stamped now. Quiet:
 * the draw prints its one "MSG item shown" row. */
void hud_game_print(const char *text) {
    if (!text || !text[0] || hud_game_ready() < 0) return;
    const int now = (int)(timer_ms_gettime64() * 30 / 1000);   /* draw_messages' clock */
    int slot = 0, oldest = now + 1;
    for (int i = 0; i < MAX_LOG; i++) {
        if (!log_lines[i].valid) { slot = i; break; }
        if (log_lines[i].start < oldest) { oldest = log_lines[i].start; slot = i; }
    }
    snprintf(log_lines[slot].text, sizeof(log_lines[slot].text), "%s", text);
    log_lines[slot].start = now;
    log_lines[slot].valid = 1;
    log_lines[slot].announced = 0;
    diag.item_set++;
}

/* S6 HUD: hud_enable_custom_state_message + hud_set_state_text (interface/hud.c:597): the state line, NULL or "" none. */
void hud_game_mp_state(const char *text) {
    if (!text) text = "";
    if (strncmp(mp_state_text, text, sizeof(mp_state_text) - 1))   /* a copy only on a change */
        text_put(mp_state_text, 0, sizeof(mp_state_text), text);
}
#endif
