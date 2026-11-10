/* OpenCE HUD layout: portable (no KOS), tag-driven.
 *
 * Reads the Halo HUD tags (hudg, wphi, unhi, grhi, hud#) as exported into tags.pak (tools/assets/export_tags.py:
 * original Xbox struct bytes, tag_block {count, offset-from-blob-start, 0}, tag_reference {class, 0, 0, tag index}) and walks
 * them exactly as OpenCE does, handing every bitmap draw to a sink. hud.c is the PVR sink.
 *
 * Source of truth, <OpenCE checkout>/source/interface/ (see docs/archive/feature/HUD.md):
 *   hud_draw.c   hud_calculate_point :1004, get_flash_color :1124, hud_draw_static_element :1427, hud_draw_bitmap_internal :1548,
 *                hud_calculate_bitmap_bounds :1740, hud_draw_meter :1863, hud_draw_numbers :1985, hud_draw_weapon_overlays :1227
 *   hud_weapon.c hud_update_weapon_local_player :690, crosshairs_draw :960, render_weapon_hud :1356, render_grenade_hud :553
 *   hud_unit.c   hud_update_unit_local_player :508, hud_render_unit_interface :785
 */
#ifndef HALO_HUD_LAYOUT_H
#define HALO_HUD_LAYOUT_H

#include <stdint.h>

#define HUD_NONE 0xFFFFFFFFu
#define HUD_WIDTH 640
#define HUD_HEIGHT 480
#define HUD_TICKS 30   /* OpenCE TICKS_PER_SECOND */
#define HUD_CROSSHAIR_STATES 19
#define HUD_FLASH_REFERENCES 8
#define HUD_MAX_DEPTH 16

enum { HUD_ANCHOR_TOP_LEFT, HUD_ANCHOR_TOP_RIGHT, HUD_ANCHOR_BOTTOM_LEFT, HUD_ANCHOR_BOTTOM_RIGHT, HUD_ANCHOR_CENTER };

/* hud_draw_flags (hud_draw.h:22) */
enum { HUD_DRAW_FLASHING = 1, HUD_DRAW_DISABLED = 2, HUD_DRAW_IN_MULTIPLAYER = 4 };

/* weapon_crosshair_type (hud_weapon.c:102) */
enum {
    XH_AIM, XH_ZOOM, XH_CHARGE, XH_FLASH_AMMO, XH_FLASH_HEAT, XH_FLASH_TOTAL_AMMO, XH_FLASH_TOTAL_BATTERY, XH_RELOAD,
    XH_FIRED_NO_AMMO, XH_THREW_NO_GRENADE, XH_FLASH_AMMO_NONE_FOR_RELOAD, XH_FLASH_SECONDARY_AMMO,
    XH_FLASH_SECONDARY_TOTAL_AMMO, XH_SECONDARY_RELOAD, XH_FIRED_SECONDARY_NO_AMMO, XH_FLASH_SECONDARY_AMMO_NONE_FOR_RELOAD,
    XH_PRIMARY_TRIGGER_READY, XH_SECONDARY_TRIGGER_READY, XH_FLASH_FIRED_BATTERY_DEPLETED
};

/* hud_crosshair_flags */
enum {
    XHF_FLASHES = 1 << 0, XHF_NOT_A_SPRITE = 1 << 1, XHF_NOT_ON_DEFAULT_ZOOM = 1 << 2, XHF_SHOW_SNIPER_DATA = 1 << 3,
    XHF_HIDE_OUTSIDE_AREA = 1 << 4, XHF_ONE_ZOOM_LEVEL = 1 << 5, XHF_ONLY_ON_DEFAULT_ZOOM = 1 << 6, XHF_RUNTIME_INVALID = 1 << 7
};

/* weapon_overlay_on_flags / grenade_overlay_on_flags */
enum { OVL_FLASHING = 1, OVL_EMPTY = 2, OVL_RELOAD = 4, OVL_DEFAULT = 8, OVL_ALWAYS = 16 };

/* number_flags (hud_draw.c) */
enum { NUM_SHOW_ALL_LEADING_ZEROS = 1, NUM_SHOW_ONLY_WHEN_ZOOMED = 2, NUM_SHOW_TRAILING_M = 4 };

/* meter_flags */
enum { METER_SWITCH_COLOR_ON_STATE_CHANGE = 1, METER_INTERPOLATES_MIN_MAX = 2, METER_INVERT_INTERPOLATION = 16 };

/* ---- tag structs: 32-bit little endian layout of the Xbox build (sizes asserted in hud_layout.c) ---- */
typedef struct { uint32_t group, name, name_length, index; } hud_ref_t;                    /* tag_reference */
typedef struct { int32_t count; uint32_t offset, definition; } hud_block_t;                /* tag_block */

typedef struct { int16_t corner, pad; int32_t unused[8]; } hud_absolute_t;                  /* 0x24 */
typedef struct { int16_t x, y; float sx, sy; int16_t mp_flags, pad; int32_t unused[5]; } hud_placement_t;   /* 0x24 */
typedef struct {
    uint32_t color, flash_color; float flash_period, flash_delay; int16_t number_of_flashes; uint16_t flash_flags;
    float flash_length; uint32_t disabled_color; int32_t custom;
} hud_color_t;                                                                              /* 0x20 */
typedef struct {
    hud_placement_t placement; hud_ref_t bitmap; hud_color_t colors; int16_t sequence, pad; hud_block_t multitexture; int32_t unused;
} hud_static_t;                                                                             /* 0x68 */
typedef struct {
    hud_placement_t placement; hud_ref_t bitmap; uint32_t min_color, max_color, flash_color, empty_color;
    uint8_t flags, minimum_value; int16_t sequence; uint8_t alpha_multiplier, alpha_bias; int16_t value_scale;
    float opacity, fade; uint32_t disabled_color; hud_block_t multitexture; int32_t unused;
} hud_meter_t;                                                                              /* 0x68 */
typedef struct { hud_placement_t placement; hud_color_t colors; int8_t digits; uint8_t flags; int8_t fractional_digits; uint8_t pad; int32_t unused[3]; } hud_number_t;   /* 0x54 */
typedef struct { hud_ref_t bitmap; int8_t character_width, screen_width, x_offset, y_offset, decimal_point_width, colon_width; int16_t pad; int32_t unused[19]; } hud_digits_t;   /* hud# 0x64 */

typedef struct { int16_t flags, pad, total_ammo, loaded_ammo, heat, age; int32_t unused[8]; } hud_flash_cutoffs_t;   /* 0x2c */
typedef struct { int16_t sequence, width_offset; int16_t x, y; uint32_t color; int8_t frame_rate; uint8_t flags; int16_t text_index; } hud_icon_t;   /* 0x10 */
typedef struct {
    hud_ref_t parent; hud_flash_cutoffs_t flash; hud_absolute_t absolute;
    hud_block_t statics, meters, numbers, crosshairs, overlays; uint32_t valid_crosshair_types;
    hud_block_t warning_sounds, screen_effects; int32_t unused1[33]; hud_icon_t messaging_icon; int32_t unused2[12];
} hud_wphi_t;                                                                               /* 0x17c */

typedef struct { int16_t state_type, runtime_flags, use_on_map, pad; int32_t unused[7]; } hud_element_header_t;   /* 0x24 */
typedef struct { hud_element_header_t h; hud_static_t e; int32_t unused[10]; } hud_wstatic_t;                    /* 0xb4 */
typedef struct { hud_element_header_t h; hud_meter_t e; int32_t unused[10]; } hud_wmeter_t;                       /* 0xb4 */
typedef struct { hud_element_header_t h; hud_number_t e; uint16_t weapon_flags; int16_t pad; int32_t unused[9]; } hud_wnumber_t;   /* 0xa0 */
typedef struct { hud_ref_t bitmap; hud_block_t items; } hud_bitmap_items_t;                  /* 0x1c */
typedef struct { hud_element_header_t h; hud_bitmap_items_t overlays; int32_t unused[10]; } hud_woverlays_t;     /* 0x68 */
typedef struct { hud_element_header_t h; hud_bitmap_items_t crosshairs; int32_t unused[10]; } hud_wcrosshairs_t; /* 0x68 */
typedef struct { hud_placement_t placement; hud_color_t colors; int16_t frame_rate, sequence; uint32_t flags; int32_t unused[8]; } hud_xh_item_t;   /* 0x6c */
typedef struct {
    hud_placement_t placement; hud_color_t colors; int16_t frame_rate, pad, sequence, type; int32_t flags; int32_t unused[14];
} hud_overlay_item_t;                                                                       /* 0x88 */

typedef struct { hud_static_t background; hud_number_t numbers; int16_t flash_cutoff, pad; } hud_grenade_panel_t;   /* 0xc0 */
typedef struct {
    hud_absolute_t absolute; hud_static_t background; hud_grenade_panel_t panel; hud_bitmap_items_t overlays;
    hud_block_t warning_sounds; int32_t unused0[17]; hud_ref_t messaging_icon; int32_t unused1[12];
} hud_grhi_t;                                                                               /* 0x1f8 */

typedef struct { uint32_t mid_color; float max_cutoff, min_cutoff; int32_t pad; } hud_health_extras_t;
typedef struct { float min_cutoff; uint32_t flags; int32_t pad[2]; } hud_aux_extras_t;
typedef struct { hud_static_t background; hud_meter_t meter; union { uint32_t shield[4]; hud_health_extras_t health; hud_aux_extras_t aux; } x; int32_t unused[4]; } hud_panel_t;   /* 0xf0 */
typedef struct { hud_static_t background, foreground; int32_t unused[8]; } hud_motion_panel_t;        /* 0xf0 */
typedef struct { hud_absolute_t absolute; hud_block_t overlays; int32_t unused[4]; } hud_aux_panel_t;  /* 0x40 */
typedef struct { int16_t type, pad; int32_t unused0[4]; hud_panel_t panel; int32_t unused1[16]; } hud_aux_meter_t;   /* 0x144 */
typedef struct {
    hud_absolute_t absolute; hud_static_t background; hud_panel_t shield, health; hud_motion_panel_t motion;
    hud_placement_t blip; hud_aux_panel_t aux_panel; hud_block_t warning_sounds, aux_meters; int32_t unused1[89]; int32_t unused2[12];
} hud_unhi_t;                                                                               /* 0x56c */

/* hud globals (hudg), only the parts the runtime reads */
typedef struct {
    hud_absolute_t absolute; hud_placement_t placement; hud_ref_t single_font, multi_font; float up_time, fade_time;
    float state_color[4], text_color[4]; float spacing; hud_ref_t item_messages, icons, alternate_icon_text; hud_block_t button_icons;
    hud_color_t color; hud_ref_t messages; hud_color_t objective_color;
} hud_messaging_t;                                                                          /* 0x120 */
/* hud_waypoint_definition (hud_definitions.h:90) and hud_waypoint_arrow (hud_nav_points.c:177) */
typedef struct {
    char name[32]; int32_t unused0[2]; uint32_t color; float opacity, fade; int16_t sequence[3], pad; int32_t unused1[4]; uint32_t flags;
    int32_t unused2[6];
} hud_waypoint_arrow_t;                                                                     /* 0x68 */
typedef struct { float top, bottom, left, right; int32_t unused0[8]; hud_ref_t arrow_bitmap; hud_block_t arrows; int32_t unused1[20]; } hud_waypoint_t;   /* 0x9c */
enum { HUD_WAYPOINT_ON_SCREEN, HUD_WAYPOINT_OFF_SCREEN, HUD_WAYPOINT_OCCLUDED };
enum { HUD_WAYPOINT_DONT_ROTATE_OFFSCREEN = 1 };

typedef struct {
    hud_messaging_t messaging; hud_waypoint_t waypoint; uint8_t multiplayer[0x104];
    hud_ref_t default_weapon_hud; float motion_sensor_range, motion_sensor_velocity_sensitivity, motion_sensor_scale; int16_t title_bounds[4]; int32_t unused[11];
    int16_t dmg_top, dmg_bottom, dmg_left, dmg_right; int32_t dmg_unused[8]; hud_ref_t dmg_bitmap; int16_t dmg_sequence, dmg_mp_sequence; uint32_t dmg_color; int32_t dmg_unused2[4];
    uint8_t timer[0x68]; hud_ref_t carnage; int16_t loading_begin, loading_end, checkpoint_begin, checkpoint_end; hud_ref_t checkpoint_sound; int32_t unused2[24];
} hud_globals_t;                                                                            /* 0x3c0+ */

/* ---- runtime state ---- */
typedef struct { uint32_t group; int32_t sequence_count; } hud_sheet_t;

/* weapon_interface_state (hud_weapon.c:236), primary magazine only plus an optional secondary */
typedef struct {
    int reloading, can_fire;
    int rounds_loaded, rounds_loaded_max, rounds_remaining, rounds_remaining_max;
} hud_magazine_t;
typedef struct {
    float heat, age; int overheated; int magazine_count; hud_magazine_t mag[2];
    int has_weapon;          /* weapon_index != NONE */
    int primary_trigger;     /* unit control flags: weapon_primary_trigger, throw_grenade */
    int throw_grenade;
    int no_grenades;         /* every grenade count 0 and no throw in progress */
    int zoom_level;          /* player_control_get_zoom_level: -1 none, else 0.. */
    float autoaim_level;     /* player_control_get_autoaim_level: 1.0 = target lock reticle */
    float target_distance, target_height;   /* metres, valid when autoaim_level == 1 */
} hud_weapon_state_t;

typedef struct {
    int32_t crosshair[HUD_CROSSHAIR_STATES];   /* crosshair_state.value (reference tick, NONE = -1, frame index for aim/zoom) */
    uint32_t render_flags;
    int32_t weapon_flash[HUD_FLASH_REFERENCES]; /* weapon_hud_state.last_weapon_flash_time */
    int32_t grenade_flash;
    float last_shield, last_body, fade_time; int32_t last_shield_hit; int32_t shield_flash, health_flash, motion_flash;
    int32_t aux_flash, aux_active;
    int32_t damage_start[4];     /* damage arrows top, left, bottom, right: tick of the hit, -1 none */
} hud_state_t;

/* ---- draw sink ---- */
typedef struct {
    uint32_t bitmap;         /* bitmap tag index */
    int sequence;            /* sprite sequence; -1: bitmap `frame` whole (non sprite bitmap) */
    int frame;               /* sprite within the sequence */
    int corner;              /* anchor corner used for the bounds (placement type) */
    const hud_placement_t *placement; /* offset / scale; NULL when has_point */
    int has_point; int px, py;        /* explicit point (digits), after anchor resolution */
    float scale;             /* hud_draw_bitmap scale argument */
    float theta;             /* rotation, radians (damage arrows) */
    float diameter;          /* >0: draw a square of this many pixels instead of the sprite's own size (motion sensor blips) */
    uint32_t argb;           /* vertex colour */
    int interface_bitmap;    /* bitmap_group type interface bitmaps: clip is in pixels, whole bitmap */
    int hide_outside;        /* crosshair HIDE_OUTSIDE_AREA: scope mask grows to the viewport */
    int reticle;             /* crosshair that follows view fov in the port, kept 1.0 on the DC (fixed 70 degrees except zoom) */
    /* meter */
    int meter;               /* 0 plain, 1 meter */
    int alpha_lit, alpha_flash;      /* texel intensity thresholds (hud_draw_meter min_alpha / max_alpha) */
    uint32_t argb_min, argb_max, argb_flash, argb_empty;
    float meter_fade, meter_intensity;   /* hud_draw_meter tint_color: alpha PIN(fade), intensity PIN(1 - opacity) */
} hud_draw_t;

typedef struct hud_sink {
    void *user;
    const uint8_t *(*tag)(void *user, uint32_t tag_index, uint32_t *size);     /* blob of a tag, NULL if absent */
    int (*frame_count)(void *user, uint32_t bitmap, int sequence);              /* sprites in the sequence, 0 none */
    void (*draw)(void *user, const hud_draw_t *d);
    /* pixel size of sprite `frame` of a sequence, 0 when unknown (optional: nav point distance numbers sit by the arrow's size) */
    int (*sprite_size)(void *user, uint32_t bitmap, int sequence, int frame, float *w, float *h);
} hud_sink_t;

/* ---- hud_sprites.pak (tools/assets/export_hud_sprites.py): sprite rectangles and meter pip tables, parsed in place ---- */
typedef struct { uint32_t tag, first_seq, seq_count; } hud_spr_sheet_t;
typedef struct { uint32_t first, count; } hud_spr_seq_t;
typedef struct { uint16_t bitmap, pad; float left, top, right, bottom, reg_x, reg_y; } hud_spr_sprite_t;
typedef struct { uint32_t sprite, first, count; } hud_spr_meter_t;
/* One meter threshold's band, 0..1 of the sprite: a quad (xl0, xr0) at y0 and (xl1, xr1) at y1. alpha = texel intensity + 1, so it is
 * lit when alpha <= the meter's (OpenCE: intensity < threshold); coverage = mean texel alpha 0..255 of the pip. */
typedef struct { float xl0, xr0, y0, xl1, xr1, y1; uint16_t alpha, coverage; } hud_pip_t;
typedef struct {
    const hud_spr_sheet_t *sheets; uint32_t sheet_count;
    const hud_spr_seq_t *seqs; uint32_t seq_count;
    const hud_spr_sprite_t *sprites; uint32_t sprite_count;
    const hud_spr_meter_t *meters; uint32_t meter_count;
    const hud_pip_t *pips; uint32_t pip_count;
} hud_sprites_t;
/* Points `out` into `data` (4-byte aligned). Returns 0, or -1 when the magic is wrong or the tables do not fill the file exactly. */
int hud_sprites_parse(const uint8_t *data, uint32_t size, hud_sprites_t *out);
/* The pips of a meter table (ascending alpha) with alpha in (above, up_to]: [*first, *first + result). */
uint32_t hud_pip_range(const hud_pip_t *pips, uint32_t count, int above, int up_to, uint32_t *first);

/* How a meter draw splits its pips (hud_draw_meter :1863, combiner rasterizer_xbox_dynavobgeom.c:422-481): pips below alpha_lit,
 * the flash band (alpha_lit, alpha_flash] (texels between min_alpha and max_alpha: gradient plus the full flash colour), and the
 * empty rest (alpha_flash, 256] when the background draws anything. Each pip is in one band. */
enum { HUD_BAND_LIT, HUD_BAND_FLASH, HUD_BAND_EMPTY };
typedef struct { int kind, above, up_to; } hud_meter_band_t;
int hud_meter_bands(const hud_draw_t *d, hud_meter_band_t out[3]);   /* count of bands, in drawing order */
/* The vertex colour of one pip, OpenCE's combiner evaluated at the pip's intensity: lit = (lerp(min, max, I) + flash * glow) *
 * coverage * (1 - opacity) with alpha fade; empty = background rgb * coverage * (1 - opacity) with alpha 255 - empty alpha. Drawn with
 * src ONE, dst SRCALPHA (OpenCE: src CONSTANTCOLOR = 1 - opacity, folded into the rgb; dst SRCALPHA). */
uint32_t hud_meter_pip_argb(const hud_draw_t *d, int alpha, int coverage);
/* The same colour with the meter's constant part unpacked once (a full shield and health bar is about 765 pips a frame: unpacking
 * three colours per pip was most of the HUD's 3 ms, Boot F HUDSPLIT). hud_meter_pip_argb is prepare + prepared. */
typedef struct { float lo[4], hi[4], fl[4], empty[4], intensity, lit, fade; int alpha_flash; } hud_pip_colors_t;
void hud_meter_pip_prepare(const hud_draw_t *d, hud_pip_colors_t *pc);
uint32_t hud_meter_pip_argb_prepared(const hud_pip_colors_t *pc, int alpha, int coverage);

/* ---- pure helpers ---- */
const void *hud_block_at(const uint8_t *blob, const hud_block_t *b, unsigned element_size, int index);
/* hud_calculate_point without bitmap data: top left / right corners at the window edge, offsets in 640x480 pixels */
void hud_calculate_point(int corner, int ox, int oy, int *x, int *y);
/* HUD SIZE (her ask 2026-11-09, Gouache spec; Halo: DCE DEPARTURE, an accessibility option, OpenCE draws its HUD at one size): a corner piece's offset from its
 * corner, its sprites, meters and digits grow by hud_size about that corner (the HUD MARGIN inset stays); the centre (crosshair, damage arrows, nav points)
 * never grows. The message lines take it too (hud_game.c). 1.0 = OpenCE's size: every product is x 1.0f, the output unchanged. */
extern float hud_size;
#define HUD_SIZE_STEPS 3   /* 100 / 125 / 150 % */
/* step 0..2 the player's; low: the picture is 320x240 (REC ROOM or the 320x240 resolution): x1.25 on top (Gouache), never past 150 %. */
static inline float hud_size_of(int step, int low) {
    float s = 1.0f + 0.25f * (float)(step < 0 ? 0 : step >= HUD_SIZE_STEPS ? HUD_SIZE_STEPS - 1 : step);
    if (low) s *= 1.25f;
    return s > 1.5f ? 1.5f : s;
}
/* Port addition (docs/archive/feature/HUD.md): corner anchored elements keep this many pixels off the screen edges. OpenCE's HUD sits at the tag
 * offsets from the window edge, which a television overscans; 0 is OpenCE's own placement. */
void hud_layout_set_inset(int x, int y);
/* hud_calculate_bitmap_bounds */
void hud_bitmap_bounds(int corner, float width, float height, float bounds[4]);
/* get_flash_color; reference 0 means "no reference time" (reverse flag aware) exactly as OpenCE */
uint32_t hud_flash_color(const hud_color_t *c, int32_t reference, int32_t now);
int32_t hud_flash_duration(const hud_color_t *c);
uint32_t hud_color_pick(const hud_color_t *c, int draw_flags, int32_t reference, int32_t now);
/* hud_draw_bitmap_internal :1548: screen corners (top left, top right, bottom left, bottom right) of a bitmap region of w x h
 * pixels placed by `d`; sprite sizes are (right-left)*bitmap width etc. */
void hud_quad(const hud_draw_t *d, float w, float h, float x[4], float y[4]);
/* tag colours carry alpha 0 when the author meant "opaque" (0x002896ff pistol reticle); see docs/archive/feature/HUD.md */
uint32_t hud_color_alpha(uint32_t argb);

void hud_state_init(hud_state_t *s);

/* weapon hud: resolves the parent chain, updates the 19 crosshair states, flash cutoffs */
void hud_weapon_update(hud_state_t *s, const hud_sink_t *sink, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now);
void hud_crosshairs_draw(hud_state_t *s, const hud_sink_t *sink, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now);
void hud_weapon_render(hud_state_t *s, const hud_sink_t *sink, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now,
                       uint32_t digits_tag);
void hud_grenade_render(hud_state_t *s, const hud_sink_t *sink, uint32_t grhi, int grenades, int32_t now, uint32_t digits_tag);

typedef struct {
    float shield, body;      /* 0..1 vitality; shield above 1 is overcharge */
    int dead, shield_depleted;
    float light_battery; int light_on;
    /* scripted_hud_show_* (dont_show bits) and scripted_hud_blink_* (blink bits) of unit_hud_globals->script_flags */
    int hide_health, hide_shield, hide_motion, blink_health, blink_shield, blink_motion;
} hud_unit_state_t;
void hud_unit_update(hud_state_t *s, const hud_unit_state_t *u, int32_t now);
void hud_unit_render(hud_state_t *s, const hud_sink_t *sink, uint32_t unhi, const hud_unit_state_t *u, int32_t now, int motion_sensor);

/* ---- damage arrows (hud_unit.c:628, player_effects.c:1282) ---- */
enum { HUD_DAMAGE_TOP, HUD_DAMAGE_LEFT, HUD_DAMAGE_BOTTOM, HUD_DAMAGE_RIGHT };
/* An attack from `source`: the arrow(s) to show, from the attacker's place relative to the view (right x forward x up are unit axes). */
void hud_damage_hit(hud_state_t *s, int32_t now, const float eye[3], const float right[3], const float forward[3], const float up[3],
                    const float source[3]);
/* hudg blob: draws the arrows still showing (up to a second). */
void hud_damage_render(hud_state_t *s, const hud_sink_t *sink, uint32_t hudg, int32_t now);

/* ---- nav points (interface/hud_nav_points.c) ---- */
/* One active nav point, resolved by the caller: its world position with the script's z offset applied, the hudg arrow index, and the
 * line-of-sight result (hud_get_nav_point_render_type: something other than the target blocks the view from the head). */
typedef struct { float pos[3]; int arrow; int occluded; } hud_nav_point_t;
/* Camera for the 640x480 HUD space: unit axes, and the focal length in HUD pixels (320 / tan(half horizontal fov)). */
typedef struct { float eye[3], right[3], forward[3], up[3], focal; } hud_nav_view_t;
/* custom_render_nav_point :678 up to the draw: the arrow's HUD position (centre anchored), rotation, scale and waypoint type. Returns 0
 * when the arrow index is out of range. `radii` are the clamp ellipse's horizontal and vertical radii. */
typedef struct { float x, y, theta, scale, distance; int type; } hud_nav_place_t;
void hud_nav_place(const hud_nav_view_t *view, const hud_nav_point_t *p, float horizontal_radius, float vertical_radius, int dont_rotate,
                   hud_nav_place_t *out);
/* hud_render_nav_points :900 for the points the caller resolved. */
void hud_nav_render(const hud_sink_t *sink, uint32_t hudg, uint32_t digits_tag, const hud_nav_view_t *view, const hud_nav_point_t *points, int count);
/* The scripted HUD timer (interface/hud_messaging.c hud_render_timer :837-910): minutes, seconds and hundredths, two digits each with leading zeros, scale 2, at `corner` + (x, y),
 * in hudg's timer colour (time_up_color once out), flashing from `reference`. Draws with the HUD digits bitmap the counters already use (no other texture). */
void hud_timer_render(const hud_sink_t *sink, uint32_t hudg, uint32_t digits_tag, int ticks, int flash, int time_up, int corner, int x, int y, int32_t reference, int32_t now);

/* ---- hud message text (hmt tag): a named message as text and icon runs ---- */
typedef struct { int icon; const uint16_t *text; int length; } hud_run_t;   /* icon < 0: a text run of `length` UTF-16 units */
/* Finds message `name`; returns the number of runs (0 if absent). Text keeps the tag's |n line breaks. */
int hud_message_find(const uint8_t *hmt, uint32_t size, const char *name, hud_run_t *runs, int max_runs);

/* The name of message `index` of an hmt tag (the index hud_set_objective_text / hud_set_help_text pass); 0 when out of range. */
int hud_message_name(const uint8_t *hmt, uint32_t size, int index, char name[33]);

/* ustr (string list) tag: string `index` as UTF-16 (the tag's terminating 0 not counted). Returns 0 when absent. */
int hud_string_get(const uint8_t *ustr, uint32_t size, int index, const uint16_t **text, int *length);
/* Argument 0 of swap_weapon / remind_to_switch_weapons is the weapon's messaging icon in OpenCE (hud.c:473-501); the port names it from the item's
 * hud_item_messages string, which is the pickup line ("Picked up a plasma pistol"): the units to skip so the prompt reads "... swap for a plasma pistol".
 * 0 when the string does not start with "Picked up " (shown whole). */
int hud_item_name_skip(const uint16_t *text, int length);

/* One UTF-16 unit of a HUD string as the ASCII the HUD font has (hud.c atlas: 32..126 only): itself, the typographic quotes, dashes, no-break space,
 * ellipsis and guillemets as their plain forms (b30's "door" U+2019 "s"), anything else '?'. Writes 1..3 chars to out, returns the count. */
int hud_ascii_unit(unsigned u, char out[3]);

#endif
