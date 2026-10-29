#ifndef DYNDIST_H
#define DYNDIST_H
/* DYNAMIC DRAW DISTANCE controller (VIDEO > WORLD > DRAW DISTANCE = DYNAMIC; Halo: DCE DEPARTURE, user 2026-10-28).
 *
 * OpenCE has no draw distance that follows the frame time: render_object_list (render_objects.c) and the structure's PVS / per-cluster frustum
 * (structure_visibility.c) cull by visibility alone, and the Xbox always draws that set. The SH-4 pays per vertex, so the port shortens the far clip
 * by the DRAW DISTANCE slider; this controller moves that slider's effective value by itself so a busy scene stays under 33 ms (30 fps) and a quiet
 * one gets the range back. Pure arithmetic, no level state: level.c feeds it the frame's work time and reads the percent back.
 *
 * Behaviour (all times are real seconds, so 30 and 60 fps behave alike):
 *  - the percent starts at DYN_START_PCT and moves in 5% steps between DYN_FLOOR_PCT and DYN_MAX_PCT (the slider's range);
 *  - ms is smoothed (time constant DYN_EMA_S); above DYN_SLOW_MS for DYN_DOWN_S -> one step down; below DYN_FAST_MS for the up wait -> one step up;
 *    between the two is a dead band where nothing moves;
 *  - after a step down the next step up waits twice as long (up to DYN_UP_MAX_S), so a level that was too dear is not tried again every few seconds;
 *    DYN_CALM_S without a step down gives the short wait back;
 *  - a step changes the target; the shown percent walks to it at 5% per DYN_LERP_S, never jumping; the next step waits until it has arrived. */
#include <string.h>

#define DYN_START_PCT 90.0f
#define DYN_FLOOR_PCT 30.0f     /* the slider's lowest step (Performance's value): the 20% suggested is below anything the scenery tables and the fog were tuned for */
#define DYN_MAX_PCT 100.0f      /* never above the slider */
#define DYN_STEP_PCT 5.0f
#define DYN_SLOW_MS 33.0f       /* over this the frame misses 30 fps */
#define DYN_FAST_MS 29.0f       /* under this there is room for a step up (the dead band is 29-33 ms) */
#define DYN_EMA_S 0.35f
#define DYN_DOWN_S 0.5f         /* quick: half a second over */
#define DYN_UP_S 4.0f           /* slow: four seconds of headroom */
#define DYN_UP_MAX_S 16.0f
#define DYN_CALM_S 30.0f
#define DYN_LERP_S 0.75f        /* one 5% step takes this long to show */
#define DYN_MAX_DT 0.1f         /* a long frame (load, pause) counts as this much */

typedef struct {
    float pct;        /* shown, lerped */
    float target;     /* a multiple of 5 */
    float ema_ms;
    float slow_s, fast_s, calm_s;
    float up_need_s;  /* seconds of headroom the next step up needs */
    int primed;
} dyndist_t;

static inline void dyndist_reset(dyndist_t *d) {
    memset(d, 0, sizeof(*d));
    d->pct = d->target = DYN_START_PCT;
    d->up_need_s = DYN_UP_S;
}

/* One frame: work_ms = the frame's own work (the idle out to the frame cap and the overlay's cost left out), dt = the frame's real seconds. */
static inline void dyndist_update(dyndist_t *d, float work_ms, float dt) {
    if (dt <= 0.0f) return;
    if (dt > DYN_MAX_DT) dt = DYN_MAX_DT;
    if (!d->primed) { d->ema_ms = work_ms; d->primed = 1; }
    else { const float a = dt / DYN_EMA_S; d->ema_ms += (work_ms - d->ema_ms) * (a > 1.0f ? 1.0f : a); }
    /* the lerp: linear toward the target, never past it */
    const float rate = DYN_STEP_PCT / DYN_LERP_S * dt;
    if (d->pct < d->target) { d->pct += rate; if (d->pct > d->target) d->pct = d->target; }
    else if (d->pct > d->target) { d->pct -= rate; if (d->pct < d->target) d->pct = d->target; }
    d->calm_s += dt;
    if (d->calm_s >= DYN_CALM_S) d->up_need_s = DYN_UP_S;
    if (d->pct != d->target) { d->slow_s = d->fast_s = 0.0f; return; }   /* walking: the smoothed time is still catching up with the last step */
    if (d->ema_ms > DYN_SLOW_MS) { d->slow_s += dt; d->fast_s = 0.0f; }
    else if (d->ema_ms < DYN_FAST_MS) { d->fast_s += dt; d->slow_s = 0.0f; }
    else d->slow_s = d->fast_s = 0.0f;   /* the dead band */
    if (d->slow_s >= DYN_DOWN_S) {
        d->slow_s = 0.0f;
        if (d->target > DYN_FLOOR_PCT) {
            d->target -= DYN_STEP_PCT;
            d->calm_s = 0.0f;
            d->up_need_s = d->up_need_s * 2.0f > DYN_UP_MAX_S ? DYN_UP_MAX_S : d->up_need_s * 2.0f;
        }
    } else if (d->fast_s >= d->up_need_s) {
        d->fast_s = 0.0f;
        if (d->target < DYN_MAX_PCT) d->target += DYN_STEP_PCT;
    }
}
#endif
