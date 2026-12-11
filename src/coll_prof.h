/* The Collision page of the VERBOSE perf overlay (level.c perf_draw_collision) and the Models page (perf_draw_models): WHAT costs the time, by who asked, by operation,
 * and by entity (top 5). Diagnostics only: nothing here feeds gameplay. Portable (no KOS includes) so tests/coll_prof_test.c links it with the host gcc.
 *
 * Collision + physics (frame_profile.h FP_PHYSICS) is already split by OPERATION by phys_split.h (walk, probe, move, trace, sight, ...). This adds WHO: callers set cp_ctx
 * (a byte and an int16, no timer) around the code that traces or moves for somebody, and cp_phys_enter charges the interval phys_split_enter closes to (who, operation) and
 * to the entity (an actor slot, the player, a projectile type ...). Exclusive like phys_split: a trace made inside a mover step is counted once, under the innermost part.
 * Time is charged only while the page is up (cp != NULL): the state is malloc'd when the tab opens and freed when it closes, so the overlay off costs no RAM and the
 * context stores are the only cost left in the game (about 8 instructions each).
 *
 * Window: 120 frames. A frame is folded at cp_frame_end (per-frame sums give the max), the window is published into cp->out and started again. */
#ifndef COLL_PROF_H
#define COLL_PROF_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "phys_split.h"
#include "dce_mem.h"

#define CP_WINDOW 120u
#define CP_ACTOR_KINDS 11u                  /* gameplay.h GP_KINDS (level.c checks it) */
enum cp_who {
    CW_OTHER,                               /* a trace nobody set a context for (props visibility, the viewer, ...) */
    CW_PLAYER,                              /* the player's body */
    CW_ACTOR0,                              /* + gameplay kind: an actor's own walk, probes, sight (CW_ACTOR0 + GP_MARINE ...) */
    CW_PROJ = CW_ACTOR0 + CP_ACTOR_KINDS,   /* a projectile in flight */
    CW_GRENADE,                             /* a thrown grenade in flight, and an actor's throw */
    CW_SHOT,                                /* a hit scan shot: player or actor fire, the aim point */
    CW_MELEE,                               /* a melee swing */
    CW_DEVICE,                              /* doors, lifts, machines */
    CW_VEHICLE,                             /* vehicle physics, vehicle AI, riders, guns */
    CW_CORPSE,                              /* a body's root motion slide */
    CW_SETTLE,                              /* gravity ticks of airborne actors */
    CW_WHO
};

/* Entity ids (cp_ctx.ent): an actor slot is 0..255, then the fixed ones. CP_ENT_NONE: charge the kind only. */
#define CP_ENT_NONE (-1)
#define CP_ENT_PLAYER 0x100
#define CP_ENT_VEHICLES 0x110
#define CP_ENT_DEVICES 0x120
#define CP_ENT_PICKUPS 0x130
#define CP_ENT_PROJ0 0x200                  /* + the projectile definition index */
#define CP_ENT_GRENADE0 0x300               /* + the grenade definition index (a thrown grenade is a projectile) */

typedef struct { uint8_t who; int16_t ent; } cp_ctx_t;
/* Defined once, in gameplay.c (every build and host test that sets a context links it). Not weak on purpose: a weak data symbol in a MinGW host build gets no storage of its own and
 * aliases its neighbour (perf_counters.h's weak instance made a PERF_ADD in gameplay.c increment gameplay_pickup_trace). */
extern cp_ctx_t cp_ctx;
#define CP_PUSH(w, e) const cp_ctx_t cp_saved = cp_ctx; cp_ctx.who = (uint8_t)(w); cp_ctx.ent = (int16_t)(e)
#define CP_SET(w, e) do { cp_ctx.who = (uint8_t)(w); cp_ctx.ent = (int16_t)(e); } while (0)
#define CP_POP() (cp_ctx = cp_saved)

/* ---- entity table: a small hash of (key -> time in the window), shared by the Collision page (actors, ...) and the Models page (model tags) ---- */
#define CP_ENT_CAP 96u
#define CP_TOP 5u
typedef struct { uint32_t key, sum, frame, max, calls, aux; } cp_ent_t;   /* us in the window / this frame / worst frame, entries, aux (tris) */
typedef struct { uint32_t key, avg_us, max_us, calls_x10, aux; } cp_top_t;   /* published: per frame, calls and aux x10 per frame */
typedef struct {
    cp_ent_t e[CP_ENT_CAP];
    uint8_t index[128];                     /* open addressing: entry + 1, 0 empty */
    uint16_t n, dropped;                    /* entries used, additions refused because the table was full */
    uint16_t frames;
    cp_top_t top[CP_TOP];
    uint8_t top_n;
    uint16_t pub_frames, pub_dropped;       /* of the published window */
} cp_ents_t;

static inline cp_ent_t *cp_ents_find(cp_ents_t *t, uint32_t key) {
    unsigned h = (key * 2654435761u) >> 25;                 /* 7 bits */
    for (unsigned probe = 0; probe < 128; probe++, h = (h + 1) & 127u) {
        unsigned i = t->index[h];
        if (!i) {
            if (t->n >= CP_ENT_CAP) { t->dropped++; return NULL; }
            cp_ent_t *e = &t->e[t->n];
            dce_memset(e, 0, sizeof(*e));
            e->key = key;
            t->index[h] = (uint8_t)(++t->n);
            return e;
        }
        if (t->e[i - 1].key == key) return &t->e[i - 1];
    }
    return NULL;
}
static inline void cp_ents_add(cp_ents_t *t, uint32_t key, uint32_t us, uint32_t calls, uint32_t aux) {
    cp_ent_t *e = cp_ents_find(t, key);
    if (!e) return;
    e->frame += us; e->calls += calls; e->aux += aux;
}
/* The top CP_TOP of the window by time, written to t->top, then the window starts again. */
static inline void cp_ents_publish(cp_ents_t *t) {
    unsigned frames = t->frames ? t->frames : 1u;
    t->top_n = 0;
    for (unsigned r = 0; r < CP_TOP; r++) {
        int best = -1;
        for (unsigned i = 0; i < t->n; i++) {
            if (!t->e[i].sum) continue;
            int used = 0;
            for (unsigned k = 0; k < t->top_n; k++) if (t->top[k].key == t->e[i].key) used = 1;
            if (!used && (best < 0 || t->e[i].sum > t->e[best].sum)) best = (int)i;
        }
        if (best < 0) break;
        const cp_ent_t *e = &t->e[best];
        cp_top_t *o = &t->top[t->top_n++];
        o->key = e->key; o->avg_us = e->sum / frames; o->max_us = e->max;
        o->calls_x10 = e->calls * 10u / frames; o->aux = e->aux * 10u / frames;
    }
    t->pub_frames = (uint16_t)t->frames; t->pub_dropped = t->dropped;
    t->n = 0; t->dropped = 0; t->frames = 0;
    dce_memset(t->index, 0, sizeof(t->index));
}
static inline void cp_ents_frame_end(cp_ents_t *t) {
    for (unsigned i = 0; i < t->n; i++) {
        cp_ent_t *e = &t->e[i];
        e->sum += e->frame;
        if (e->frame > e->max) e->max = e->frame;
        e->frame = 0;
    }
    if (++t->frames >= CP_WINDOW) cp_ents_publish(t);
}

/* ---- the collision accounts ---- */
#define CP_CELLS 8u
typedef struct { uint8_t who, part; uint32_t avg_us, calls_x10; } cp_cell_t;
typedef struct {
    uint32_t avg_us[CW_WHO], max_us[CW_WHO], calls_x10[CW_WHO];        /* by who */
    uint32_t part_avg_us[PS_PARTS], part_max_us[PS_PARTS], part_calls_x10[PS_PARTS];   /* by operation (phys_split's parts) */
    uint32_t total_avg_us, total_max_us;
    uint32_t ops_per_frame;                                            /* charges + entries a frame: the instrumentation's own work, for its cost estimate */
    cp_cell_t cell[CP_CELLS];
    uint8_t cell_n;
    uint16_t frames;
} cp_out_t;
typedef struct {
    uint32_t cell_us[CW_WHO][PS_PARTS], cell_calls[CW_WHO][PS_PARTS];
    uint32_t who_frame[CW_WHO], who_sum[CW_WHO], who_max[CW_WHO], who_calls[CW_WHO];
    uint32_t part_frame[PS_PARTS], part_sum[PS_PARTS], part_max[PS_PARTS], part_calls[PS_PARTS];
    uint32_t total_frame, total_sum, total_max, ops;
    cp_ents_t ents;
    cp_out_t out;
    uint16_t open;                                                     /* parts entered and not yet left (bit per phys_part) */
    uint8_t ewho[PS_PARTS];                                            /* the context each open part was entered with */
    int16_t eent[PS_PARTS];
    uint8_t valid;                                                     /* a window has been published */
} cp_t;

static inline unsigned cp_who_ok(unsigned w) { return w < CW_WHO ? w : (unsigned)CW_OTHER; }
/* Entry of `part` at `now` (the caller's phys_split_enter, same timestamp). The interval it closes is charged to the part that was running, under the context that part was ENTERED
 * with (ewho / eent: a nested part's caller may set its own context before the call, the outer part's earlier time stays with the outer part's owner). An entry is counted once,
 * when the part starts: the return into a caller after a nested part is not an entry (phys_split counts it; this does not). */
static inline unsigned cp_phys_enter(cp_t *cp, phys_split_t *s, unsigned part, uint64_t now) {
    if (cp) {
        const unsigned old = s->cur;
        if (part >= PS_PARTS) part = PS_OUT;
        if (old > PS_OUT && old < PS_PARTS && now >= s->last) {
            const uint32_t dt = (uint32_t)(now - s->last);
            const unsigned who = cp_who_ok(cp->ewho[old]);
            cp->cell_us[who][old] += dt; cp->who_frame[who] += dt; cp->part_frame[old] += dt; cp->total_frame += dt;
            if (cp->eent[old] >= 0) cp_ents_add(&cp->ents, (uint32_t)cp->eent[old], dt, 0, 0);
            cp->ops++;
        }
        if (part == PS_OUT) cp->open = 0;
        else if (cp->open >> part & 1u) { if (old != part && old < PS_PARTS) cp->open &= (uint16_t)~(1u << old); }   /* back into a caller: its owner is kept */
        else {
            const unsigned who = cp_who_ok(cp_ctx.who);
            cp->open |= (uint16_t)(1u << part);
            cp->ewho[part] = (uint8_t)who; cp->eent[part] = cp_ctx.ent;
            cp->cell_calls[who][part]++; cp->who_calls[who]++; cp->part_calls[part]++;
            if (cp_ctx.ent >= 0) cp_ents_add(&cp->ents, (uint32_t)cp_ctx.ent, 0, 1, 0);
            cp->ops++;
        }
    }
    return phys_split_enter(s, part, now);
}

static inline void cp_publish(cp_t *cp) {
    cp_out_t *o = &cp->out;
    const unsigned f = cp->ents.pub_frames ? cp->ents.pub_frames : 1u;   /* cp_ents_publish ran just before and kept the window's frame count */
    dce_memset(o->cell, 0, sizeof(o->cell));
    o->cell_n = 0;
    o->frames = (uint16_t)f;
    for (unsigned w = 0; w < CW_WHO; w++) { o->avg_us[w] = cp->who_sum[w] / f; o->max_us[w] = cp->who_max[w]; o->calls_x10[w] = cp->who_calls[w] * 10u / f; }
    for (unsigned p = 0; p < PS_PARTS; p++) { o->part_avg_us[p] = cp->part_sum[p] / f; o->part_max_us[p] = cp->part_max[p]; o->part_calls_x10[p] = cp->part_calls[p] * 10u / f; }
    o->total_avg_us = cp->total_sum / f; o->total_max_us = cp->total_max;
    o->ops_per_frame = cp->ops / f;
    for (unsigned r = 0; r < CP_CELLS; r++) {   /* the biggest (who, operation) cells */
        unsigned bw = 0, bp = 0; uint32_t best = 0;
        for (unsigned w = 0; w < CW_WHO; w++)
            for (unsigned p = PS_PLAYER; p < PS_PARTS; p++) {
                if (cp->cell_us[w][p] <= best) continue;
                int used = 0;
                for (unsigned k = 0; k < o->cell_n; k++) if (o->cell[k].who == w && o->cell[k].part == p) used = 1;
                if (!used) { best = cp->cell_us[w][p]; bw = w; bp = p; }
            }
        if (!best) break;
        o->cell[o->cell_n++] = (cp_cell_t){ (uint8_t)bw, (uint8_t)bp, best / f, cp->cell_calls[bw][bp] * 10u / f };
    }
    cp->valid = 1;
    dce_memset(cp->cell_us, 0, sizeof(cp->cell_us)); dce_memset(cp->cell_calls, 0,
        sizeof(cp->cell_calls));
    dce_memset(cp->who_sum, 0, sizeof(cp->who_sum)); dce_memset(cp->who_max, 0, sizeof(cp->who_max)); dce_memset(cp->who_calls, 0, sizeof(cp->who_calls));
    dce_memset(cp->part_sum, 0, sizeof(cp->part_sum)); dce_memset(cp->part_max, 0, sizeof(cp->part_max)); dce_memset(cp->part_calls, 0, sizeof(cp->part_calls));
    cp->total_sum = cp->total_max = cp->ops = 0;
}
/* A frame ends (once, after the physics of the frame): fold it into the window, publish and start again after CP_WINDOW frames. */
static inline void cp_frame_end(cp_t *cp) {
    for (unsigned w = 0; w < CW_WHO; w++) { const uint32_t v = cp->who_frame[w]; cp->who_sum[w] += v; if (v > cp->who_max[w]) cp->who_max[w] = v; cp->who_frame[w] = 0; }
    for (unsigned p = 0; p < PS_PARTS; p++) { const uint32_t v = cp->part_frame[p]; cp->part_sum[p] += v; if (v > cp->part_max[p]) cp->part_max[p] = v; cp->part_frame[p] = 0; }
    cp->total_sum += cp->total_frame;
    if (cp->total_frame > cp->total_max) cp->total_max = cp->total_frame;
    cp->total_frame = 0;
    cp_ents_frame_end(&cp->ents);   /* publishes its top and starts its frame count again at the window's end ... */
    if (!cp->ents.frames) cp_publish(cp);   /* ... and so does everything else (frames is 0 only right after that publish) */
}

static inline const char *cp_who_name(unsigned w) {
    static const char *const kind[CP_ACTOR_KINDS] = { "crew", "marine", "grunt", "jackal", "elite", "hunter", "flood combat", "infection", "carrier", "sentinel", "monitor" };
    static const char *const rest[] = { "other / unset", "player", "", "projectiles", "grenades", "shots (hit scan)", "melee", "devices", "vehicles", "corpses", "gravity (settle)" };
    if (w >= CW_ACTOR0 && w < CW_ACTOR0 + CP_ACTOR_KINDS) return kind[w - CW_ACTOR0];
    if (w < CW_WHO && w != CW_ACTOR0) return rest[w < CW_ACTOR0 ? w : w - CP_ACTOR_KINDS + 1];
    return "?";
}
static inline const char *cp_part_name(unsigned p) {
    static const char *const name[PS_PARTS] = { "out", "player body", "devices", "vehicles", "settle (gravity)", "walk step", "stateless move", "AI probe", "corpse slide", "world trace", "AI sight" };
    return p < PS_PARTS ? name[p] : "?";
}

#endif
