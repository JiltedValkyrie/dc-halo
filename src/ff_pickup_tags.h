/* FIREFIGHT's readable pickups (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only; her playtest 2: "Idk what these are..."). OpenCE draws a pickup as the item's own model and labels
 * nothing (items/items.c item_new; the weapon pickup prompt of hud.c names a weapon only when the player stands on it). The arena is a flat fan with grey bars, boxes and light shafts
 * on the floor, and she could not tell a health kit from a weapon. What this adds, all flat HUD shapes through the menu sink (no texture, no VRAM, no model):
 *   1. an ICON floating over every pickup when the player is within FFP_ICON_REACH of it: a small plate with a border in the pickup's beam colour and a shape that says what it is - a red cross (health), a
 *      shield (overshield), a grenade (frag green, plasma blue), the bullets / shells / rocket / battery / needles of the weapon an ammo box feeds, and for a weapon its silhouette
 *      (pistol, assault rifle, plasma pistol, plasma rifle, sniper rifle, shotgun, rocket launcher, needler);
 *   2. a one or two word NAME under the icon (HEALTH, AR AMMO, ROCKETS, GRENADES ...) within FFP_LABEL_REACH, in the HUD font with a drop shadow, fading in from FFP_LABEL_FADE;
 *   3. the beam colour code the light shafts already had (src/ff_beacon.h ffl_rgb: green health, blue shield, orange grenades, white weapons, yellow ammo), written out once as the
 *      legend line of the pause overlay (ffp_legend_draw) and in the README.
 * Same projection and sink as the allies' name tags (src/firefight_tags.h, fft_project); occlusion is not tested (a wall hides nothing, as the tags), the nearest FFP_MAX only, so a ring of
 * eight stays quiet. Portable (no KOS): the choice, the projection, the shapes and the drawing are host tested by tests/ff_pickup_tags_test.c. */
#ifndef DCE_FF_PICKUP_TAGS_H
#define DCE_FF_PICKUP_TAGS_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <stdio.h>
#include <string.h>
#include "gameplay.h"
#include "weapon.h"
#include "ff_beacon.h"        /* ffl_rgb: the beam colour of a kind */
#include "ff_sprites.h"       /* ffs_weapon_rgb, ffs_top_rgb: a weapon's own colour */
#include "firefight_tags.h"   /* fft_view_t, fft_project, fft_argb, the sink */
#include "dce_mem.h"

/* 2026-10-25 (design ruling after the boot: she loves the floating text and the icons; amended: only when you are close): the icon and the name float over a pickup again, the same shapes and colours as before, but they
 * appear only when the player is within FFP_ICON_REACH (3 wu, about 9 m) of the pickup, fading in over the last FFP_LABEL_FADE..FFP_LABEL_REACH (half a wu) so nothing pops. They are anchored just above the real
 * item lying on the ground (the campaign's own card or model, level.c ff_loot_collect / draw_models / draw_held_cards): the anchor is the TOP of the item's model (its bounds), so a rocket launcher and an ammo box
 * each get a sensible gap, and the tag is lifted FFP_CLEAR_PX pixels more so it sits above the model instead of over it. The icon is not the item's stand-in. The light shaft of src/ff_beacon.h stays up on every
 * pickup until it is taken. 0 hides the tags (level.c firefight_pickup_tags_draw); no settings row. */
#define FFP_FLOATING_TAGS 1

#define FFP_ICON_REACH 3.0f     /* wu from the player's feet to the pickup (about 9 m): the icon and the name are there only inside this, the same distance for both (the tag is gone at 3.0) */
#define FFP_LABEL_REACH 3.0f    /* wu: gone at this distance ... */
#define FFP_LABEL_FADE 2.5f     /* ... full strength up to here, linear between: they fade in over the last half wu as you walk up */
#define FFP_MAX 8               /* icons a frame: the nearest */
#define FFP_LIFT 0.55f          /* wu above the pickup's position where the plate's bottom edge is anchored when the item's own height is not known */
#define FFP_TOP_MIN 0.08f       /* wu: the least height of an item's top above its position (a flat box still gets a gap) */
#define FFP_TOP_MAX 1.20f       /* ... and the most (a bad model bound never lifts a tag off the screen) */
#define FFP_TOP_UNKNOWN -1.0f   /* the caller's "no model at hand" (ffp_item_top's argument); a real bound is never exactly this */
#define FFP_TOP_DEFAULT 0.25f   /* the height of an item whose model is not at hand */
#define FFP_BOTTOM_PX 450       /* layout px: the lowest the tag's anchor sits (the name, 12 px under it, stays on the screen) */
#define FFP_CLEAR_PX 16         /* layout px the tag is lifted over the projected top of the item: the name (12 px under the anchor) then ends just above the model, not on it */
#define FFP_GRID_W 24           /* the icon grid, layout px at scale 1 */
#define FFP_GRID_H 16
#define FFP_PLATE_PAD 2         /* px of plate round the grid */
#define FFP_SPARK_SCALE 0.6f    /* FIREFIGHT: the bullet impact sparks (fx.c fx_impact_ex) are this share of OpenCE's size and redder (fx_set_spark_scale): her "small yellow flecks" were those, and read as pickups
                                 * beside the yellow ammo beams; OpenCE's size and colour stay everywhere else */
#define FFP_MARGIN 18           /* layout px: an anchor nearer the screen edge is dropped (the plate is 28 wide) */

/* ---- what a pickup is called and drawn as ---- */
enum { FFP_I_HEALTH, FFP_I_SHIELD, FFP_I_FRAG, FFP_I_PLASMA,
       FFP_I_BULLETS, FFP_I_SNIPER, FFP_I_SHELLS, FFP_I_ROCKET, FFP_I_CELL, FFP_I_NEEDLES,     /* ammo, by the shape of what it feeds */
       FFP_I_WEAPON,                                                                            /* + WPN_*: the weapons' silhouettes */
       FFP_I_SUPPLY = FFP_I_WEAPON + WPN_CE_TYPES,                                                 /* a SUPPLY crate (src/ff_loot.h) */
       FFP_ICONS };

/* GP_PICKUP_* -> the icon, -1 for a kind this does not know (it gets no icon) */
static inline int ffp_icon(unsigned kind) {
    static const uint8_t ammo[WPN_CE_TYPES] = { FFP_I_BULLETS, FFP_I_BULLETS, FFP_I_CELL, FFP_I_CELL, FFP_I_SNIPER, FFP_I_SHELLS, FFP_I_ROCKET, FFP_I_NEEDLES };   /* WPN_ order */
    if (kind == GP_PICKUP_HEALTH) return FFP_I_HEALTH;
    if (kind == GP_PICKUP_SHIELD) return FFP_I_SHIELD;
    if (kind >= GP_PICKUP_GRENADE && kind < GP_PICKUP_WEAPON) return kind == GP_PICKUP_GRENADE ? FFP_I_FRAG : FFP_I_PLASMA;
    if (kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_WEAPON + WPN_CE_TYPES) return FFP_I_WEAPON + (int)(kind - GP_PICKUP_WEAPON);
    if (kind >= GP_PICKUP_AMMO && kind < GP_PICKUP_AMMO + WPN_CE_TYPES) return ammo[kind - GP_PICKUP_AMMO];
    if (kind == GP_PICKUP_SUPPLY) return FFP_I_SUPPLY;
    return -1;
}

/* the one or two word name (capitals, the HUD font has no lower case), NULL for a kind this does not know */
static inline const char *ffp_label(unsigned kind) {
    static const char *const weapon[WPN_CE_TYPES] = { "PISTOL", "ASSAULT RIFLE", "PLASMA PISTOL", "PLASMA RIFLE", "SNIPER RIFLE", "SHOTGUN", "ROCKET LAUNCHER", "NEEDLER" };
    static const char *const ammo[WPN_CE_TYPES] = { "PISTOL AMMO", "AR AMMO", "PLASMA CELL", "PLASMA CELL", "SNIPER AMMO", "SHELLS", "ROCKETS", "NEEDLES" };
    if (kind == GP_PICKUP_HEALTH) return "HEALTH";
    if (kind == GP_PICKUP_SHIELD) return "OVERSHIELD";
    if (kind >= GP_PICKUP_GRENADE && kind < GP_PICKUP_WEAPON) return kind == GP_PICKUP_GRENADE ? "FRAG GRENADES" : "PLASMA GRENADES";
    if (kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_WEAPON + WPN_CE_TYPES) return weapon[kind - GP_PICKUP_WEAPON];
    if (kind >= GP_PICKUP_AMMO && kind < GP_PICKUP_AMMO + WPN_CE_TYPES) return ammo[kind - GP_PICKUP_AMMO];
    if (kind == GP_PICKUP_SUPPLY) return "SUPPLY";
    return NULL;
}

/* ---- the shapes: rectangles on a 24 x 16 grid, c = 0 the body, 1 the accent, 2 the dark parts ---- */
typedef struct { uint8_t x, y, w, h, c; } ffp_rect_t;
typedef struct { const ffp_rect_t *r; uint8_t n; } ffp_shape_t;
#define FFP_SHAPE(name, ...) static const ffp_rect_t name[] = { __VA_ARGS__ }
FFP_SHAPE(ffp_s_health,  {5,1,14,14,0}, {10,3,4,10,1}, {7,6,10,4,1});
FFP_SHAPE(ffp_s_shield,  {4,1,16,3,0}, {5,4,14,5,0}, {6,9,12,3,0}, {8,12,8,2,0}, {10,14,4,1,0}, {9,4,6,5,1});
FFP_SHAPE(ffp_s_grenade, {7,4,10,11,0}, {6,6,12,7,0}, {9,1,6,3,2}, {14,2,4,2,2}, {10,7,4,4,1});
FFP_SHAPE(ffp_s_bullets, {5,6,4,8,0}, {10,6,4,8,0}, {15,6,4,8,0}, {6,3,2,3,1}, {11,3,2,3,1}, {16,3,2,3,1}, {4,14,16,2,2});
FFP_SHAPE(ffp_s_sniper,  {9,5,6,10,0}, {10,1,4,4,1}, {8,15,8,1,2});
FFP_SHAPE(ffp_s_shells,  {6,5,5,9,0}, {13,5,5,9,0}, {6,12,5,3,1}, {13,12,5,3,1}, {6,3,5,2,2}, {13,3,5,2,2});
FFP_SHAPE(ffp_s_rocket,  {4,6,14,5,0}, {18,7,3,3,1}, {21,8,2,1,1}, {2,4,3,2,2}, {2,11,3,2,2});
FFP_SHAPE(ffp_s_cell,    {6,2,12,13,0}, {9,5,6,7,1}, {9,0,6,2,2});
FFP_SHAPE(ffp_s_needles, {5,8,3,7,0}, {10,3,4,12,0}, {16,6,3,9,0}, {6,5,1,3,1}, {11,0,2,3,1}, {17,3,1,3,1});
FFP_SHAPE(ffp_s_pistol,  {4,3,14,4,0}, {18,4,3,2,0}, {5,7,4,7,0}, {9,8,3,2,2}, {5,2,2,1,1}, {16,2,2,1,1});
FFP_SHAPE(ffp_s_rifle,   {5,5,14,4,0}, {19,6,5,2,0}, {0,5,5,5,0}, {10,9,3,6,2}, {14,9,3,5,0}, {9,3,6,2,1});
FFP_SHAPE(ffp_s_plpist,  {6,3,12,6,0}, {18,2,4,3,1}, {18,8,4,3,1}, {7,9,4,6,2}, {11,5,4,2,1});
FFP_SHAPE(ffp_s_plrifle, {3,4,16,6,0}, {19,2,3,12,1}, {8,10,3,5,2}, {8,6,8,2,1});
FFP_SHAPE(ffp_s_wsniper, {4,6,16,3,0}, {20,6,4,2,0}, {0,5,5,6,0}, {7,2,10,3,1}, {11,9,3,3,2}, {14,9,3,4,0});
FFP_SHAPE(ffp_s_shotgun, {5,6,17,3,0}, {11,9,7,3,2}, {0,6,5,5,0}, {3,9,3,5,0}, {22,5,2,5,1});
FFP_SHAPE(ffp_s_rlaunch, {2,3,20,7,0}, {22,2,2,9,1}, {9,10,3,5,2}, {16,1,3,2,2}, {5,1,5,2,1});
FFP_SHAPE(ffp_s_needler, {4,4,15,6,0}, {7,1,3,3,1}, {12,1,3,3,1}, {17,2,2,2,1}, {19,6,4,2,2}, {8,10,3,5,2});
FFP_SHAPE(ffp_s_supply,  {3,4,18,11,0}, {3,4,18,2,1}, {11,4,2,11,1}, {3,9,18,1,2}, {6,1,12,3,2});
#define FFP_N(a) ((uint8_t)(sizeof(a) / sizeof((a)[0])))

/* the shape of icon `icon` (FFP_I_*), NULL r for a bad index. Weapon silhouettes follow WPN_ order: pistol, rifle, plasma pistol, plasma rifle, sniper, shotgun, rocket launcher, needler. */
static inline ffp_shape_t ffp_shape(int icon) {
    static const ffp_shape_t t[FFP_ICONS] = {
        [FFP_I_HEALTH] = { ffp_s_health, FFP_N(ffp_s_health) }, [FFP_I_SHIELD] = { ffp_s_shield, FFP_N(ffp_s_shield) },
        [FFP_I_FRAG] = { ffp_s_grenade, FFP_N(ffp_s_grenade) }, [FFP_I_PLASMA] = { ffp_s_grenade, FFP_N(ffp_s_grenade) },
        [FFP_I_BULLETS] = { ffp_s_bullets, FFP_N(ffp_s_bullets) }, [FFP_I_SNIPER] = { ffp_s_sniper, FFP_N(ffp_s_sniper) },
        [FFP_I_SHELLS] = { ffp_s_shells, FFP_N(ffp_s_shells) }, [FFP_I_ROCKET] = { ffp_s_rocket, FFP_N(ffp_s_rocket) },
        [FFP_I_CELL] = { ffp_s_cell, FFP_N(ffp_s_cell) }, [FFP_I_NEEDLES] = { ffp_s_needles, FFP_N(ffp_s_needles) },
        [FFP_I_WEAPON + WPN_PISTOL] = { ffp_s_pistol, FFP_N(ffp_s_pistol) }, [FFP_I_WEAPON + WPN_RIFLE] = { ffp_s_rifle, FFP_N(ffp_s_rifle) },
        [FFP_I_WEAPON + WPN_PLASMA_PISTOL] = { ffp_s_plpist, FFP_N(ffp_s_plpist) }, [FFP_I_WEAPON + WPN_PLASMA_RIFLE] = { ffp_s_plrifle, FFP_N(ffp_s_plrifle) },
        [FFP_I_WEAPON + WPN_SNIPER] = { ffp_s_wsniper, FFP_N(ffp_s_wsniper) }, [FFP_I_WEAPON + WPN_SHOTGUN] = { ffp_s_shotgun, FFP_N(ffp_s_shotgun) },
        [FFP_I_WEAPON + WPN_ROCKET] = { ffp_s_rlaunch, FFP_N(ffp_s_rlaunch) }, [FFP_I_WEAPON + WPN_NEEDLER] = { ffp_s_needler, FFP_N(ffp_s_needler) },
        [FFP_I_SUPPLY] = { ffp_s_supply, FFP_N(ffp_s_supply) },
    };
    ffp_shape_t none = { NULL, 0 };
    return icon >= 0 && icon < FFP_ICONS ? t[icon] : none;
}

/* the three colours of an icon (body, accent, dark), opaque 0xAARRGGBB: a weapon in its own colour (steel, plasma blue, needler pink), the rest as the thing it is */
static inline void ffp_palette(int icon, uint32_t out[3]) {
    out[2] = 0xff1c2024u;
    switch (icon) {
    case FFP_I_HEALTH: out[0] = 0xfff0f0f0u; out[1] = 0xffd02020u; return;
    case FFP_I_SHIELD: out[0] = 0xff50a0ffu; out[1] = 0xffb0d8ffu; return;
    case FFP_I_FRAG: out[0] = 0xff4aa84au; out[1] = 0xffa0e0a0u; out[2] = 0xff909090u; return;
    case FFP_I_PLASMA: out[0] = 0xff48a0f0u; out[1] = 0xffc0e8ffu; out[2] = 0xff909090u; return;
    case FFP_I_BULLETS: case FFP_I_SNIPER: out[0] = 0xffd8b040u; out[1] = 0xfff0e0a0u; out[2] = 0xff6a5020u; return;
    case FFP_I_SHELLS: out[0] = 0xffd03030u; out[1] = 0xffd8b040u; out[2] = 0xff702020u; return;
    case FFP_I_ROCKET: out[0] = 0xff8c9a58u; out[1] = 0xffe0e0e0u; out[2] = 0xffc05030u; return;
    case FFP_I_CELL: out[0] = 0xff3a8cd0u; out[1] = 0xffb0f0ffu; out[2] = 0xff808890u; return;
    case FFP_I_NEEDLES: out[0] = 0xffc060b8u; out[1] = 0xffffb0f0u; out[2] = 0xff803078u; return;
    case FFP_I_SUPPLY: out[0] = 0xff8a6a3cu; out[1] = 0xffe080ffu; out[2] = 0xff4a3820u; return;
    default:
        if (icon >= FFP_I_WEAPON && icon < FFP_I_WEAPON + WPN_CE_TYPES) { out[0] = ffs_weapon_rgb((unsigned)(icon - FFP_I_WEAPON)); out[1] = ffs_top_rgb(out[0]); return; }
        out[0] = out[1] = 0xffffffffu;
    }
}

/* ---- the choice: the nearest FFP_MAX pickups in front of the camera ---- */
typedef struct { float x, y, distance, scale, plate_alpha, label_alpha; unsigned kind; } ffp_tag_t;

static inline float ffp_scale(float distance) { (void)distance; return 1.0f; }   /* inside 3 wu the icon is always full size */
static inline float ffp_label_alpha(float distance) {   /* the fade-in of the icon and the name, both: 1 up to FFP_LABEL_FADE, 0 at FFP_LABEL_REACH */
    if (distance <= FFP_LABEL_FADE) return 1.0f;
    if (distance >= FFP_LABEL_REACH) return 0.0f;
    return (FFP_LABEL_REACH - distance) / (FFP_LABEL_REACH - FFP_LABEL_FADE);
}
static inline float ffp_plate_alpha(float distance) { return ffp_label_alpha(distance); }

/* The height of an item's top above its position, from its model's upper bound `hi_z` (wu, model space; a negative value: the model is not at hand): clamped to FFP_TOP_MIN..FFP_TOP_MAX. */
static inline float ffp_item_top(float hi_z) {
    uint32_t bits;   /* NaN by its bits: the game builds with -ffast-math (-ffinite-math-only), under which `x != x` folds away and a NaN would pass every compare below as itself */
    dce_memcpy(&bits, &hi_z, sizeof(bits));
    if ((bits & 0x7fffffffu) > 0x7f800000u || hi_z == FFP_TOP_UNKNOWN) return FFP_TOP_DEFAULT;   /* NaN is "not known" too; the one sentinel is exactly FFP_TOP_UNKNOWN */
    return shz_clampf(hi_z, FFP_TOP_MIN, FFP_TOP_MAX);   /* any other negative bound (and -inf) is a flat item: the least, +inf the most */
}

/* pos[i] / kinds[i]: the pickups (GP_PICKUP_*), n of them. top[i] (wu above pos[i]) is the item's own top (ffp_item_top): the tag is anchored there and lifted FFP_CLEAR_PX pixels so it clears the
 * model; NULL top: the old anchor FFP_LIFT over the position, no lift. Fills out[] nearest first, returns the count (0 .. FFP_MAX). */
static inline int ffp_collect(const fft_view_t *v, const float player[2], const float (*pos)[3], const float *top, const uint16_t *kinds, int n, ffp_tag_t out[FFP_MAX]) {
    const float px = player ? player[0] : v->cam[0], py = player ? player[1] : v->cam[1];   /* the player's feet on the floor plan: the camera in first person, his body in the third person view */
    int count = 0;
    for (int i = 0; i < n; i++) {
        if (ffp_icon(kinds[i]) < 0) continue;
        const float dx = pos[i][0] - px, dy = pos[i][1] - py;
        const float reach = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)));   /* the player's distance to the pickup on the floor plan */
        if (reach >= FFP_ICON_REACH) continue;
        const float anchor[3] = { pos[i][0], pos[i][1], pos[i][2] + (top ? top[i] : FFP_LIFT) };
        fft_point_t p;
        if (!fft_project(v, anchor, &p)) continue;
        if (top) {   /* over the model, not on it; an item that has slid below the bottom of the screen as he walks up to it keeps its tag on the bottom edge (it is about to be picked up) */
            p.y -= (float)FFP_CLEAR_PX;
            if (p.y > (float)FFP_BOTTOM_PX) p.y = (float)FFP_BOTTOM_PX;
        }
        if (p.x < FFP_MARGIN || p.x > 640.0f - FFP_MARGIN || p.y < FFP_MARGIN || (!top && p.y > 480.0f - FFP_MARGIN)) continue;
        ffp_tag_t t = { p.x, p.y, reach, ffp_scale(reach), ffp_plate_alpha(reach), ffp_label_alpha(reach), kinds[i] };
        int at = count;
        if (count == FFP_MAX) {   /* full: the farthest held one makes way for a nearer one */
            int far_i = 0;
            for (int k = 1; k < FFP_MAX; k++) if (out[k].distance > out[far_i].distance) far_i = k;
            if (out[far_i].distance <= reach) continue;
            at = far_i;
        } else count++;
        out[at] = t;
    }
    for (int i = 1; i < count; i++) {   /* nearest first */
        const ffp_tag_t key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].distance > key.distance) { out[j + 1] = out[j]; j--; }
        out[j + 1] = key;
    }
    return count;
}

/* ---- drawing through the menu sink ---- */
static inline int ffp_px(float v) { return (int)(v + (v < 0.0f ? -0.5f : 0.5f)); }

/* One icon: a dark plate with a border in the beam colour, the shape inside, centred on cx with its bottom edge at `bottom`; k the scale, alpha 0..1. Returns the plate's top y. */
static inline int ffp_draw_icon(const mw_sink_t *s, int icon, unsigned kind, float cx, float bottom, float k, float alpha) {
    const ffp_shape_t sh = ffp_shape(icon);
    if (!sh.r) return (int)bottom;
    uint32_t pal[3];
    ffp_palette(icon, pal);
    const float pw = (float)(FFP_GRID_W + 2 * FFP_PLATE_PAD) * k, ph = (float)(FFP_GRID_H + 2 * FFP_PLATE_PAD) * k;
    const int px = ffp_px(cx - pw * 0.5f), py = ffp_px(bottom - ph), w = ffp_px(pw), h = ffp_px(ph);
    const uint32_t beam = ffl_rgb(kind);
    s->rect(s->user, px, py, w, h, fft_argb(beam, alpha));                                                           /* the border: the beam's colour */
    s->rect(s->user, px + 1, py + 1, w - 2, h - 2, fft_argb(0xff0a1018u, alpha * 0.82f));                            /* the plate */
    const float gx = (float)px + 1.0f + (pw - (float)FFP_GRID_W * k) * 0.5f - 0.5f, gy = (float)py + 1.0f + (ph - (float)FFP_GRID_H * k) * 0.5f - 0.5f;
    for (unsigned i = 0; i < sh.n; i++) {
        const ffp_rect_t *r = &sh.r[i];
        int rw = ffp_px((float)r->w * k), rh = ffp_px((float)r->h * k);
        s->rect(s->user, ffp_px(gx + (float)r->x * k), ffp_px(gy + (float)r->y * k), rw < 1 ? 1 : rw, rh < 1 ? 1 : rh, fft_argb(pal[r->c], alpha));
    }
    return py;
}

static inline void ffp_draw(const mw_sink_t *s, const ffp_tag_t *tags, int count) {
    for (int i = count - 1; i >= 0; i--) {   /* the farthest first: a nearer plate covers it */
        const ffp_tag_t *t = &tags[i];
        ffp_draw_icon(s, ffp_icon(t->kind), t->kind, t->x, t->y, t->scale, t->plate_alpha);
        const char *label = ffp_label(t->kind);
        if (!label || t->label_alpha <= 0.0f) continue;
        const int w = s->width(s->user, MW_FONT_SMALL, label, 100);
        const int x = (int)(t->x + 0.5f) - w / 2, base = (int)(t->y + 0.5f) + 12;
        s->text(s->user, MW_FONT_SMALL, x + 1, base + 1, label, fft_argb(0xff000000u, t->label_alpha * 0.75f), 100);   /* the shadow */
        s->text(s->user, MW_FONT_SMALL, x, base, label, fft_argb(ffl_rgb(t->kind), t->label_alpha), 100);               /* the name in the beam's colour */
    }
}

/* ---- the legend: the beam colour code, one line (the pause overlay; the README says the same) ---- */
typedef struct { const char *word, *means; unsigned kind; } ffp_legend_t;
static const ffp_legend_t ffp_legend[5] = {
    { "GREEN", "HEALTH", GP_PICKUP_HEALTH }, { "BLUE", "SHIELD", GP_PICKUP_SHIELD }, { "ORANGE", "GRENADES", GP_PICKUP_GRENADE },
    { "WHITE", "WEAPONS", GP_PICKUP_WEAPON }, { "YELLOW", "AMMO", GP_PICKUP_AMMO },
};
/* The plain text of the legend, for the host test and the README: "GREEN HEALTH  BLUE SHIELD  ORANGE GRENADES  WHITE WEAPONS  YELLOW AMMO". */
static inline size_t ffp_legend_text(char *out, size_t size) {
    size_t n = 0;
    out[0] = 0;
    for (int i = 0; i < 5; i++) n += (size_t)snprintf(out + (n < size ? n : size), n < size ? size - n : 0, "%s%s %s", i ? "  " : "", ffp_legend[i].word, ffp_legend[i].means);
    return n;
}
/* Drawn left to right from x on one baseline: each colour word in its beam colour, its meaning in `mean_argb`; the line is centred on the middle of [x, x + width]. */
static inline void ffp_legend_draw(const mw_sink_t *s, int x, int base, int width, uint32_t mean_argb) {
    enum { GAP = 14, SPACE = 5 };
    int total = 0, ww[5], mw[5];
    for (int i = 0; i < 5; i++) {
        ww[i] = s->width(s->user, MW_FONT_SMALL, ffp_legend[i].word, 100);
        mw[i] = s->width(s->user, MW_FONT_SMALL, ffp_legend[i].means, 100);
        total += ww[i] + SPACE + mw[i] + (i ? GAP : 0);
    }
    int at = x + (width - total) / 2;
    if (at < x) at = x;
    for (int i = 0; i < 5; i++) {
        s->text(s->user, MW_FONT_SMALL, at, base, ffp_legend[i].word, ffl_rgb(ffp_legend[i].kind), 100);
        s->text(s->user, MW_FONT_SMALL, at + ww[i] + SPACE, base, ffp_legend[i].means, mean_argb, 100);
        at += ww[i] + SPACE + mw[i] + GAP;
    }
}

/* ---- the overlay's ITEMS tab: every icon with the colour word it goes with, then the legend line ---- */
typedef struct { unsigned kinds[8]; uint8_t count; uint8_t legend; } ffp_item_row_t;
static const ffp_item_row_t ffp_item_rows[5] = {
    { { GP_PICKUP_HEALTH }, 1, 0 },
    { { GP_PICKUP_SHIELD }, 1, 1 },
    { { GP_PICKUP_GRENADE, GP_PICKUP_GRENADE + 1 }, 2, 2 },
    { { GP_PICKUP_WEAPON + WPN_PISTOL, GP_PICKUP_WEAPON + WPN_RIFLE, GP_PICKUP_WEAPON + WPN_PLASMA_PISTOL, GP_PICKUP_WEAPON + WPN_PLASMA_RIFLE,
        GP_PICKUP_WEAPON + WPN_SNIPER, GP_PICKUP_WEAPON + WPN_SHOTGUN, GP_PICKUP_WEAPON + WPN_ROCKET, GP_PICKUP_WEAPON + WPN_NEEDLER }, 8, 3 },
    { { GP_PICKUP_AMMO + WPN_RIFLE, GP_PICKUP_AMMO + WPN_SNIPER, GP_PICKUP_AMMO + WPN_SHOTGUN, GP_PICKUP_AMMO + WPN_ROCKET, GP_PICKUP_AMMO + WPN_PLASMA_PISTOL,
        GP_PICKUP_AMMO + WPN_NEEDLER }, 6, 4 },
};
#define FFP_ITEMS_ROW_PITCH 50
#define FFP_ITEMS_ICON_STEP 36
/* The tab's body inside a card at (x, top) 560 wide: a row per colour (the colour word in its beam colour, its meaning, then the icons that colour marks), a caption and the legend line. */
static inline void ffp_items_tab_draw(const mw_sink_t *s, int x, int top, uint32_t mute_argb) {
    for (int r = 0; r < 5; r++) {
        const ffp_item_row_t *row = &ffp_item_rows[r];
        const int y = top + 10 + r * FFP_ITEMS_ROW_PITCH;
        const int ww = s->width(s->user, MW_FONT_SMALL, ffp_legend[row->legend].word, 100);
        s->text(s->user, MW_FONT_SMALL, x + 14, y + 26, ffp_legend[row->legend].word, ffl_rgb(ffp_legend[row->legend].kind), 100);
        s->text(s->user, MW_FONT_SMALL, x + 14 + ww + 6, y + 26, ffp_legend[row->legend].means, mute_argb, 100);
        for (int i = 0; i < row->count; i++)
            ffp_draw_icon(s, ffp_icon(row->kinds[i]), row->kinds[i], (float)(x + 200 + i * FFP_ITEMS_ICON_STEP), (float)(y + 34), 1.0f, 1.0f);
    }
    s->text(s->user, MW_FONT_SMALL, x + 14, top + 10 + 5 * FFP_ITEMS_ROW_PITCH + 6, "THE GLOW ON THE FLOOR UNDER A PICKUP HAS ITS COLOUR.", mute_argb, 100);
    s->text(s->user, MW_FONT_SMALL, x + 14, top + 10 + 5 * FFP_ITEMS_ROW_PITCH + 22, "A LIGHT SHAFT STANDS OVER IT UNTIL YOU TAKE IT.", mute_argb, 100);
    ffp_legend_draw(s, x + 14, top + 10 + 5 * FFP_ITEMS_ROW_PITCH + 42, 532, mute_argb);
}

#endif
