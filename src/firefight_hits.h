/* HIT DIRECTION arrows for OUTPOST FIREFIGHT (Halo: DCE DEPARTURE from OpenCE's four fixed arrows). OpenCE shows where damage came from with four arrows at the middle of the screen's edges
 * (interface/hud_unit.c:628 hud_render_damage_indicators, drawn from interface/hud.c:1513; set in effects/player_effects.c:1282-1358: the attacker's position against the head in the camera's
 * frame, top / bottom when the vertical part is over 0.5, left / right when the attacker is beside or behind, nothing for an attacker in front; each shows while its tick count is under one
 * second, a new hit restarts it). That is what the campaign HUD (hud_layout.c hud_damage_hit / hud_damage_render) does. Her first playtest of OUTPOST FIREFIGHT: she could not tell where she was
 * being shot from, in a crowd of enemies that all shoot, from the front as well. So here each source gets ONE red arrow at its true bearing round the screen edge (front, back, every angle),
 * kept for 1.5 s (full for 1.0 s, then fading), up to four at a time, and the bearing follows the camera as it turns. The same in first and third person (the render camera's axes). The OpenCE
 * arrows are not drawn in this mode (level.c), so there are never two.
 * Portable (no KOS): the slots, the merge rule, the bearing and the shapes are host tested by tests/firefight_hits_test.c; level.c firefight_hits_draw draws the triangles. SH4ZAM does the
 * vector and angle math. */
#ifndef DCE_FIREFIGHT_HITS_H
#define DCE_FIREFIGHT_HITS_H

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define FHIT_MAX 4              /* arrows at once */
#define FHIT_HOLD_S 1.0f        /* full strength this long (OpenCE: one second) ... */
#define FHIT_LIFE_S 1.5f        /* ... then a fade to nothing at this age */
#define FHIT_MERGE_RAD 0.35f    /* about 20 degrees: a hit from this far round an existing arrow's bearing refreshes it (one arrow per source direction) */
#define FHIT_RX 262.0f          /* the ellipse the arrows ride on, in the 640 x 480 layout: half widths ... */
#define FHIT_RY 186.0f          /* ... and half height (inside the TV's safe area) */
#define FHIT_TIP 20.0f          /* the arrow: tip this far out from its centre, the base 9 back and 13 to each side */
#define FHIT_BACK 9.0f
#define FHIT_SIDE 13.0f
#define FHIT_RED 0xffff3a28u

typedef struct {
    float pos[3];               /* where the shot came from (world) */
    float world_angle;          /* atan2 of the source round the player when it hit, the merge key */
    float age;                  /* seconds since the last hit from this direction */
    uint8_t used;
} fhit_slot_t;
typedef struct { fhit_slot_t s[FHIT_MAX]; } fhit_t;

static inline void fhit_reset(fhit_t *h) { dce_memset(h, 0, sizeof(*h)); }

static inline float fhit_angle_diff(float a, float b) {
    float d = a - b;
    while (d > 3.14159265f) d -= 6.28318531f;
    while (d < -3.14159265f) d += 6.28318531f;
    return shz_fabsf(d);
}

/* A hit on the player from `source` (the actor's position; a source at the player's own feet, a fall or a script, has no direction and shows nothing). Returns 1 when an arrow was set or
 * refreshed. A hit from near the bearing of a live arrow refreshes it; else a free slot; else the oldest is replaced. */
static inline int fhit_add(fhit_t *h, const float source[3], const float player[3]) {
    const float dx = source[0] - player[0], dy = source[1] - player[1];
    if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) < 0.0004f) return 0;   /* on top of the player: no bearing */
    const float angle = shz_atan2f(dy, dx);
    int pick = -1;
    for (int i = 0; i < FHIT_MAX; i++)
        if (h->s[i].used && h->s[i].age < FHIT_LIFE_S && fhit_angle_diff(h->s[i].world_angle, angle) < FHIT_MERGE_RAD) { pick = i; break; }
    if (pick < 0) for (int i = 0; i < FHIT_MAX; i++) if (!h->s[i].used || h->s[i].age >= FHIT_LIFE_S) { pick = i; break; }
    if (pick < 0) {
        pick = 0;
        for (int i = 1; i < FHIT_MAX; i++) if (h->s[i].age > h->s[pick].age) pick = i;
    }
    fhit_slot_t *s = &h->s[pick];
    dce_memcpy(s->pos, source, sizeof(s->pos));
    s->world_angle = angle;
    s->age = 0.0f;
    s->used = 1;
    return 1;
}

static inline void fhit_tick(fhit_t *h, float dt) {
    for (int i = 0; i < FHIT_MAX; i++) {
        if (!h->s[i].used) continue;
        h->s[i].age += dt;
        if (h->s[i].age >= FHIT_LIFE_S) h->s[i].used = 0;
    }
}

/* strength 0..1 of an arrow of this age */
static inline float fhit_alpha(float age) {
    if (age <= FHIT_HOLD_S) return 1.0f;
    if (age >= FHIT_LIFE_S) return 0.0f;
    return 1.0f - (age - FHIT_HOLD_S) * (1.0f / (FHIT_LIFE_S - FHIT_HOLD_S));
}

typedef struct {
    float x, y;                 /* the arrow's centre in layout space (640 x 480) */
    float dx, dy;               /* the unit direction it points: outward, towards the source */
    float alpha;
    float bearing;              /* radians from straight ahead, positive to the right */
} fhit_arrow_t;

/* The arrow at the screen edge that points at a world point, from the render camera (position, right and forward axes): the bearing and the place on the ellipse. 0 when the point is straight
 * above or below the camera (no horizontal direction). alpha is set to 1. */
static inline int fhit_edge_arrow(const float cam[3], const float right[3], const float fwd[3], const float pos[3], fhit_arrow_t *a) {
    const shz_vec3_t d = shz_vec3_init(pos[0] - cam[0], pos[1] - cam[1], pos[2] - cam[2]);
    const float r = shz_vec3_dot(d, shz_vec3_init(right[0], right[1], right[2]));
    const float f = shz_vec3_dot(d, shz_vec3_init(fwd[0], fwd[1], fwd[2]));
    if (shz_vec2_magnitude_sqr(shz_vec2_init(r, f)) < 1e-6f) return 0;
    const float bearing = shz_atan2f(r, f);
    const shz_sincos_t sc = shz_sincosf(bearing);
    a->bearing = bearing;
    a->x = 320.0f + sc.sin * FHIT_RX;
    a->y = 240.0f - sc.cos * FHIT_RY;
    const float ox = a->x - 320.0f, oy = a->y - 240.0f;   /* outward from the screen centre */
    const float inv = shz_inv_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(ox, oy)));
    a->dx = ox * inv; a->dy = oy * inv;
    a->alpha = 1.0f;
    return 1;
}

/* The arrows to draw this frame from the render camera (position, right and forward axes). Returns how many. A source straight above or below the camera (no horizontal part) is skipped. */
static inline int fhit_arrows(const fhit_t *h, const float cam[3], const float right[3], const float fwd[3], fhit_arrow_t out[FHIT_MAX]) {
    int n = 0;
    for (int i = 0; i < FHIT_MAX; i++) {
        const fhit_slot_t *s = &h->s[i];
        if (!s->used) continue;
        const float alpha = fhit_alpha(s->age);
        if (alpha <= 0.0f) continue;
        fhit_arrow_t *a = &out[n];
        if (!fhit_edge_arrow(cam, right, fwd, s->pos, a)) continue;
        a->alpha = alpha;
        n++;
    }
    return n;
}

/* The arrow as a triangle (tip, then the two base corners), grown by `grow` px all round for an outline. */
static inline void fhit_triangle(const fhit_arrow_t *a, float grow, float x[3], float y[3]) {
    const float px = -a->dy, py = a->dx;   /* perpendicular */
    x[0] = a->x + a->dx * (FHIT_TIP + grow * 1.5f);          y[0] = a->y + a->dy * (FHIT_TIP + grow * 1.5f);
    x[1] = a->x - a->dx * (FHIT_BACK + grow) + px * (FHIT_SIDE + grow);   y[1] = a->y - a->dy * (FHIT_BACK + grow) + py * (FHIT_SIDE + grow);
    x[2] = a->x - a->dx * (FHIT_BACK + grow) - px * (FHIT_SIDE + grow);   y[2] = a->y - a->dy * (FHIT_BACK + grow) - py * (FHIT_SIDE + grow);
}

/* an ARGB colour at `a` times its own opacity */
static inline uint32_t fhit_argb(uint32_t argb, float a) {
    const float k = shz_saturatef(a) * (float)(argb >> 24);
    return (uint32_t)(k + 0.5f) << 24 | (argb & 0x00ffffffu);
}

#endif
