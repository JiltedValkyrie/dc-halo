/* NAME TAGS and TYPING DOTS over the allies' heads in OUTPOST FIREFIGHT (Halo: DCE DEPARTURE, not OpenCE). Halo 2 shows its allies' and players' names over their heads in
 * multiplayer and marks friendly units in its campaign; Halo: CE draws no name over anyone (CE's multiplayer shows names only in the scoreboard and when the crosshair is on a friend). What
 * this adopts: Halo 2's idea of a name floating over a friend, as flat HUD text in the friend's armour colour with a drop shadow; what it adds: three animated dots while the friend is
 * typing or about to type (the chat's queue, src/firefight_chat.h ffc_bot_typing), which neither game has. Portable (no KOS): the projection, the visibility rule, the cap, the dot phase
 * and the drawing through the menu sink are host tested by tests/firefight_tags_test.c; level.c firefight_hud feeds it the camera, the allies and the chat.
 *
 * The projection is the 3D view's own (level.c screen_consts: x = cx + vx / vz * sx, y = cy - vy / vz * sy) converted to the HUD's layout space with the inverse of the transform hud_text uses
 * (hud.c text_draw: layout x -> 320 + (x - 320) * aspect, then * hud_scale_x + hud_off), so a tag sits over the head in 4:3, widescreen and 768 x 480 alike. SH4ZAM does the dot
 * products, the reciprocal and the root. Occlusion is NOT tested: a tag shows through a wall (Halo 2's name tags do too); a ray against the BSP per ally per frame (coll_trace) would cost
 * more than the tag is worth, and the distance fade (full to 18 wu, gone at 30) and the screen edge keep it quiet. */
#ifndef DCE_FIREFIGHT_TAGS_H
#define DCE_FIREFIGHT_TAGS_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "menu_widgets.h"

#define FFT_NEAR 0.25f          /* closer than this along the view: not drawn (behind the camera or inside it) */
#define FFT_FADE_FROM 18.0f     /* wu: full strength up to here, then a linear fade ... */
#define FFT_FAR 30.0f           /* ... to nothing here */
#define FFT_DOWNED_DIM 0.45f    /* a downed ally keeps a dim tag */
#define FFT_MAX_TAGS 7          /* the cap per frame: 4 bots + 3 others (the nearest when more qualify) */
#define FFT_DOT_PERIOD 0.25f    /* seconds one dot count lasts: '.', '..', '...' */
#define FFT_MARGIN 8            /* layout px: a tag whose anchor is nearer the screen edge is dropped */

/* The kind of body sets the height of the tag over the feet (world units: a Spartan's head is about 0.70 wu, a marine's a little lower). */
enum { FFT_BODY_SPARTAN, FFT_BODY_MARINE };
static inline float fft_head_height(int body) { return body == FFT_BODY_MARINE ? 0.80f : 0.88f; }

/* The camera as level.c has it (the render camera's position, right_axis / up_axis / fwd_axis, screen_consts) and the HUD's transform (hud.c). */
typedef struct {
    float cam[3], right[3], up[3], fwd[3];
    float scr_cx, scr_cy, scr_sx, scr_sy;            /* view -> screen, PVR pixels (level.c screen_consts) */
    float hud_scale, hud_scale_x, hud_off, aspect;   /* hud.c: layout -> screen */
} fft_view_t;

typedef struct { float x, y, depth, distance; } fft_point_t;

/* World point -> the HUD layout position (640 x 480 space) it appears at. 0 when it is behind the camera or nearer than FFT_NEAR along the view, else 1. */
static inline int fft_project(const fft_view_t *v, const float world[3], fft_point_t *out) {
    const shz_vec3_t d = shz_vec3_init(world[0] - v->cam[0], world[1] - v->cam[1], world[2] - v->cam[2]);
    const float vz = shz_vec3_dot(d, shz_vec3_init(v->fwd[0], v->fwd[1], v->fwd[2]));
    if (vz < FFT_NEAR) return 0;
    const float vx = shz_vec3_dot(d, shz_vec3_init(v->right[0], v->right[1], v->right[2]));
    const float vy = shz_vec3_dot(d, shz_vec3_init(v->up[0], v->up[1], v->up[2]));
    const float inv = shz_invf(vz);
    const float sx = v->scr_cx + vx * inv * v->scr_sx, sy = v->scr_cy - vy * inv * v->scr_sy;   /* PVR pixels */
    out->x = 320.0f + ((sx - v->hud_off) / v->hud_scale_x - 320.0f) / v->aspect;                  /* the inverse of hud.c text_draw's layout -> screen */
    out->y = sy / v->hud_scale;
    out->depth = vz;
    out->distance = shz_sqrtf(shz_vec3_dot(d, d));
    return 1;
}

/* The strength (0..1) a tag has at this distance: full to FFT_FADE_FROM, linear to nothing at FFT_FAR. */
static inline float fft_fade(float distance) {
    if (distance <= FFT_FADE_FROM) return 1.0f;
    if (distance >= FFT_FAR) return 0.0f;
    return 1.0f - (distance - FFT_FADE_FROM) * (1.0f / (FFT_FAR - FFT_FADE_FROM));
}
/* Whether a projected point is on the screen with a margin (layout space). */
static inline int fft_on_screen(const fft_point_t *p) { return p->x >= FFT_MARGIN && p->x <= 640 - FFT_MARGIN && p->y >= FFT_MARGIN && p->y <= 480 - FFT_MARGIN; }

/* ---- the typing dots: how many are lit at a time on the chat's clock; 0 dots is "not typing" and is the caller's (a tag whose ally is not typing has dots 0) ---- */
static inline int fft_dots(float clock) {
    if (clock < 0.0f) clock = 0.0f;
    return 1 + (int)(clock * (1.0f / FFT_DOT_PERIOD)) % 3;
}

/* ---- the tags of one frame ---- */
typedef struct {
    const char *name;        /* the tag text (REEF, KILN, QUILL, the player's TAG) */
    uint32_t argb;           /* the ally's armour colour */
    float feet[3];           /* the body's feet, world space */
    int body;                /* FFT_BODY_* */
    int downed;              /* downed: a dim tag */
    int typing;              /* typing or about to type: the dots */
} fft_ally_t;

typedef struct {
    int ally;                /* index into the input array */
    float x, y;              /* layout position of the tag's anchor (over the head) */
    float alpha;             /* 0..1 including the downed dim */
    int dots;                /* 0 none, else 1..3 lit */
    float distance;
} fft_tag_t;

/* Picks the tags to draw: in front, on screen, nearer than FFT_FAR; the nearest FFT_MAX_TAGS when more qualify, nearest first. Returns how many. A dead ally is not passed in. */
static inline int fft_collect(const fft_view_t *v, const fft_ally_t *allies, int count, float clock, fft_tag_t out[FFT_MAX_TAGS]) {
    int n = 0;
    for (int i = 0; i < count; i++) {
        const float head[3] = { allies[i].feet[0], allies[i].feet[1], allies[i].feet[2] + fft_head_height(allies[i].body) };
        fft_point_t p;
        if (!fft_project(v, head, &p) || p.distance >= FFT_FAR || !fft_on_screen(&p)) continue;
        const float alpha = fft_fade(p.distance) * (allies[i].downed ? FFT_DOWNED_DIM : 1.0f);
        if (alpha <= 0.0f) continue;
        const fft_tag_t t = { i, p.x, p.y, alpha, allies[i].typing ? fft_dots(clock) : 0, p.distance };
        int at = n;
        if (n == FFT_MAX_TAGS) {   /* full: the farthest held tag makes way for a nearer one */
            int far_i = 0;
            for (int k = 1; k < FFT_MAX_TAGS; k++) if (out[k].distance > out[far_i].distance) far_i = k;
            if (out[far_i].distance <= p.distance) continue;
            at = far_i;
        } else n++;
        out[at] = t;
    }
    for (int i = 1; i < n; i++) {   /* nearest first */
        const fft_tag_t key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].distance > key.distance) { out[j + 1] = out[j]; j--; }
        out[j + 1] = key;
    }
    return n;
}

/* ---- drawing through the menu sink: the name centred on the anchor, a drop shadow under it, the dots above it ---- */
static inline uint32_t fft_argb(uint32_t argb, float a) {
    const float k = (a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a) * (float)(argb >> 24);
    return (uint32_t)(k + 0.5f) << 24 | (argb & 0x00ffffffu);
}
#define FFT_DOT_SIZE 3
#define FFT_DOT_GAP 3
#define FFT_DOT_RISE 15   /* px above the tag's baseline */
static inline void fft_draw(const mw_sink_t *s, const fft_ally_t *allies, const fft_tag_t *tags, int count) {
    for (int i = 0; i < count; i++) {
        const fft_tag_t *t = &tags[i];
        const fft_ally_t *a = &allies[t->ally];
        const int w = s->width(s->user, MW_FONT_SMALL, a->name, 100);
        const int x = (int)(t->x + 0.5f) - w / 2, base = (int)(t->y + 0.5f);
        s->text(s->user, MW_FONT_SMALL, x + 1, base + 1, a->name, fft_argb(0xff000000u, t->alpha * 0.75f), 100);   /* the shadow */
        s->text(s->user, MW_FONT_SMALL, x, base, a->name, fft_argb(a->argb, t->alpha), 100);
        if (t->dots > 0) {
            const int span = 3 * FFT_DOT_SIZE + 2 * FFT_DOT_GAP, left = (int)(t->x + 0.5f) - span / 2;
            for (int d = 0; d < 3; d++) {   /* the lit ones bright, the rest faint: the count walks 1, 2, 3 */
                const int dx = left + d * (FFT_DOT_SIZE + FFT_DOT_GAP), dy = base - FFT_DOT_RISE;
                s->rect(s->user, dx + 1, dy + 1, FFT_DOT_SIZE, FFT_DOT_SIZE, fft_argb(0xff000000u, t->alpha * (d < t->dots ? 0.7f : 0.2f)));
                s->rect(s->user, dx, dy, FFT_DOT_SIZE, FFT_DOT_SIZE, fft_argb(a->argb, t->alpha * (d < t->dots ? 1.0f : 0.25f)));
            }
        }
    }
}

#endif
