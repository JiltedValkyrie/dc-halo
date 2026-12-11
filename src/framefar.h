#ifndef FRAMEFAR_H
#define FRAMEFAR_H
/* FRAME FAR controller (VIDEO > OBJECTS > OBJECT DETAIL = DYNAMIC; Halo: DCE DEPARTURE, 2026-10-28; this rule perf-T 2026-10-29).
 *
 * OpenCE picks a character's geometry by its size on screen (models.c:1059-1064, lod_far) and nothing else; that pick stays the base here. This
 * controller only turns a character OpenCE draws NEAR into its FAR geometry while the frame's own work runs over budget. Pure arithmetic, no level
 * state: level.c notes the characters it drew near last frame (character key, distance, restore cost), feeds the frame's work time once a frame and asks
 * framefar_in() per character.
 *
 * Constraint: SH-4 vertex cost (about 1.75 us a model vertex): a50's crowds miss 30 fps with every character near. The first rule (34 / 30 ms of wall time
 * between two opaque passes, two more far a slow frame, re-ranked and clamped to the characters seen every frame) popped characters and the arms
 * constantly: at 30 CAP the wall time is 33.37 ms plus the change in AI / gameplay work, so a 0.63 ms rise counted as slow with no missed vblank, and the
 * re-rank swapped meshes between characters (perf-T census). Adaptation, every step a change must not cost more than it saves:
 *  - input = the frame's own work (level.c: last_total less the vblank idle and the overlay, as dd_frame), EMA FF_EMA_S, frames over 100 ms skipped;
 *  - step 0 (2026-10-29; idle since 2026-12-07: the hands' pass is gone, level.c passes hands_drawn 0, F-FP-ARMS-NO-DETAIL): the first slow decision sheds the first person hands' armour detail pass (hands_shed; level.c draw_hero_detail is
 *    skipped while dyndist_s1_active) before any character goes far; it is the first thing S1 sheds and the LAST it gives back (after every character
 *    and the arms), under the same headroom rule with its own cost FF_HANDS_COST_US; only while that pass is drawn (hands_drawn: ARMOUR DETAIL off, arms
 *    hidden in a vehicle / zoomed / FIREFIGHT's third person, or no detail map = nothing to shed, so no step 0, no dwell, no restore step, and sat does
 *    not wait on it);
 *  - down: EMA over FF_SLOW_MS for FF_DOWN_S -> the hand detail first, then ONE character far a step (the furthest drawn near), FF_DWELL_S between two
 *    steps; the arms last;
 *  - up: ONE back (the arms first, else the nearest far one in view, the hand detail only once the far set is empty and the arms are back) only while
 *    budget - EMA > its own restore cost + FF_MARGIN_MS, held FF_UP_S
 *    (doubled up to FF_UP_MAX_S when a drop follows a restore within FF_BACKOFF_S, back to FF_UP_S after FF_CALM_S without a drop), and the gate
 *    level.c passes (dyndist_s1_may_recover with DRAW DISTANCE DYNAMIC);
 *  - the far set is sticky by a stable character key (level.c frame_far_key: a static placement's index, a live actor's id, a body's actor id and
 *    corpse slot): a character stays far while out of view (no clamp to the ones seen) and leaves the set only by a restore, after FF_PRUNE_S unseen
 *    (invisible), or when level.c drops its key (framefar_forget: the actor's row was reused; framefar_keep_listed: the actor or body is gone). No
 *    re-rank: a character never takes another's far state. level.c resets the whole controller at every placement rebuild (level load, BSP switch);
 *    a zero struct is also safe (framefar_step primes the timers on first use).
 * Remaining difference: OpenCE never draws a character that is big on screen at its far geometry; here up to FF_MAX can, and the set changes one
 * character at a time, at most once every FF_DWELL_S. Trade-off: the rule holds near characters until the work EMA passes FF_SLOW_MS and restores only
 * with FF_MARGIN_MS spare, so it misses slightly more vblanks than the old rule (tests/framefar_test.c replay: about 1-2% of frames, 18 and 33 of 1800 with step 0 first,
 * against 0 and 2) in exchange for 10x fewer near/far flips (the a50 pops). */
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define FF_MAX 64u
#define FF_EMA_S 0.35f
#define FF_SLOW_MS 31.0f       /* EMA over this: a step down (the frame cap's 33.37 ms less the jitter of AI work) */
#define FF_BUDGET_MS 30.0f     /* headroom = FF_BUDGET_MS - EMA */
#define FF_MARGIN_MS 1.5f      /* a restore needs headroom > its cost + this */
#define FF_DOWN_S 0.25f
#define FF_DWELL_S 0.25f       /* at least this between two steps, either way */
#define FF_UP_S 4.0f
#define FF_UP_MAX_S 16.0f
#define FF_BACKOFF_S 8.0f      /* a drop this soon after a restore: the restore failed, wait twice as long next time */
#define FF_CALM_S 30.0f
#define FF_PRUNE_S 5.0f
#define FF_MAX_DT 0.1f         /* a longer frame (load, hitch) is not the scene's cost: skipped */
#define FF_US_PER_VERT 1.75f   /* SH-4 model vertex (transform, light, submit): the restore cost per near-minus-far vertex */
/* Step 0's restore cost, a MODEL number: the hands' armour detail pass is about FF_HANDS_TRIS triangles a frame (the lead's figure, 2026-10-29), costed as
 * FF_HANDS_TRIS x FF_US_PER_VERT (about 1.7 ms). The draw side (level.c draw_hero_detail, the propstrees pass) owns the real number; change it here with it. */
#define FF_HANDS_TRIS 990u
#define FF_HANDS_COST_US ((unsigned)((float)FF_HANDS_TRIS * FF_US_PER_VERT))

typedef struct { uint16_t id, cost_us; float unseen_s; } framefar_entry_t;   /* the far set, sorted by id */
typedef struct { uint16_t id, cost_us; float d2; } framefar_seen_t;          /* last frame's near-or-far-by-us characters */

typedef struct {
    int ready;               /* 0: a zero struct; framefar_step primes the timers as framefar_reset does (a static never reset stays safe) */
    float ema_ms;
    int primed;
    float slow_s, fast_s, dwell_s, need_s, since_up_s, calm_s;
    framefar_entry_t far[FF_MAX];
    unsigned n;
    framefar_seen_t seen[FF_MAX];
    unsigned seen_n;
    int hands_shed;          /* step 0: the first person hands' armour detail pass is shed (the first drop, the last back) */
    int arms_low;            /* the first person arms at Halo's low hands (the last drop, the first back) */
    unsigned arms_cost_us;   /* their restore cost, set by level.c */
    int sat;                 /* nothing left to drop: the hand detail shed or its pass not drawn, no near character in view, the arms low or not drawn (S1 saturated, dyndist.h) */
    unsigned flips;          /* steps taken (hand detail + characters + arms), for tests and the VERBOSE row */
} framefar_t;

static inline void framefar_prime(framefar_t *f) {   /* the timers framefar_reset sets: restores need FF_UP_S, no back-off pending */
    f->need_s = FF_UP_S;
    f->dwell_s = FF_DWELL_S;
    f->since_up_s = FF_BACKOFF_S;
    f->ready = 1;
}
static inline void framefar_reset(framefar_t *f) {
    dce_memset(f, 0, sizeof(*f));
    framefar_prime(f);
}

static inline int framefar_find(const framefar_t *f, unsigned id) {   /* index in the far set, -1 none (binary search) */
    int lo = 0, hi = (int)f->n - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) >> 1;
        if (f->far[mid].id == id) return mid;
        if (f->far[mid].id < id) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
static inline int framefar_in(const framefar_t *f, unsigned id) { return f->n && framefar_find(f, id) >= 0; }

/* A character drawn this frame that OpenCE's pick drew near (or this set turned far). Several passes may note the same one: kept once. */
static inline void framefar_note(framefar_t *f, unsigned id, float d2, unsigned cost_us) {
    for (unsigned i = 0; i < f->seen_n; i++) if (f->seen[i].id == id) return;
    if (f->seen_n >= FF_MAX) return;
    f->seen[f->seen_n].id = (uint16_t)id;
    f->seen[f->seen_n].cost_us = (uint16_t)(cost_us > 65535u ? 65535u : cost_us);
    f->seen[f->seen_n++].d2 = d2;
}

static inline void framefar_add(framefar_t *f, const framefar_seen_t *s) {
    if (f->n >= FF_MAX) return;
    unsigned i = f->n;
    while (i && f->far[i - 1].id > s->id) { f->far[i] = f->far[i - 1]; i--; }
    f->far[i].id = s->id; f->far[i].cost_us = s->cost_us; f->far[i].unseen_s = 0.0f;
    f->n++;
}
static inline void framefar_remove(framefar_t *f, unsigned i) {
    dce_memmove(&f->far[i], &f->far[i + 1], (f->n - i - 1) * sizeof(f->far[0]));
    f->n--;
}
/* Drop one key from the far set (its character is gone and the key may come back as another one: a reused actor row). */
static inline void framefar_forget(framefar_t *f, unsigned id) {
    const int i = framefar_find(f, id);
    if (i >= 0) framefar_remove(f, (unsigned)i);
}
/* Drop every far key >= id_min that is not in ids[0..n): the dynamic characters (actors, bodies) that no longer have a placement. */
static inline void framefar_keep_listed(framefar_t *f, unsigned id_min, const uint16_t *ids, unsigned n) {
    for (unsigned i = f->n; i-- > 0;) {
        if (f->far[i].id < id_min) continue;
        unsigned k = 0;
        while (k < n && ids[k] != f->far[i].id) k++;
        if (k == n) framefar_remove(f, i);
    }
}

/* One frame: work_ms = last frame's own work, dt = its real seconds, arms_drawn = the first person arms were drawn, hands_drawn = their armour detail pass
 * would be drawn but for step 0 (arms drawn, ARMOUR DETAIL on, the hands' model has a detail map, campaign play), may_recover = the one-budget gate.
 * A pass not drawn costs nothing to shed: no step 0 (no decision, no dwell), the characters drop first, sat does not wait on it, no restore step for it;
 * hands_shed then just follows "anything shed" so the pass is off if it comes back while characters are far. Consumes the notes. Returns 1 when the
 * far set, the hand detail or the arms changed. */
static inline int framefar_step(framefar_t *f, float work_ms, float dt, int arms_drawn, int hands_drawn, int may_recover) {
    int changed = 0;
    if (!f->ready) framefar_prime(f);   /* a zero struct: need_s / since_up_s 0 would restore with no wait and no back-off */
    if (!(dt > 0.0f) || dt > FF_MAX_DT) { f->seen_n = 0; return 0; }
    if (!f->primed) { f->ema_ms = work_ms; f->primed = 1; }
    else { const float a = dt / FF_EMA_S; f->ema_ms += (work_ms - f->ema_ms) * (a > 1.0f ? 1.0f : a); }
    /* the set: seen -> refresh its cost; unseen -> age, out after FF_PRUNE_S (nothing on screen changes) */
    for (unsigned i = f->n; i-- > 0;) {
        int seen = -1;
        for (unsigned k = 0; k < f->seen_n; k++) if (f->seen[k].id == f->far[i].id) { seen = (int)k; break; }
        if (seen >= 0) { f->far[i].unseen_s = 0.0f; f->far[i].cost_us = f->seen[seen].cost_us; }
        else if ((f->far[i].unseen_s += dt) >= FF_PRUNE_S) framefar_remove(f, i);
    }
    if (!arms_drawn) f->arms_low = 0;   /* hidden arms: nothing to drop, start whole */
    f->dwell_s += dt; f->since_up_s += dt; f->calm_s += dt;
    if (f->calm_s >= FF_CALM_S) f->need_s = FF_UP_S;
    /* candidates: down = the hand detail first, else the furthest seen near one; up = the arms, else the nearest seen far one, else (nothing far) the hand detail */
    int down = -1, up = -1;
    for (unsigned k = 0; k < f->seen_n; k++) {
        const int in = framefar_in(f, f->seen[k].id);
        if (!in && (down < 0 || f->seen[k].d2 > f->seen[down].d2)) down = (int)k;
        if (in && (up < 0 || f->seen[k].d2 < f->seen[up].d2)) up = (int)k;
    }
    const int hands_down = hands_drawn && !f->hands_shed;   /* step 0: before any character, only while the pass is drawn */
    const int arms_down = down < 0 && arms_drawn && !f->arms_low;
    const int hands_up = hands_drawn && f->hands_shed && !f->arms_low && up < 0 && f->n == 0;   /* the last back: every character (seen or not) and the arms are back */
    const float up_cost_ms = (f->arms_low ? (float)f->arms_cost_us : up >= 0 ? (float)f->seen[up].cost_us : hands_up ? (float)FF_HANDS_COST_US : 0.0f) * 0.001f;
    const int can_up = (f->arms_low || up >= 0 || hands_up) && may_recover;
    if (f->ema_ms > FF_SLOW_MS) { f->slow_s += dt; f->fast_s = 0.0f; }
    else if (can_up && FF_BUDGET_MS - f->ema_ms > up_cost_ms + FF_MARGIN_MS) { f->fast_s += dt; f->slow_s = 0.0f; }
    else f->slow_s = f->fast_s = 0.0f;   /* no room for the next restore: hold */
    if (f->dwell_s >= FF_DWELL_S) {
        if (f->slow_s >= FF_DOWN_S && (hands_down || down >= 0 || arms_down)) {
            if (hands_down) f->hands_shed = 1;   /* the first slow decision: the hand detail, no character yet */
            else if (down >= 0) framefar_add(f, &f->seen[down]);
            else f->arms_low = 1;   /* every character in view already far: the arms go last */
            if (f->since_up_s < FF_BACKOFF_S) f->need_s = f->need_s * 2.0f > FF_UP_MAX_S ? FF_UP_MAX_S : f->need_s * 2.0f;   /* the last restore did not fit */
            f->dwell_s = f->calm_s = 0.0f;
            changed = 1;
        } else if (f->fast_s > 0.0f && f->fast_s >= f->need_s && can_up) {   /* fast_s > 0: only a frame that had the headroom restores */
            if (f->arms_low) f->arms_low = 0;   /* the arms come back first */
            else if (up >= 0) framefar_remove(f, (unsigned)framefar_find(f, f->seen[up].id));
            else f->hands_shed = 0;   /* hands_up: the hand detail comes back last */
            f->dwell_s = f->fast_s = f->since_up_s = 0.0f;
            changed = 1;
        }
    }
    if (changed) {   /* the candidates moved: re-test what is left to drop */
        f->flips++;
        down = -1;
        for (unsigned k = 0; k < f->seen_n; k++) if (!framefar_in(f, f->seen[k].id)) { down = (int)k; break; }
    }
    if (!hands_drawn) f->hands_shed = f->n > 0 || f->arms_low;   /* no pass: shed while anything else is, never a step of its own */
    f->sat = (f->hands_shed || !hands_drawn) && down < 0 && (f->arms_low || !arms_drawn);
    f->seen_n = 0;
    return changed;
}
#endif
