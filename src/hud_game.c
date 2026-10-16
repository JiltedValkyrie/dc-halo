/* PVR sink for the OpenCE HUD walker (hud_layout.c). Tags come from <map>/tags.pak, sprite rectangles and meter pip tables from
 * <map>/hud_sprites.pak (tools/assets/export_hud_sprites.py), textures from bitmaps.pak through level_hud_texture. docs/HUD.md */
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assets.h"
#include "hud.h"
#include "map.h"
#include "hud_game.h"
#include "hud_layout.h"
#include "hud_sound.h"
#include "hud_sensor.h"
#include "controls.h"
#include "level.h"
#include "sfx.h"
#include "weapon.h"

#define MAX_BLOBS 32
#define HUD_Z 1100.0f
#define MAX_LOG 4
#define MESSAGE_SCALE 0.7f

typedef struct { uint32_t index; uint8_t *data; uint32_t size; } blob_t;
typedef hud_spr_sheet_t sheet_t;
typedef hud_spr_meter_t meter_t;
typedef hud_pip_t pip_t;   /* a meter threshold's band, 0..1 of the sprite */
typedef struct { int icon; char text[40]; } dc_run_t;   /* icon < 0: text, may hold '\n' */

static blob_t blobs[MAX_BLOBS];
static int blob_count;
static uint8_t *sprite_file;
static hud_sprites_t spr;   /* hud_sprites.pak, parsed in place */
static int ready, tried;
static float squeeze = 1.0f;
static float next_z;

static uint32_t wphi_for[WPN_TYPES];                     /* each weapon's hud interface (weapons.bin) */
static uint32_t wphi_empty = HUD_NONE;                   /* ui\hud\empty: hudg defaults.default_weapon_hud, a unit with no weapon */
static const char *fail_reason;
static uint32_t unhi_tag = HUD_NONE, grhi_tag = HUD_NONE, digits_tag = HUD_NONE, hudg_tag = HUD_NONE;
static uint32_t hmt_level_tag = HUD_NONE, hmt_default_tag = HUD_NONE, items_tag = HUD_NONE, alt_text_tag = HUD_NONE, blip_tag = HUD_NONE;
static hud_state_t state;
static hud_weapon_state_t weapon_state;
static hud_unit_state_t unit_state;
static hud_sensor_t sensor;
static float sensor_prev[32][3];
static int sensor_prev_tick = -1;
static hud_sensor_unit_t sensor_units[32];
static int last_weapon = -2;
static hud_sound_t sounds;   /* play_hud_sounds: started flags, each loop's next re-trigger tick and channel */
static char help_name[40];
static char objective_text[96];
static struct { char text[192]; int start, valid; } log_lines[MAX_LOG];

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
    while (index != HUD_NONE && blob_count < MAX_BLOBS) {
        if (tag_blob(NULL, index, NULL)) return;
        const asset_entry *e = asset_pak_find(pak, index);
        uint8_t *data = e ? asset_pak_load(pak, e) : NULL;
        if (!data) return;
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
        out |= (uint32_t)(ca + (cb - ca) * t) << shift;
    }
    return out;
}

/* One strip of four vertices under the polygon header already submitted (the TA keeps a header's state across strips: each strip
 * ends in its own EOL vertex). */
static void quad_verts(const float x[4], const float y[4], float u0, float v0, float u1, float v1, uint32_t argb_left, uint32_t argb_right) {
    pvr_vertex_t v;
    memset(&v, 0, sizeof(v));
    v.z = next_z;
    next_z += 0.01f;
    for (int k = 0; k < 4; k++) {   /* top left, top right, bottom left, bottom right */
        v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.x = (320.0f + (x[k] - 320.0f) * squeeze) * hud_scale;
        v.y = y[k] * hud_scale;
        v.u = (k & 1) ? u1 : u0;
        v.v = (k & 2) ? v1 : v0;
        v.argb = (k & 1) ? argb_right : argb_left;
        pvr_prim(&v, sizeof(v));
    }
}

static void quad(const pvr_poly_hdr_t *hdr, const float x[4], const float y[4], float u0, float v0, float u1, float v1,
                 uint32_t argb_left, uint32_t argb_right) {
    pvr_prim((void *)hdr, sizeof(*hdr));
    quad_verts(x, y, u0, v0, u1, v1, argb_left, argb_right);
}

/* OpenCE's meter blend (rasterizer_xbox_dynavobgeom.c:433-436): src * tint (1 - opacity, folded into the pip colour) + dst * src alpha,
 * so a lit pip dims what is behind it to `fade` and the background to 255 - empty alpha. Flat: the pip colour is the combiner's output. */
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
static void draw_pips(const meter_t *mt, int above, int up_to, const float x[4], const float y[4], const hud_draw_t *d) {
    uint32_t first, n = hud_pip_range(&spr.pips[mt->first], mt->count, above, up_to, &first);   /* ascending alphas: a binary search */
    if (!n) return;
    const pvr_poly_hdr_t *hdr = meter_header();
    pvr_prim((void *)hdr, sizeof(*hdr));   /* one header for the whole range: a pip is just its four vertices */
    for (uint32_t k = 0; k < n; k++) {
        const pip_t *p = &spr.pips[mt->first + first + k];
        float px[4], py[4], c[4] = { p->xl0, p->xr0, p->xl1, p->xr1 }, fy[4] = { p->y0, p->y0, p->y1, p->y1 };
        for (int i = 0; i < 4; i++) {   /* bilinear into the sprite's quad (top left, top right, bottom left, bottom right) */
            float tx = x[0] + (x[1] - x[0]) * c[i], bx = x[2] + (x[3] - x[2]) * c[i];
            float ty = y[0] + (y[1] - y[0]) * c[i], by = y[2] + (y[3] - y[2]) * c[i];
            px[i] = tx + (bx - tx) * fy[i];
            py[i] = ty + (by - ty) * fy[i];
        }
        uint32_t argb = hud_meter_pip_argb(d, p->alpha, p->coverage);
        quad_verts(px, py, 0, 0, 0, 0, argb, argb);
    }
}

/* hud_draw_bitmap_internal :1548 on the PVR. Colour alpha 0 in a tag means "unused" (docs/HUD.md). */
static void sink_draw(void *user, const hud_draw_t *d) {
    (void)user;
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
    /* a meter is flat pips: only its bitmap's pixel size is needed, not an uploaded texture (a failed upload must not drop the meter) */
    const pvr_poly_hdr_t *hdr = NULL;
    if (d->meter) {
        if (!level_hud_size(d->bitmap, data_index, &w, &h)) return;
    } else {
        hdr = level_hud_texture(d->bitmap, data_index, &w, &h);
        if (!hdr) return;
    }
    float x[4], y[4];
    hud_quad(d, (u1 - u0) * (float)w, (v1 - v0) * (float)h, x, y);
    if (!d->meter) {
        uint32_t c = hud_color_alpha(d->argb);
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
    for (int i = 0; i < count; i++) draw_pips(mt, bands[i].above, bands[i].up_to, x, y, d);
}

static const hud_sink_t sink = { NULL, tag_blob, frame_count, sink_draw };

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
    digits_tag = find_tag("#duh", "ui\\hud\\counter");
    hudg_tag = find_tag("gduh", "ui\\hud\\default");
    for (unsigned k = 0; k < WPN_TYPES; k++) {
        uint32_t tag = weapon_def(k)->hud_interface;
        wphi_for[k] = tag == WPN_NONE ? HUD_NONE : tag;
    }
    if (map_data()->loaded && map_data()->hud_messages != 0xFFFFFFFFu) hmt_level_tag = map_data()->hud_messages;
    else {   /* levels\<map>\hud messages */
        char name[64];
        snprintf(name, sizeof(name), "levels\\%s\\hud messages", map_info(map_current())->id);
        hmt_level_tag = find_tag(" tmh", name);
    }
    blip_tag = find_tag("mtib", "ui\\hud\\bitmaps\\hud_sensor_blip");
    load_tag(&pak, unhi_tag, 0);
    load_tag(&pak, grhi_tag, 0);
    load_tag(&pak, digits_tag, 0);
    load_tag(&pak, hudg_tag, 0);
    load_tag(&pak, hmt_level_tag, 0);
    for (unsigned k = 0; k < WPN_TYPES; k++) load_tag(&pak, wphi_for[k], 1);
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
    if (!tag_blob(NULL, unhi_tag, NULL)) { hud_game_release(); tried = 1; fail_reason = "unit hud tag not found"; return -1; }
    if (load_sprites() < 0) { hud_game_release(); tried = 1; fail_reason = "hud_sprites.pak"; return -1; }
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
    memset(&spr, 0, sizeof(spr));
    ready = tried = 0;
    last_weapon = -2;
}

void hud_game_reset(void) {
    if (ready) { hud_state_init(&state); hud_sensor_reset(&sensor); }
    last_weapon = -2;
    hud_game_silence();
    hud_sound_reset(&sounds);
    sensor_prev_tick = -1;
    help_name[0] = objective_text[0] = 0;
    memset(log_lines, 0, sizeof(log_lines));
}

/* ---- messages (hud_messaging.c:1361) ---- */
static void to_ascii(const uint16_t *s, int n, char *out, int cap) {
    int k = 0;
    for (int i = 0; i < n && k < cap - 1; i++) {
        unsigned c = s[i];
        if (c == '|' && i + 1 < n && s[i + 1] == 'n') { out[k++] = '\n'; i++; }
        else out[k++] = c == 0xbb ? '>' : (c >= 32 && c < 127) ? (char)c : '?';
    }
    out[k] = 0;
}

/* The pad is not the Xbox's: an icon the message names becomes this port's control (docs/HUD.md): a stick or D-pad, the
 * face buttons by their letters, a chord for the grenade. */
static void put_icon(dc_run_t *r, int icon) { r->icon = icon; r->text[0] = 0; }
static void put_text(dc_run_t *r, const char *text) { r->icon = -1; snprintf(r->text, sizeof(r->text), "%s", text); }

static const controls_map_t *controls_map;   /* what the player's buttons do now: set every frame from the current scheme */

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

/* "UP/DOWN" style text for several actions: what the player presses for them, short. The pairs that share a device read as one control
 * (a stick, the mouse, "D-PAD UP/DOWN"); letters of a keyboard read as "W A S D". */
static void describe(const int *actions, int n, char *out, size_t size) {
    unsigned id[4];
    int all_stick = 1, all_second = 1, all_mouse = 1, all_letters = 1;
    char name[4][24];
    out[0] = 0;
    for (int i = 0; i < n; i++) {
        const controls_binding_t *b = primary(actions[i]);
        id[i] = b ? b->input : 0;
        if (!id[i]) { snprintf(out, size, "NOT SET"); return; }
        all_stick &= is_stick(id[i], 0);
        all_second &= is_stick(id[i], 1);
        all_mouse &= id[i] >= IN_MOUSE + MOUSE_MOVE_LEFT && id[i] <= IN_MOUSE + MOUSE_MOVE_DOWN;
        all_letters &= id[i] >= IN_KEY + 0x04 && id[i] <= IN_KEY + 0x27;
        controls_input_name(id[i], name[i], sizeof(name[i]));
    }
    if (all_stick) { snprintf(out, size, "STICK"); return; }
    if (all_second) { snprintf(out, size, "2ND STICK"); return; }
    if (all_mouse) { snprintf(out, size, "MOUSE"); return; }
    if (all_letters) {
        size_t used = 0;
        for (int i = 0; i < n; i++) used += (size_t)snprintf(out + used, size - used, "%s%s", i ? " " : "", name[i]);
        return;
    }
    if (n == 2) {   /* "D-PAD UP" + "D-PAD DOWN" -> "D-PAD UP/DOWN" */
        const char *x = name[0], *y = name[1];
        size_t common = 0;
        for (size_t i = 0; x[i] && x[i] == y[i]; i++) if (x[i] == ' ') common = i + 1;
        if (common && strlen(x + common) <= 6 && strlen(y + common) <= 6) { snprintf(out, size, "%.*s%s/%s", (int)common, x, x + common, y + common); return; }
    }
    size_t used = 0;
    for (int i = 0; i < n; i++) used += (size_t)snprintf(out + used, size - used, "%s%s", i ? " / " : "", name[i]);
}

/* One action: a pad button's own icon where it has one, a chord as its two icons, anything else as text. */
static int expand_action(int action, dc_run_t *out) {
    const controls_binding_t *b = primary(action);
    if (!b) { put_text(&out[0], "NOT SET"); return 1; }
    int icon = controls_input_icon(b->input), mod = b->modifier ? controls_input_icon(b->modifier) : -1;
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

/* A help message names an Xbox control by icon number (hud_messaging.c:203). What it stands for here is what the current scheme binds to
 * the action the sentence is about: the icon's own sentence decides (the left stick can be "turn left and right" or "move forward and
 * backward"), so the message name is part of the lookup. */
static int expand_icon(int data, const char *message, dc_run_t *out) {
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
    case 20: return expand_action(ACT_FIRE, out);
    case 22: case 28: return expand_action(ACT_JUMP, out);
    case 23: return expand_action(ACT_MELEE, out);
    case 24: return expand_action(ACT_SWITCH_WEAPON, out);
    case 25: return expand_action(ACT_SWITCH_GRENADE, out);
    case 26: return expand_action(ACT_CROUCH, out);
    case 27: return expand_action(!strcmp(message, "moving_crouch_1") ? ACT_CROUCH : ACT_ZOOM, out);
    case 29: put_icon(&out[0], 1); return 1;
    case 30: return expand_actions(move4, 4, out);
    case 31: return expand_actions(!strcmp(message, "tutorial_looking_2") ? pitch2 : look4, !strcmp(message, "tutorial_looking_2") ? 2 : 4, out);
    default: put_text(&out[0], "?"); return 1;
    }
}

static uint32_t argb_of(float c[4]) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) { float f = c[i] < 0 ? 0 : c[i] > 1 ? 1 : c[i]; v = (v << 8) | (uint32_t)(f * 255.0f + 0.5f); }
    return v;
}

static float text_line_height(void) { return hud_text_height(MESSAGE_SCALE); }

/* Draws one run list at (x, y) (top of the first line). Returns the y below the last line. */
static float draw_runs(const dc_run_t *runs, int count, float x0, float y, uint32_t argb, const hud_globals_t *g) {
    float x = x0, line = text_line_height();
    for (int i = 0; i < count; i++) {
        if (runs[i].icon < 0) {
            const char *s = runs[i].text, *seg = s;
            for (;; s++) {
                if (*s == '\n' || !*s) {
                    char buf[48];
                    size_t len = (size_t)(s - seg);
                    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
                    memcpy(buf, seg, len); buf[len] = 0;
                    if (len) { hud_text(x, y, buf, MESSAGE_SCALE, 60, argb); x += hud_text_width(buf, MESSAGE_SCALE); }
                    if (!*s) break;
                    x = x0; y += line; seg = s + 1;   /* "|n": a new line */
                }
            }
        } else {
            if (runs[i].icon >= g->messaging.button_icons.count) continue;
            const hud_icon_t *icon = hud_block_at((const uint8_t *)g, &g->messaging.button_icons, sizeof(hud_icon_t), runs[i].icon);
            if (!icon) continue;
            /* render_state_bitmap :522, bottom-left anchored at the line's bottom */
            int sp = sprite_index(g->messaging.icons.index, icon->sequence, 0);
            unsigned bw = 0, bh = 0;
            float wpx = 0;
            if (sp >= 0 && level_hud_size(g->messaging.icons.index, spr.sprites[sp].bitmap, &bw, &bh))
                wpx = (spr.sprites[sp].right - spr.sprites[sp].left) * (float)bw;
            hud_draw_t dr;
            memset(&dr, 0, sizeof(dr));
            dr.bitmap = g->messaging.icons.index; dr.sequence = icon->sequence; dr.frame = 0; dr.corner = HUD_ANCHOR_BOTTOM_LEFT;
            dr.has_point = 1; dr.px = (int)(icon->x + x); dr.py = (int)(y + line - icon->y); dr.scale = 1.0f;
            dr.argb = (icon->flags & 2) ? icon->color : argb;   /* _hud_icon_use_color_bit */
            sink_draw(NULL, &dr);
            x = (icon->flags & 4) ? (float)(icon->width_offset + (int)dr.px) : (wpx + (float)icon->width_offset) + (float)dr.px;
        }
    }
    return y + line;
}

static void draw_messages(int now) {
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    if (!gb || size < sizeof(hud_globals_t)) return;
    const hud_globals_t *g = (const hud_globals_t *)gb;
    int ox, oy;
    hud_calculate_point(g->messaging.absolute.corner, g->messaging.placement.x, g->messaging.placement.y, &ox, &oy);
    float y = (float)oy, line = text_line_height();
    int help_shown = 0;
    if (help_name[0]) {   /* help text: the level's hmt, drawn in the messaging colour (hud_messaging_update :1443) */
        const uint8_t *hmt = tag_blob(NULL, hmt_level_tag, &size);
        hud_run_t raw[12];
        int n = hmt ? hud_message_find(hmt, size, help_name, raw, 12) : 0;
        if (!n && hmt_default_tag != HUD_NONE) {
            hmt = tag_blob(NULL, hmt_default_tag, &size);
            n = hmt ? hud_message_find(hmt, size, help_name, raw, 12) : 0;
        }
        if (n) {
            dc_run_t runs[24];
            int count = 0;
            for (int i = 0; i < n && count < 20; i++) {
                if (raw[i].icon < 0) { to_ascii(raw[i].text, raw[i].length, runs[count].text, sizeof(runs[count].text)); runs[count++].icon = -1; }
                else if (count < 18) count += expand_icon(raw[i].icon, help_name, &runs[count]);
            }
            y = draw_runs(runs, count, (float)ox, y, hud_color_alpha(g->messaging.color.color), g);
            help_shown = 1;
        }
    }
    if (!help_shown && objective_text[0]) {
        dc_run_t run;
        run.icon = -1;
        strncpy(run.text, objective_text, sizeof(run.text) - 1);
        run.text[sizeof(run.text) - 1] = 0;
        y = draw_runs(&run, 1, (float)ox, y, 0xffc8e8ff, g);
        help_shown = 1;
    }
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
            f = f < 0 ? 0 : f > 1 ? 1 : f;
            alpha *= powf(f, 1.9f);
        }
        if (elapsed >= up + fade_ticks) { log_lines[i].valid = 0; continue; }
        float c[4] = { alpha, g->messaging.text_color[1], g->messaging.text_color[2], g->messaging.text_color[3] };
        hud_text((float)ox, line_top, log_lines[i].text, MESSAGE_SCALE, 60, argb_of(c));
        line_top += g->messaging.spacing * line;
    }
}

void hud_game_help(const char *name) {
    if (!name) { help_name[0] = 0; return; }
    strncpy(help_name, name, sizeof(help_name) - 1);
    help_name[sizeof(help_name) - 1] = 0;
}

void hud_game_clear(void) {
    help_name[0] = 0;
    memset(log_lines, 0, sizeof(log_lines));
}

void hud_game_objective(const char *text) {
    if (!text) { objective_text[0] = 0; return; }
    strncpy(objective_text, text, sizeof(objective_text) - 1);
    objective_text[sizeof(objective_text) - 1] = 0;
}

void hud_game_item(int string_index, int quantity, int ticks) {
    if (hud_game_ready() < 0) return;
    uint32_t size;
    const uint8_t *items = tag_blob(NULL, items_tag, &size);
    const uint16_t *text;
    int length;
    if (!items || !hud_string_get(items, size, string_index, &text, &length)) return;
    char raw[96], out[192];
    to_ascii(text, length, raw, sizeof(raw));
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
}

void hud_game_hit(int ticks, const float source[3], const float eye[3], const float right[3], const float forward[3], const float up[3]) {
    if (!ready) return;
    hud_damage_hit(&state, ticks, eye, right, forward, up, source);
}

/* ---- sounds (hud_unit.c:399 hud_play_unit_sounds, hud_sounds.c:55 hud_play_sound; the portable part is hud_sound.c) ----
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
    hud_sound_update(&sounds, &sound_io, hud_sound_flags(&in), f->ticks);
}

void hud_game_silence(void) { hud_sound_stop_loops(&sounds, &sound_io); }

void hud_game_frame(const hud_frame_t *f) {
    controls_map = f->controls;
    if (hud_game_ready() < 0) {   /* never hide a failure: say what could not be read */
        char text[96];
        snprintf(text, sizeof(text), "HUD: cannot read %s", fail_reason ? fail_reason : "assets");
        hud_small_text(20, 20, text, 0xffff5050);
        return;
    }
    next_z = HUD_Z;
    int now = f->ticks;
    if (f->weapon_kind != last_weapon) {   /* hud_update_weapon: a new weapon starts with no flashing state */
        for (int i = 0; i < HUD_CROSSHAIR_STATES; i++) state.crosshair[i] = -1;
        state.crosshair[XH_AIM] = state.crosshair[XH_ZOOM] = 0;
        for (int i = 0; i < HUD_FLASH_REFERENCES; i++) state.weapon_flash[i] = -1;
        last_weapon = f->weapon_kind;
    }
    memset(&weapon_state, 0, sizeof(weapon_state));
    weapon_state.has_weapon = f->weapon_kind >= 0;
    weapon_state.magazine_count = 1;
    weapon_state.mag[0].reloading = f->reloading;
    weapon_state.mag[0].can_fire = f->can_fire;
    weapon_state.mag[0].rounds_loaded = f->mag;
    weapon_state.mag[0].rounds_loaded_max = f->mag_capacity;
    weapon_state.mag[0].rounds_remaining = f->reserve;
    weapon_state.mag[0].rounds_remaining_max = f->reserve;
    weapon_state.primary_trigger = f->trigger_held;
    weapon_state.throw_grenade = f->throw_held;
    weapon_state.no_grenades = f->grenades == 0 && !f->throw_pending;
    weapon_state.zoom_level = f->zoom_level;
    weapon_state.autoaim_level = f->autoaim_level;
    weapon_state.target_distance = f->target_distance;
    weapon_state.target_height = f->target_height;
    unit_state.shield = f->shield;
    unit_state.body = f->health;
    unit_state.dead = f->dead;
    unit_state.shield_depleted = f->shield <= 0.0f;
    unit_state.light_on = f->light_on;   /* the flashlight has no battery here (docs/CAMPAIGN_RUNTIME.md): its meter stays full */
    unit_state.light_battery = 1.0f;
    unit_state.hide_health = (f->hide & HUD_PIECE_HEALTH) != 0;
    unit_state.hide_shield = (f->hide & HUD_PIECE_SHIELD) != 0;
    unit_state.hide_motion = (f->hide & HUD_PIECE_MOTION) != 0;
    unit_state.blink_health = (f->blink & HUD_PIECE_HEALTH) != 0;
    unit_state.blink_shield = (f->blink & HUD_PIECE_SHIELD) != 0;
    unit_state.blink_motion = (f->blink & HUD_PIECE_MOTION) != 0;

    uint32_t wphi = f->weapon_kind >= 0 && f->weapon_kind < WPN_TYPES ? wphi_for[f->weapon_kind] : wphi_empty;
    if (wphi != HUD_NONE) hud_weapon_update(&state, &sink, wphi, &weapon_state, now);
    hud_unit_update(&state, &unit_state, now);
    play_hud_sounds(f);   /* after the update: the flags read the held last_shield (hud.c:1441 vs hud_unit.c:776 order does not change it) */

    /* motion sensor inputs: moving or shooting units, from the actors' positions once a tick (should_draw_object :1011) */
    uint32_t size;
    const uint8_t *gb = hudg_tag == HUD_NONE ? NULL : tag_blob(NULL, hudg_tag, &size);
    const hud_globals_t *hg = gb && size >= sizeof(hud_globals_t) ? (const hud_globals_t *)gb : NULL;
    hud_sensor_in_t in;
    memset(&in, 0, sizeof(in));
    if (hg && f->motion_sensor) {
        in.range = hg->motion_sensor_range; in.scale = hg->motion_sensor_scale; in.velocity_sensitivity = hg->motion_sensor_velocity_sensitivity;
        int count = f->unit_count > 32 ? 32 : f->unit_count;
        for (int i = 0; i < count; i++) {
            hud_sensor_unit_t *u = &sensor_units[i];
            u->valid = (f->unit_flags[i] & HUD_UNIT_VALID) != 0;
            memcpy(u->pos, f->unit_pos[i], sizeof(u->pos));
            u->enemy = (f->unit_flags[i] & HUD_UNIT_ENEMY) != 0;
            u->size = 0;
            if (sensor_prev_tick != now) {   /* velocity per tick against the previous tick's position */
                float dx = u->pos[0] - sensor_prev[i][0], dy = u->pos[1] - sensor_prev[i][1], dz = u->pos[2] - sensor_prev[i][2];
                u->moving = sensor_prev_tick >= 0 && dx * dx + dy * dy + dz * dz >= in.velocity_sensitivity;
                memcpy(sensor_prev[i], u->pos, sizeof(u->pos));
            }
            if (f->unit_flags[i] & HUD_UNIT_FIRING) u->moving = 1;
        }
        sensor_prev_tick = now;
        in.units = sensor_units; in.unit_count = count;
        memcpy(in.eye, f->eye, sizeof(in.eye)); in.yaw = f->yaw;
        hud_sensor_tick(&sensor, now, &in);
    }

    if (!f->visible || (f->hide & HUD_PIECE_ALL)) { draw_messages(now); return; }   /* hud.c:1433, messaging runs either way (:1457) */
    if (wphi != HUD_NONE) {
        if (!(f->hide & HUD_PIECE_CROSSHAIR)) hud_crosshairs_draw(&state, &sink, wphi, &weapon_state, now);
        hud_weapon_render(&state, &sink, wphi, &weapon_state, now, digits_tag);
        if (f->weapon_kind >= 0 || f->grenades > 0) hud_grenade_render(&state, &sink, grhi_tag, f->grenades, now, digits_tag);
    }
    hud_unit_render(&state, &sink, unhi_tag, &unit_state, now, f->motion_sensor);
    if (hg && f->motion_sensor && !(f->hide & HUD_PIECE_MOTION)) {
        const hud_unhi_t *u = (const hud_unhi_t *)tag_blob(NULL, unhi_tag, &size);
        int cx, cy;
        hud_calculate_point(HUD_ANCHOR_BOTTOM_LEFT, u->blip.x, u->blip.y, &cx, &cy);
        hud_sensor_draw(&sensor, &in, &sink, blip_tag, cx, cy, now);
    }
    hud_damage_render(&state, &sink, hudg_tag, now);
    draw_messages(now);
}
