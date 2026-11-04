/* MP player markers (F15.names, Lead call 11-05): OpenCE's teammate triangle, the names over the heads and the crosshair's target name, for the match's other players.
 *   1 teammate triangle: interface/hud.c:960-992 hud_draw_players (every living teammate, no range, no line of sight), :902-958 hud_draw_friendly_indicator (head + 0.30 wu,
 *     the bitmap's top cropped by the view depth, :942 at least 0.075 kept); on when game_engine_display_team_indicators (game/game_engine.c:5245-5252: friendly navpoints and teams).
 *     ADAPTATION: the bitmap (multiplayer_hud sequence 0) is not baked; a flat triangle in the team's colour stands in for it, its top cropped the same way (VRAM 0).
 *   2 names over the heads: hud.c:1224-1257 hud_draw_player_names (an OpenCE port addition), allies only here (same team_index :1247; free for all: everyone, HYPOTHESIS: players.c:1258 player_new puts every player on team 1): over the triangle (:1173), whole to 15 wu, 0.4 from 51 wu (1 - (d - 15) / 60, :1188),
 *     the HUD's text colour (:1111 hud_player_name_color), only while game_engine_draw_object_in_motion_sensor lets it (game_engine.c:5299-5318: the variant's radar).
 *     DEPARTURE (Lead): the enemies' names (motion sensor range :1105, line of sight, camo :1155) are not drawn.
 *   3 the crosshair's name: game_engine.c:8293-8352 internal_rasterize_target_name, :2966-3035 find_closest_player_index (the aim assist's target first, else the living bipeds
 *     in a 7.5 degree cone nearer than 20 wu :3022-3023, :3617 any team), held 15 ticks, alpha (hold/10)^1.9 / 2 (:973-979), 11 characters, light blue :3871, centred near the top :3880-3883.
 * Portable (no KOS): tests/mp_markers_test.c. level.c mp_markers_draw feeds the camera (firefight_tags.h fft_view_t), the players and the aim target. */
#ifndef DCE_MP_MARKERS_H
#define DCE_MP_MARKERS_H

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "firefight_tags.h"   /* fft_view_t, fft_project, fft_argb */
#include "menu_widgets.h"

#define MPM_HEAD 0.70f            /* wu, feet to head: unit_get_head_position (HYPOTHESIS: the cyborg's head marker; firefight_tags.h's 0.70) */
#define MPM_OVER 0.30f            /* hud.c:908: the triangle stands this far over the head */
#define MPM_Z_NEAR 0.0625f        /* the depth crop's frustum (hud.c:938-941): rasterizer near_clip_distance (level.c NEAR_Z_WORLD) ... */
#define MPM_Z_FAR 1024.0f         /* ... and far_clip_distance (HYPOTHESIS: CE's default; the port's own far clip is shorter and is not the look) */
#define MPM_TRI_W 12.0f           /* layout px: the triangle (HYPOTHESIS: the bitmap's size is tag data) */
#define MPM_TRI_H 8.0f
#define MPM_TARGET_CONE 0.13083334f   /* rad, 7.5 degrees (game_engine.c:3022) */
#define MPM_TARGET_RANGE_SQ 400.0f    /* wu^2, 20 wu (:3023) */
#define MPM_TARGET_HOLD 15            /* ticks (:8331) */
#define MPM_TARGET_CHARS 11           /* the name's characters (:8341 target_name[12]) */
#define MPM_TARGET_ARGB 0xff75baffu   /* (0.459, 0.729, 1.0) (:3871-3873) */
#define MPM_TARGET_BASE 86            /* layout baseline: the message box y 74..89 of a 480 line view (:3880-3881), centred (:3883) */
#define MPM_NONE (-1)
#ifndef MPM_NAME_SAIRA_PX
#define MPM_NAME_SAIRA_PX 14     /* F-MP-SAIRA (Gouache 11-05): the names on Saira 14 px (cap 10, the Halo SMALL's cap; 11 px is too quiet across a map); 11 = Saira's small face */
#endif

typedef struct {
    const char *name;
    float feet[3];
    int8_t team;      /* the match's team (free for all: all one team, as OpenCE's player_new team 1, players.c:1258: names over everyone, no triangle) */
    uint8_t alive;    /* a body in the world */
} mpm_player_t;

/* The share of the triangle's height kept at this view depth (hud.c:938-946: the top is cropped by (1 - fade) / 2). */
static inline float mpm_tri_keep(float depth) {
    float f = 1.0f - (depth - MPM_Z_NEAR) * 100.0f * shz_invf(MPM_Z_FAR - MPM_Z_NEAR);
    f = f < 0.075f ? 0.075f : f > 1.0f ? 1.0f : f;
    return 1.0f - (1.0f - f) * 0.5f;
}

/* An ally's name alpha at this view depth (hud.c:1188-1189): whole to 15 wu, 0.4 from 51 wu. */
static inline float mpm_name_alpha(float depth) {
    const float a = 1.0f - (depth - 15.0f) * (1.0f / 60.0f);
    return a < 0.4f ? 0.4f : a > 1.0f ? 1.0f : a;
}

/* ---- the crosshair's name: the hold (game_engine.c:8325-8334), a game tick at a time ---- */
typedef struct { int8_t shown; uint8_t count; } mpm_target_t;
static inline void mpm_target_reset(mpm_target_t *t) { t->shown = MPM_NONE; t->count = 0; }
static inline void mpm_target_tick(mpm_target_t *t, int target) {
    if (t->shown != target) {
        if (t->count > 0) t->count--;
        if (t->count == 0) t->shown = (int8_t)target;
    } else if (t->count < MPM_TARGET_HOLD) t->count++;
}
static inline float mpm_target_alpha(const mpm_target_t *t) {   /* (h / 10)^1.9 / 2 for the 11 steps: a table (shz_powf's approximation is 5 % off at 1) */
    static const float a[11] = { 0.000000f, 0.006295f, 0.023492f, 0.050758f, 0.087677f, 0.133972f, 0.189434f, 0.253896f, 0.327221f, 0.409290f, 0.500000f };
    return a[t->count >= 10 ? 10 : t->count];
}

/* The cone's pick when the aim assist has none (game_engine.c:2979-3030): a living other player whose body is within 7.5 degrees of the view and nearer than 20 wu; the last one
 * that passes, as the OpenCE loop leaves it. `seen` is the caller's line of sight test (autoaim_compute_target, aim_assist.c:388), asked only of a player inside the cone. */
static inline int mpm_cone_pick(const float eye[3], const float fwd[3], const mpm_player_t *p, int count, int self, int (*seen)(void *user, int player), void *user) {
    int best = MPM_NONE;
    const float cos_cone = shz_cosf(MPM_TARGET_CONE);
    for (int i = 0; i < count; i++) {
        if (i == self || !p[i].alive) continue;
        const shz_vec3_t d = shz_vec3_init(p[i].feet[0] - eye[0], p[i].feet[1] - eye[1], p[i].feet[2] + MPM_HEAD * 0.5f - eye[2]);   /* the body's middle */
        const float dd = shz_vec3_dot(d, d);
        if (dd >= MPM_TARGET_RANGE_SQ || dd <= 0.0f) continue;
        const float along = shz_vec3_dot(d, shz_vec3_init(fwd[0], fwd[1], fwd[2]));
        if (along <= 0.0f || along * along < cos_cone * cos_cone * dd) continue;   /* outside the cone */
        if (seen && !seen(user, i)) continue;
        best = i;
    }
    return best;
}

/* The names' face: Saira while the match holds its pak (mw_dossier_text: 14 px is the ITEM face at its nominal 84 %, 11 px the SMALL face), else the Halo SMALL font. */
static inline mw_font_t mpm_name_font(int *pct) {
    if (MPM_NAME_SAIRA_PX == 14) return mw_saira14_or_small(pct);
    *pct = 100;
    return MW_FONT_SMALL;
}

/* ---- the frame's markers ---- */
typedef void (*mpm_tri_fn)(void *user, const float x[3], const float y[3], uint32_t argb);

/* The triangles and the allies' names of one frame, for the viewer `self`. team_argb: the triangle's colour per team (0 red, 1 blue). Returns the names drawn (at most 7). */
static inline int mpm_draw(const mw_sink_t *s, mpm_tri_fn tri, void *tri_user, const fft_view_t *v, const mpm_player_t *p, int count, int self,
                           int triangles, int names, const uint32_t team_argb[2], uint32_t name_argb) {
    int drawn = 0, pct;
    if (self < 0 || self >= count) return 0;
    const mw_font_t font = mpm_name_font(&pct);
    for (int i = 0; i < count; i++) {
        if (i == self || !p[i].alive || p[i].team != p[self].team) continue;   /* hud.c:978-980: a teammate with a body */
        const float over[3] = { p[i].feet[0], p[i].feet[1], p[i].feet[2] + MPM_HEAD + MPM_OVER };
        fft_point_t pt;
        if (!fft_project(v, over, &pt)) continue;
        float base = pt.y;
        if (triangles) {
            const float k = mpm_tri_keep(pt.depth), w = MPM_TRI_W * k * 0.5f, h = MPM_TRI_H * k;   /* the cropped top leaves a smaller triangle on the same tip */
            const float x[3] = { pt.x - w, pt.x + w, pt.x }, y[3] = { pt.y - h, pt.y - h, pt.y };
            tri(tri_user, x, y, team_argb[p[i].team & 1]);
            base -= MPM_TRI_H;   /* hud.c:1173: the name over the triangle (its registration point), then 2 px */
        }
        if (names && drawn < FFT_MAX_TAGS && p[i].name) {
            const int b = (int)(base + 0.5f) - 2, tw = s->width(s->user, font, p[i].name, pct);
            s->text(s->user, font, (int)(pt.x + 0.5f) - tw / 2, b, p[i].name, fft_argb(name_argb, mpm_name_alpha(pt.depth)), pct);
            drawn++;
        }
    }
    return drawn;
}

/* The crosshair's name: its first 11 characters, centred (game_engine.c:8339-8350). */
static inline void mpm_draw_target(const mw_sink_t *s, const mpm_target_t *t, const mpm_player_t *p, int count) {
    if (t->shown < 0 || t->shown >= count || !p[t->shown].name) return;
    const float a = mpm_target_alpha(t);
    if (a <= 0.0f) return;
    char name[MPM_TARGET_CHARS + 1];
    strncpy(name, p[t->shown].name, MPM_TARGET_CHARS);
    name[MPM_TARGET_CHARS] = 0;
    int pct;
    const mw_font_t font = mpm_name_font(&pct);
    const int w = s->width(s->user, font, name, pct);
    s->text(s->user, font, 320 - w / 2, MPM_TARGET_BASE, name, fft_argb(MPM_TARGET_ARGB, a), pct);
}

#endif
