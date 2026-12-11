#ifndef DYNFADE_H
#define DYNFADE_H
/* #260 F-DYN-LIGHT-FADE (2026-11-10, Parity's description, Lead's plan ruling): the placed lamps' share of a slow frame. Halo: DCE DEPARTURE (SH-4 frame
 * cost): OpenCE lights every wall and object in a lamp's radius (up to MAXIMUM_LIGHTS_PER_WINDOW 128, rasterizer/rasterizer.h:22, rasterizer_lights.c:747; an object takes the MAXIMUM_RENDERED_POINT_LIGHTS 2
 * brightest, render/render.h:22, object_lights.c:2022-2090); the port already keeps DYNLIGHT_FRAME_MAX 16 a frame and DYN_WORLD_BUDGET
 * BSP vertices (level.c). While the frame's own work runs over budget, one level k (1 .. DF_K_MIN) shrinks the three together, never cut:
 *  - each lamp's reach x k: its term colour x (1 - d^2 / r^2) is 0 AT the reach already, so a reach that moves a step a DF_DOWN_DWELL_S is a fade, no pop;
 *  - the frame's lamp count: DYNLIGHT_FRAME_MAX x k, brightest first (OpenCE's rule, dynlight_pick), the lamp at the edge weighted saturate(cap - rank): dimmed, never dropped
 *    in one frame;
 *  - the lit wall vertices: DYN_WORLD_BUDGET x k.
 * The signal is FRAME FAR's (framefar.h): the frame's own work, EMA FF_EMA_S, slow over FF_SLOW_MS for FF_DOWN_S, given back only with FF_BUDGET_MS - EMA > FF_MARGIN_MS
 * held FF_UP_S; its own controller, so it runs at every OBJECT DETAIL value (FRAME FAR's runs at DYNAMIC only) and independently of FRAME FAR's order (Lead).
 * The decisions move an integer level in steps of DF_STEP; the k the frame uses (cut) GLIDES to it every frame at one step a DF_DOWN_DWELL_S (Gouache 2026-11-10: no
 * tick at a pool's edge; the lamps are lit afresh every frame anyway, so the glide costs no relight). It lands on the target exactly: back at level 0, k is exactly 1,
 * so a frame that is fine draws byte for byte as before.
 * Exempt (level.c dyn_fade_apply): the port's own lights (DYNLIGHT_F_PORT_HELD: the swords, the Warthog headlights, the a50 actors' flashlights, the muzzle lights) and a
 * first person flashlight ligh; the player's flashlight, projectile and blast lights are not in the frame list at all. MAX (VIDEO_LIGHTING_LIGHTS_FULL) and the cutscenes
 * keep k 1 (a10 too since 2026-11-10 lift). Pure arithmetic, host tested (tests/dynfade_test.c); a zero struct is a reset one. */
#include <stdint.h>
#include <string.h>

#include "framefar.h"
#include "dce_mem.h"

#define DF_STEP 0.05f          /* k per step */
#define DF_LEVELS 10u          /* the floor: k = 1 - 10 x 0.05 = DF_K_MIN */
#define DF_K_MIN 0.5f          /* Lead 2026-11-10: 8 lamps, half reach, 750 wall vertices */
#define DF_DOWN_DWELL_S 0.25f  /* at most one step down this often (FF_DWELL_S): 1.0 -> 0.5 in 2.5 s of slow frames */
#define DF_UP_DWELL_S 1.0f     /* at most one step back this often, after FF_UP_S of headroom */
#define DF_LOAD_GRACE_S 8.0f   /* #496: no step in the first seconds of a level (the first frame primes dwell_s at minus this): the map-start frames are slow for the loads' sake (lazy uploads, cold caches), not for the lamps', and a lamp scale that dips and recovers there reads as the screen darkening and brightening. dwell_s is the only clock it needs: a zero struct stays a reset one, no field */
#define DF_BACKOFF 2.0f       /* #496: once a step back was followed by a step down (the lamps' return pushed the work over the line again: her "dark, bright, dark" every few seconds), a step back waits FF_UP_S x this of headroom (4 s x 2 = 8 s: the lamps are never down longer than that for it); a level start clears it (dynfade_reset) */
#define DF_BACKOFF_DECAY_S 30.0f   /* #496: DF_BACKOFF is forgotten after this many seconds of unbroken headroom (fast_s only runs while there is no slow frame, so no step down came), back to 0: a later slow spell is a fresh descent */

typedef struct {
    unsigned level;           /* 0 .. DF_LEVELS: the decision, k = 1 - level x DF_STEP */
    float cut;                 /* 1 - the k the frame uses: glides to level x DF_STEP (dynfade_step), 0 = k exactly 1 */
    int primed;
    float ema_ms, slow_s, fast_s, dwell_s;
    unsigned steps;            /* steps taken, either way (tests, rows) */
    int back;                  /* #496: 0 no step back yet, 1 the last step was one back, 2 a step back was followed by a step down (a cycle: the lamps' return slowed the frame again) */
} dynfade_t;

static inline void dynfade_reset(dynfade_t *d) { dce_memset(d, 0, sizeof(*d)); }

static inline float dynfade_k(const dynfade_t *d) { return 1.0f - d->cut; }

/* Once a frame: work_ms = the frame's own work, dt_s = its length. Returns +1 a step down (k smaller), -1 a step back, 0 none. Frames over FF_MAX_DT are skipped. */
static inline int dynfade_step(dynfade_t *d, float work_ms, float dt_s) {
    if (!(dt_s > 0.0f) || dt_s > FF_MAX_DT) return 0;
    const float target = (float)(int)d->level * DF_STEP, glide = dt_s * (DF_STEP / DF_DOWN_DWELL_S);   /* (int): a signed convert, no FPSCR switch on SH-4 */
    d->cut = d->cut + glide < target ? d->cut + glide : d->cut - glide > target ? d->cut - glide : target;   /* lands on the target exactly */
    if (!d->primed) { d->ema_ms = work_ms; d->primed = 1; d->dwell_s = -DF_LOAD_GRACE_S; }
    else { const float a = dt_s / FF_EMA_S; d->ema_ms += (work_ms - d->ema_ms) * (a > 1.0f ? 1.0f : a); }
    d->dwell_s += dt_s;
    if (d->ema_ms > FF_SLOW_MS) { d->slow_s += dt_s; d->fast_s = 0.0f; }
    else if (FF_BUDGET_MS - d->ema_ms > FF_MARGIN_MS) { d->fast_s += dt_s; d->slow_s = 0.0f; }
    else d->slow_s = d->fast_s = 0.0f;
    if (d->back == 2 && d->fast_s >= DF_BACKOFF_DECAY_S) d->back = 0;
    if (d->slow_s >= FF_DOWN_S && d->dwell_s >= DF_DOWN_DWELL_S && d->level < DF_LEVELS) {
        d->level++; d->dwell_s = 0.0f; d->steps++;
        if (d->back == 1) d->back = 2;
        return 1;
    }
    if (d->fast_s >= (d->back == 2 ? FF_UP_S * DF_BACKOFF : FF_UP_S) && d->dwell_s >= DF_UP_DWELL_S && d->level) {
        d->level--; d->dwell_s = 0.0f; d->steps++;
        if (!d->back) d->back = 1;
        return -1;
    }
    return 0;
}

/* The weight of the lamp at `rank` (0 = the brightest) of a frame that may keep `cap` lamps (cap = the frame cap x k less the exempt lights): 1 inside, the
 * fraction at the edge, 0 past it. */
static inline float dynfade_weight(float cap, int rank) {
    const float w = cap - (float)rank;
    return w >= 1.0f ? 1.0f : w > 0.0f ? w : 0.0f;
}

/* The wall vertex budget at the frame's k: `full` exactly when k is 1. */
static inline uint32_t dynfade_budget(const dynfade_t *d, uint32_t full) {
    return d->cut > 0.0f ? (uint32_t)((float)full * dynfade_k(d)) : full;
}
#endif
