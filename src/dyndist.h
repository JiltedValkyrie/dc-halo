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
 *    between the two is a dead band where nothing moves and the up wait is kept, not reset (F-DYNAMIC-RECOVERY: at 29 ms and a reset, a scene at 30 ms stayed down for good);
 *  - after a step down the next step up waits twice as long (up to DYN_UP_MAX_S), so a level that was too dear is not tried again every few seconds;
 *    DYN_CALM_S without a step down gives the short wait back;
 *  - a step changes the target; the shown percent walks to it at 5% per DYN_LERP_S, never jumping; the next step waits until it has arrived.
 *
 * ONE frame budget, three stages (her requests B/C/D, 2026-10-29; Halo: DCE DEPARTURE, design in the change description of perf-B):
 *  S1 enemy / ally LOD = level.c FRAME FAR (OBJECT DETAIL DYNAMIC). It keeps its own controller (framefar.h: one character a step, the arms last); level.c
 *     reports `saturated` (every character in view far, and the arms low or not drawn). It may give characters back only while S2 and S3 are at their top
 *     (dyndist_s1_may_recover), so the three never pull against each other.
 *  S2 draw distance (DRAW DISTANCE DYNAMIC): steps down only after S1 has been saturated for DYN_DOWN_S (or S1 is off). Floor DYN_FLOOR_PCT on foot,
 *     DYN_VEHICLE_FLOOR_PCT in any seat of a vehicle (a target under it walks up, no instant jump). Underground (level.c's per-map cave latch) the top is
 *     capped at DYN_PIN_PCT and S2 steps below it from the frame time as anywhere else (her release ask 2026-11-01; it was a fixed pin).
 *  S3 OFF since 2026-11-01 (DYN_S3_ENABLE 0, Lead's ruling, tracker F-DYNAMIC-RECOVERY: blur reported, work_ms counts AI and collision while S3 cuts render only, no ms proved). When on:
 *  S3 detail-map distance (rides on DRAW DISTANCE DYNAMIC, no menu value of its own): steps only when S2 is at its floor or pinned; walks down the DETAIL
 *     DISTANCE table from the chosen value to index DYN_DETAIL_MIN_IDX (6 wu), never to 0 (OFF: detail textures are uploaded at load only when the
 *     distance is above 0, so 0 would leave nothing to bring back). Its live distance walks DYN_DETAIL_WU_S wu a second, so the fade edge slides.
 *     First-person hand detail (the armour second pass, level.c draw_hero_detail; her ruling 2026-10-29) is the first thing S1 sheds and the last it gives back:
 *     it is drawn only while !dyndist_s1_active(). level.c reports `shed` (S1 has taken a step down: hand detail, a character far, or the arms low) with
 *     dyndist_s1_shed; S1 is active only while OBJECT DETAIL DYNAMIC runs (s1_on), so a fixed setting never drops it. level.c reports shed only in campaign
 *     play (frame_far_hands_live: not FIREFIGHT / OUTPOST, paused, a cutscene or the gallery), so it is cleared there. dyndist_s1_active has NO hysteresis
 *     of its own (a plain AND of two inputs): the hysteresis is framefar.h's (0.25 s over FF_SLOW_MS before a drop, FF_DWELL_S between steps, FF_UP_S..
 *     FF_UP_MAX_S of headroom before a restore with the FF_BACKOFF_S doubling and FF_CALM_S reset) plus dyndist_s1_may_recover (no S1 restore until S2 and
 *     S3 are back at their top). The hands' step 0 is one of those steps, the first down and the last up, so it inherits all of it.
 *  Down: S1 -> S2 -> S3. Up: S3 -> S2 -> S1. One EMA and one slow / fast timer for all (the dead band, back-off and lerp waits above).
 * TWO MODES (HALOCFG v43, her picks 2026-11-02; dyndist_mode, after dyndist_set_ceiling): DRAW DISTANCE DYNAMIC = 50-90 % at the speeds above; DYNAMIC (STRONG) (the v39-42
 * DYNAMIC) = 30-90 %, a step down after DYN_STRONG_DOWN_S and DYN_STRONG_LERP_S a 5 % step (twice as fast). Both cap the top at DYN_MODE_TOP_PCT; dyndist_reset alone keeps the
 * v42 rule (30 % floor, the ceiling as top) for the tests that drive it bare.
 * Constraint: SH-4 vertex and PVR fill cost per frame. Adaptation: one budget controller over port-only knobs. Remaining difference: OpenCE draws the full PVS,
 * picks LOD by size on screen (models.c:1059-1064) and detail maps by mip; none of the three stages has an OpenCE equivalent. */
#include <string.h>

#define DYN_START_PCT 90.0f
#define DYN_FLOOR_PCT 30.0f     /* the slider's lowest step (Performance's value): the 20% suggested is below anything the scenery tables and the fog were tuned for */
#define DYN_MAX_PCT 100.0f      /* never above the slider */
#define DYN_STEP_PCT 5.0f
#define DYN_SLOW_MS 33.0f       /* over this the frame misses 30 fps */
#define DYN_FAST_MS 31.0f       /* under this there is room for a step up (the dead band is 31-33 ms) */
#define DYN_EMA_S 0.35f
#define DYN_DOWN_S 0.5f         /* quick: half a second over */
#define DYN_UP_S 4.0f           /* slow: four seconds of headroom */
#define DYN_UP_MAX_S 16.0f
#define DYN_CALM_S 30.0f
#define DYN_LERP_S 0.75f        /* one 5% step takes this long to show */
#define DYN_MAX_DT 0.1f         /* a long frame (load, pause) counts as this much */
#define DYN_VEHICLE_FLOOR_PCT 50.0f   /* in a vehicle the world comes at you fast: never under half (her request C) */
#define DYN_PIN_PCT 90.0f       /* underground (her request D): the cap; since her release ask (2026-11-01) S2 steps below it from the frame time */
#define DYN_DETAIL_MIN_IDX 2    /* S3's lowest DETAIL DISTANCE index: 6 wu (18 m; her ask 2026-11-01, was 3 wu / 9 m at index 1), never 0 (OFF) */
#define DYN_DETAIL_WU_S 4.0f    /* S3's live distance walks 1 wu per 0.25 s */
#ifndef DYN_S3_ENABLE
#define DYN_S3_ENABLE 0         /* tests/dyndist_test.c builds it with 1 */
#endif
#define DYN_MODE_TOP_PCT 90.0f  /* both menu modes (v43): never above 90 % */
#define DYN_MILD_FLOOR_PCT 50.0f   /* DYNAMIC: 50-90 % */
#define DYN_STRONG_DOWN_S 0.25f   /* DYNAMIC (STRONG): reacts twice as fast */
#define DYN_STRONG_LERP_S 0.375f  /* and walks twice as fast */

typedef struct {
    float max_pct;    /* this map's ceiling (dyndist_set_ceiling), DYN_MAX_PCT by default: DYNAMIC starts at min(DYN_START_PCT, it) and never rises above max(it, the floor) */
    float floor_pct, down_s, lerp_s;   /* the mode (dyndist_mode): the foot floor, seconds over budget before a step down, seconds a 5 % step takes to show */
    float pct;        /* shown, lerped */
    float target;     /* a multiple of 5 */
    float ema_ms;
    float slow_s, fast_s, calm_s;
    float up_need_s;  /* seconds of headroom the next step up needs */
    int primed;
    /* stage inputs, set each frame by dyndist_stages */
    int s1_on, s1_sat;  /* S1 (FRAME FAR) runs / is saturated this frame */
    int vehicle, pinned;
    float s1_sat_s;     /* seconds S1 has been saturated without a break */
    int s1_shed;        /* S1 has shed something (set by dyndist_s1_shed) */
    /* S3: the DETAIL DISTANCE table, the chosen index, the stepped index and the live (lerped) distance; detail_on 0 = S3 absent */
    const float *detail_table;
    int detail_on, detail_menu, detail_idx;
    float detail;
} dyndist_t;

static inline void dyndist_reset(dyndist_t *d) {
    memset(d, 0, sizeof(*d));
    d->max_pct = DYN_MAX_PCT;
    d->pct = d->target = DYN_START_PCT;
    d->up_need_s = DYN_UP_S;
    d->floor_pct = DYN_FLOOR_PCT; d->down_s = DYN_DOWN_S; d->lerp_s = DYN_LERP_S;
}

/* The menu's mode (v43): strong = DYNAMIC (STRONG) 30-90 %, twice as fast; else DYNAMIC 50-90 %. Call after dyndist_set_ceiling (it caps the ceiling at DYN_MODE_TOP_PCT). */
static inline void dyndist_mode(dyndist_t *d, int strong) {
    d->floor_pct = strong ? DYN_FLOOR_PCT : DYN_MILD_FLOOR_PCT;
    d->down_s = strong ? DYN_STRONG_DOWN_S : DYN_DOWN_S;
    d->lerp_s = strong ? DYN_STRONG_LERP_S : DYN_LERP_S;
    if (d->max_pct > DYN_MODE_TOP_PCT) d->max_pct = DYN_MODE_TOP_PCT;
    if (d->pct > d->max_pct) d->pct = d->target = d->max_pct;
    if (d->pct < d->floor_pct) d->pct = d->target = d->floor_pct;   /* a ceiling under the floor: the floor wins */
}

/* PER-MAP CEILING (her approval 2026-10-29; Halo: DCE DEPARTURE, OpenCE has no cap): a heavy open map (a50's exterior) starts and tops out below the global 90 % / 100 %, from
 * the replayed submitted-vertex counts (level.c dd_map_ceiling, docs/PERF_NOTES.md). Applies only while DYNAMIC drives; a fixed slider value is untouched. A ceiling under the
 * floor in force (30 % on foot, 50 % in a vehicle) is raised to that floor: the floor wins. Underground the top is the lower of this and DYN_PIN_PCT. Call after dyndist_reset. */
static inline void dyndist_set_ceiling(dyndist_t *d, float pct) {
    if (pct > DYN_MAX_PCT) pct = DYN_MAX_PCT;
    if (pct < DYN_FLOOR_PCT) pct = DYN_FLOOR_PCT;
    d->max_pct = pct;
    d->pct = d->target = pct < DYN_START_PCT ? pct : DYN_START_PCT;
}

/* The top of S2 this frame: the ceiling, or the floor in force when that is higher. */
static inline float dyndist_floor(const dyndist_t *d) { return d->vehicle && d->floor_pct < DYN_VEHICLE_FLOOR_PCT ? DYN_VEHICLE_FLOOR_PCT : d->floor_pct; }

static inline float dyndist_top(const dyndist_t *d) {
    const float f = dyndist_floor(d);
    const float top = d->max_pct > f ? d->max_pct : f;
    return d->pinned && top > DYN_PIN_PCT ? DYN_PIN_PCT : top;   /* underground: capped at DYN_PIN_PCT, S2 still walks below it (her release ask: DYNAMIC acts in the a30 basement) */
}

/* S3 setup: table = the DETAIL DISTANCE values (index 0 = OFF), menu = the chosen index. A choice at or under DYN_DETAIL_MIN_IDX leaves S3 out. */
static inline void dyndist_detail(dyndist_t *d, const float *table, int menu) {
    d->detail_table = table;
    d->detail_menu = d->detail_idx = menu;
    d->detail = table ? table[menu] : 0.0f;
    d->detail_on = DYN_S3_ENABLE && table && menu > DYN_DETAIL_MIN_IDX;
}

/* The frame's stage inputs: S1 present (OBJECT DETAIL DYNAMIC) and saturated, the player in any vehicle seat, the underground latch. */
static inline void dyndist_stages(dyndist_t *d, int s1_on, int s1_sat, int vehicle, int pinned) {
    d->s1_on = s1_on; d->s1_sat = s1_sat; d->vehicle = vehicle; d->pinned = pinned;
}

/* level.c's FRAME FAR reports whether S1 has taken any step down (hand detail first, then characters, the arms last). */
static inline void dyndist_s1_shed(dyndist_t *d, int shed) { d->s1_shed = shed; }

/* 1 while S1 is shedding: the FP hands' armour detail pass is skipped, and drawn again only after S1's last step back (with S1 recovery). */
static inline int dyndist_s1_active(const dyndist_t *d) { return d->s1_on && d->s1_shed; }

/* 1: S1 may give a character (or the arms) back: S2 at its top (or pinned) and S3 at the chosen distance (or absent). */
static inline int dyndist_s1_may_recover(const dyndist_t *d) {
    const int s2_top = (d->target >= dyndist_top(d) && d->pct >= dyndist_top(d));
    const int s3_top = !d->detail_on || (d->detail_idx == d->detail_menu && d->detail == d->detail_table[d->detail_menu]);
    return s2_top && s3_top;
}

/* One frame: work_ms = the frame's own work (the idle out to the frame cap and the overlay's cost left out), dt = the frame's real seconds. */
static inline void dyndist_update(dyndist_t *d, float work_ms, float dt) {
    if (dt <= 0.0f) return;
    if (dt > DYN_MAX_DT) dt = DYN_MAX_DT;
    if (!d->primed) { d->ema_ms = work_ms; d->primed = 1; }
    else { const float a = dt / DYN_EMA_S; d->ema_ms += (work_ms - d->ema_ms) * (a > 1.0f ? 1.0f : a); }
    const float floor_pct = dyndist_floor(d);
    if (d->target > dyndist_top(d)) d->target = dyndist_top(d);   /* underground: down to the cap at once */
    if (d->target < floor_pct) d->target = floor_pct;   /* boarded under the vehicle floor: walk up to it */
    /* the lerp: linear toward the target, never past it */
    const float rate = DYN_STEP_PCT / d->lerp_s * dt;
    if (d->pct < d->target) { d->pct += rate; if (d->pct > d->target) d->pct = d->target; }
    else if (d->pct > d->target) { d->pct -= rate; if (d->pct < d->target) d->pct = d->target; }
    float detail_to = d->detail;   /* S3's lerp, the same way */
    if (d->detail_on) {
        detail_to = d->detail_table[d->detail_idx];
        const float wr = DYN_DETAIL_WU_S * dt;
        if (d->detail < detail_to) { d->detail += wr; if (d->detail > detail_to) d->detail = detail_to; }
        else if (d->detail > detail_to) { d->detail -= wr; if (d->detail < detail_to) d->detail = detail_to; }
    }
    if (!d->s1_on || d->s1_sat) d->s1_sat_s += dt; else d->s1_sat_s = 0.0f;
    d->calm_s += dt;
    if (d->calm_s >= DYN_CALM_S) d->up_need_s = DYN_UP_S;
    if (d->pct != d->target || d->detail != detail_to) { d->slow_s = d->fast_s = 0.0f; return; }   /* walking: the smoothed time is still catching up with the last step */
    if (d->ema_ms > DYN_SLOW_MS) { d->slow_s += dt; d->fast_s = 0.0f; }
    else if (d->ema_ms < DYN_FAST_MS) { d->fast_s += dt; d->slow_s = 0.0f; }
    else d->slow_s = 0.0f;   /* the dead band: holds, the up wait keeps what it has */
    if (d->slow_s >= d->down_s) {
        d->slow_s = 0.0f;
        int stepped = 0;
        if (!d->s1_on || d->s1_sat_s >= d->down_s) {   /* S1 first: S2 / S3 wait until it has had half a second saturated */
            if (d->target > floor_pct) { d->target -= DYN_STEP_PCT; stepped = 1; }           /* S2 */
            else if (d->detail_on && d->detail_idx > DYN_DETAIL_MIN_IDX) { d->detail_idx--; stepped = 1; }  /* S3: S2 at its floor or pinned */
        }
        if (stepped) {
            d->calm_s = 0.0f;
            d->up_need_s = d->up_need_s * 2.0f > DYN_UP_MAX_S ? DYN_UP_MAX_S : d->up_need_s * 2.0f;
        }
    } else if (d->fast_s >= d->up_need_s) {
        d->fast_s = 0.0f;
        if (d->detail_on && d->detail_idx < d->detail_menu) d->detail_idx++;   /* S3 back first */
        else if (d->target < dyndist_top(d)) d->target += DYN_STEP_PCT;   /* then S2; at the top S1 recovers (dyndist_s1_may_recover) */
    }
}

/* CUTSCENE DYNAMIC (#337, Lead 2026-11-14; DEPARTURE: OpenCE has no dynamic detail in a cinematic, perf / Dreamcast limit): one step at a CAMERA CUT only, never
 * mid-shot (the cut hides it). At a cut, the smoothed frame time (S2's, DYN_EMA_S) over DYN_SLOW_MS: pct down DYN_CINE_STEP_PCT, never under the scene's floor
 * (DYN_CINE_FLOOR_PCT in-level, DYN_CINE_BAKED_FLOOR_PCT baked; nor under a start already lower); under DYN_CINE_UP_MS: a step back up, never over the start. An in-level cinematic: pct scales the far clip (level.c
 * dd_cine_frame); a baked scene: its extras' far-mesh switch (focal x pct, so OpenCE's pixel cutoff x 1 / pct, render_objects.c:456-471). Each scene from
 * the top, never saved. */
#define DYN_CINE_STEP_PCT 10.0f
#define DYN_CINE_FLOOR_PCT 70.0f        /* in-level: the far clip (no mesh changes) */
#define DYN_CINE_BAKED_FLOOR_PCT 80.0f  /* baked: the extras' far mesh, cutoff x 1.25 at most (Gouache 2026-11-14: at 70 % the far mesh reaches marines close enough to read hands and helmet edge) */
#define DYN_CINE_UP_MS 27.0f   /* back up only with room for the step (about 10 % of 30 ms): no flip at every cut */
typedef struct { float pct, top, floor_pct, ema_ms; int primed; unsigned cuts; } dyncine_t;

static inline void dyncine_start(dyncine_t *c, float pct, float floor_pct, float ema_ms, int primed) {
    c->pct = c->top = pct;
    c->floor_pct = pct < floor_pct ? pct : floor_pct;
    c->ema_ms = ema_ms; c->primed = primed; c->cuts = 0;
}

/* Every scene frame: the smoothed time only, nothing steps. */
static inline void dyncine_frame(dyncine_t *c, float work_ms, float dt) {
    if (dt <= 0.0f) return;
    if (dt > DYN_MAX_DT) dt = DYN_MAX_DT;
    if (!c->primed) { c->ema_ms = work_ms; c->primed = 1; return; }
    const float a = dt / DYN_EMA_S;
    c->ema_ms += (work_ms - c->ema_ms) * (a > 1.0f ? 1.0f : a);
}

/* An in-level scene's floor at a cut: min(start, DYN_CINE_FLOOR_PCT), lifted to `need` (the pct that keeps its farthest scripted actor inside), never over the start;
 * pct under it goes up at once. 1 when pct moved. */
static inline int dyncine_floor(dyncine_t *c, float need) {
    float f = c->top < DYN_CINE_FLOOR_PCT ? c->top : DYN_CINE_FLOOR_PCT;
    if (need > f) f = need;
    if (f > c->top) f = c->top;
    c->floor_pct = f;
    if (c->pct >= f) return 0;
    c->pct = f;
    return 1;
}

/* A camera cut: 1 when pct moved. */
static inline int dyncine_cut(dyncine_t *c) {
    c->cuts++;
    if (!c->primed) return 0;
    if (c->ema_ms > DYN_SLOW_MS && c->pct > c->floor_pct) { c->pct -= DYN_CINE_STEP_PCT; if (c->pct < c->floor_pct) c->pct = c->floor_pct; return 1; }
    if (c->ema_ms < DYN_CINE_UP_MS && c->pct < c->top) { c->pct += DYN_CINE_STEP_PCT; if (c->pct > c->top) c->pct = c->top; return 1; }
    return 0;
}

/* A baked scene's extra, the only placement its step reaches: a scene actor that is no movie star, does not speak, is no hero (the Chief, Cortana, Johnson: the
 * caller folds them into `hero`) and is not the camera's focus. */
static inline int dyncine_extra(int scene_actor, int movie_star, int non_speaking, int hero, int focus) {
    return scene_actor && !movie_star && non_speaking && !hero && !focus;
}
#endif
