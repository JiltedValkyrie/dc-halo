/*
    ██████╗ ██████╗ ███████╗████████╗███████╗██╗    ██╗███████╗███████╗██████╗
   ██╔════╝██╔═══██╗██╔════╝╚══██╔══╝██╔════╝██║    ██║██╔════╝██╔════╝██╔══██╗
   ██║     ██║   ██║███████╗   ██║   ███████╗██║ █╗ ██║█████╗  █████╗  ██████╔╝
   ██║     ██║   ██║╚════██║   ██║   ╚════██║██║███╗██║██╔══╝  ██╔══╝  ██╔═══╝
   ╚██████╗╚██████╔╝███████║   ██║   ███████║╚███╔███╔╝███████╗███████╗██║
    ╚═════╝ ╚═════╝ ╚══════╝   ╚═╝   ╚══════╝ ╚══╝╚══╝ ╚══════╝╚══════╝╚═╝

   SH4DER-PVR: a cost sweep: settings x camera moves, a pass for the frame time and a pass for the PVR's, an effect's own
   part found frame by frame against a reference setting

   sh4der_costsweep.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED (nothing here is measured as this code; wiki/limits/header-recommended.md)
   Start with: SH4DER_COSTSWEEP_LO_US 5000 and SH4DER_COSTSWEEP_HI_US 10000 (the owner's 5 to 10 ms for the shadow fade
               test); the reference setting first (the effect off, everything else on); the moves of sh4der_campath.h at
               the same speeds in every setting
   Cost:       NOT MEASURED. ESTIMATE: a few adds and compares a frame; RAM is the stats and the reference's screen times.
               The P pass waits for every render: its frame times are not kept
   Measurements and recommended settings: wiki/effects/costsweep.md
   Status:     PROTOTYPE: host tested (test/costsweep_test.c); NOT RUN on a console
   Do:         make every frame of a setting the same picture but for the effect (movers and clocks still, the light
               fixed), so the reference's screen time at the same frame is the rest of the picture; leave out a frame
               that waited for something of its own (a texture upload: `skip`)
   Do not:     read the frame time in the pass that waits for the PVR; compare a setting's moves against another
               setting's walked at another speed
   Maturity:   PROTOTYPE v0.1
*/

/** \file    sh4der_costsweep.h
    \brief   A timed test that runs every setting of an effect over the same camera moves, twice: once as the program
             runs (the frame time) and once waiting for every render (the PVR's time), and gives the effect's own PVR
             time a frame, the costliest move of each setting and the settings inside a budget.

    The run, in order: each setting (the reference first), each move (sh4der_campath.h), two passes:

    - Pass T: no waits of the test's own. Each counted frame's time (start to start) goes into the frame figures.
    - Pass P: the client waits for each render of the frame and reads its time: `pvr_a_us` the effect's own render (a
      render target pass), `pvr_b_us` the screen's. The effect's part is pvr_a_us + pvr_b_us less the reference's
      pvr_b_us at the same counted frame of the same move: the screen with the effect less the screen without it.

    A frame: sh4der_costsweep_step says which setting, which move, the pose, and whether to wait (pass P); the client
    draws that frame; sh4der_costsweep_record takes its figures. sh4der_costsweep_report writes the result pages through
    the client's own say and break (sh4der_page.h's pg_say, pg_break).

    No allocation, no globals, no clock: the client gives the times. Plain C, host tested (test/costsweep_test.c).

    Version and maturity: wiki/status/maturity.md
    The effect: none; a test's frame.
    Developed for: the shadow fade test (demo/psm, build.py --fade): route A's shadow layer faded by distance, the
      distance that keeps the shadow's own PVR time in 5 to 10 ms.
    Use it for: any effect with a few settings whose PVR cost hides under the rest of the picture.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_COSTSWEEP_H
#define SH4DER_COSTSWEEP_H

#include <stdint.h>
#include <stdio.h>
#include "sh4der_campath.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_COSTSWEEP_LO_US 5000u   /**< \brief The budget's low end: the effect's own PVR time, microseconds. */
#define SH4DER_COSTSWEEP_HI_US 10000u  /**< \brief The budget's high end. */
/** @} */

/** \name Sizes
    @{ */
#define SH4DER_COSTSWEEP_SETS_MAX  12u     /**< \brief Settings in a run. */
#define SH4DER_COSTSWEEP_MOVES_MAX 4u      /**< \brief Moves a setting. */
#define SH4DER_COSTSWEEP_REF_MAX   2048u   /**< \brief Counted frames of all the moves together (the reference's screen times). */
/** @} */

/** \brief One setting. */
typedef struct sh4der_costsweep_set {
    const char *name;                  /**< \brief Its label on the pages: 4 characters or fewer. */
    float value;                       /**< \brief The client's number for it (a reach in metres). */
    unsigned flags;                    /**< \brief The client's own (what the setting turns on or off). */
    int pick;                          /**< \brief 1: a candidate the verdict weighs; 0: a control. */
} sh4der_costsweep_set_t;

/** \brief What the client draws this frame. */
typedef struct sh4der_costsweep_view {
    unsigned set, move;                /**< \brief Indices into the client's tables. */
    sh4der_campath_pose_t pose;        /**< \brief Where the camera stands and faces. */
    int wait;                          /**< \brief 1: pass P: wait for each render and read its time. */
    int counted;                       /**< \brief 1: the frame is in the figures (0: a move's lead frame). */
} sh4der_costsweep_view_t;

/** \brief A frame's figures, from the client. */
typedef struct sh4der_costsweep_frame {
    uint32_t frame_us;                 /**< \brief Start to start (pass T). */
    uint32_t pvr_a_us;                 /**< \brief The effect's own render, or 0 (pass P). */
    uint32_t pvr_b_us;                 /**< \brief The screen's render (pass P). */
    uint32_t verts;                    /**< \brief The effect's vertices. */
    uint32_t ta_events;                /**< \brief The TA's error events in the frame. */
    int skip;                          /**< \brief 1: the frame waited for something of its own; out of the frame figures. */
} sh4der_costsweep_frame_t;

/** \brief A sum, a count and the largest. */
typedef struct sh4der_costsweep_acc {
    int64_t sum;
    int32_t worst;
    unsigned n;
} sh4der_costsweep_acc_t;

/** \brief The figures of a setting on a move. */
typedef struct sh4der_costsweep_stat {
    sh4der_costsweep_acc_t frame;      /**< \brief Pass T: frame time, us. */
    sh4der_costsweep_acc_t a, b;       /**< \brief Pass P: the effect's render and the screen's, us. */
    sh4der_costsweep_acc_t part;       /**< \brief Pass P: the effect's own part, us (a + b less the reference's b). */
    sh4der_costsweep_acc_t verts;      /**< \brief Pass P: the effect's vertices. */
    unsigned skipped;                  /**< \brief Pass T frames left out (skip). */
    uint32_t ta;                       /**< \brief TA error events, both passes. */
} sh4der_costsweep_stat_t;

/** \brief A run. */
typedef struct sh4der_costsweep {
    const sh4der_costsweep_set_t *set;
    const sh4der_campath_move_t *move;
    unsigned nset, nmove, ref;
    unsigned order[SH4DER_COSTSWEEP_SETS_MAX];      /* the run's order of the settings: the reference first */
    unsigned oi, mi, pass, f;                       /* now: the order's index, the move, the pass (0 T, 1 P), the move's frame */
    unsigned ref_off[SH4DER_COSTSWEEP_MOVES_MAX];   /* a move's first counted frame in ref_b */
    uint16_t ref_b[SH4DER_COSTSWEEP_REF_MAX];       /* the reference's screen time a counted frame, us (65,535 at most) */
    sh4der_costsweep_stat_t st[SH4DER_COSTSWEEP_SETS_MAX][SH4DER_COSTSWEEP_MOVES_MAX];
    unsigned frames;                                /* frames stepped */
    int ok, done;
} sh4der_costsweep_t;

static inline void sh4der_costsweep_acc_add(sh4der_costsweep_acc_t *a, int32_t v) {
    if (!a->n || v > a->worst) a->worst = v;
    a->sum += v;
    a->n++;
}

/** \brief The mean in ms (0 for an empty sum). */
static inline float sh4der_costsweep_mean_ms(const sh4der_costsweep_acc_t *a) {
    return a->n ? (float)a->sum / (float)a->n * 1.0e-3f : 0.0f;
}

/** \brief The largest in ms (0 for an empty sum). */
static inline float sh4der_costsweep_worst_ms(const sh4der_costsweep_acc_t *a) { return a->n ? (float)a->worst * 1.0e-3f : 0.0f; }

/** \brief The mean as a whole number (0 for an empty sum). */
static inline unsigned sh4der_costsweep_mean_u(const sh4der_costsweep_acc_t *a) {
    return a->n && a->sum > 0 ? (unsigned)((a->sum + (int64_t)(a->n / 2u)) / (int64_t)a->n) : 0u;
}

/** \brief Set a run up: `nset` settings (`ref` the reference, run first), `nmove` moves. Returns 1, or 0 (and a run
    that is done at once) for a table too long, a reference out of range, a move that is not well formed, or more counted
    frames than SH4DER_COSTSWEEP_REF_MAX. */
static inline int sh4der_costsweep_init(sh4der_costsweep_t *c, const sh4der_costsweep_set_t *set, unsigned nset, unsigned ref,
                                        const sh4der_campath_move_t *move, unsigned nmove) {
    unsigned i, k, off = 0u;

    for (i = 0; i < sizeof *c; i++) ((unsigned char *)c)[i] = 0u;
    c->set = set; c->move = move; c->nset = nset; c->nmove = nmove; c->ref = ref;
    c->done = 1;
    if (!set || !move || !nset || !nmove || nset > SH4DER_COSTSWEEP_SETS_MAX || nmove > SH4DER_COSTSWEEP_MOVES_MAX || ref >= nset) return 0;
    for (i = 0; i < nmove; i++) {
        const unsigned b = sh4der_campath_body(&move[i]);

        if (!b) return 0;
        c->ref_off[i] = off;
        off += b;
    }
    if (off > SH4DER_COSTSWEEP_REF_MAX) return 0;
    c->order[0] = ref;
    for (i = 0, k = 1u; i < nset; i++) if (i != ref) c->order[k++] = i;
    c->ok = 1; c->done = 0;
    return 1;
}

/** \brief Every frame of the run: lead frames included, both passes. */
static inline unsigned sh4der_costsweep_total(const sh4der_costsweep_t *c) {
    unsigned i, n = 0u;

    if (!c->ok) return 0u;
    for (i = 0; i < c->nmove; i++) n += sh4der_campath_frames(&c->move[i]);
    return 2u * n * c->nset;
}

/** \brief This frame: which setting, which move, the pose, and whether to wait. Returns 0 when the run is done. */
static inline int sh4der_costsweep_step(const sh4der_costsweep_t *c, sh4der_costsweep_view_t *v) {
    if (c->done) return 0;
    v->set = c->order[c->oi];
    v->move = c->mi;
    v->wait = c->pass == 1u;
    v->counted = sh4der_campath_pose(&c->move[c->mi], c->f, &v->pose);
    return 1;
}

/** \brief 1 while the run is in pass P: the client waits for each render of the frame and reads its time. A client
    that must decide before it calls sh4der_costsweep_step (a wait flag made at the top of its frame) reads this. */
static inline int sh4der_costsweep_waits(const sh4der_costsweep_t *c) { return !c->done && c->pass == 1u; }

/** \brief The frame's figures (the frame sh4der_costsweep_step gave), then the next frame. */
static inline void sh4der_costsweep_record(sh4der_costsweep_t *c, const sh4der_costsweep_frame_t *fr) {
    const sh4der_campath_move_t *m;
    sh4der_campath_pose_t p;
    sh4der_costsweep_stat_t *s;
    unsigned set;

    if (c->done) return;
    set = c->order[c->oi];
    m = &c->move[c->mi];
    s = &c->st[set][c->mi];
    s->ta += fr->ta_events;
    if (sh4der_campath_pose(m, c->f, &p)) {
        const unsigned i = c->f - m->lead;

        if (c->pass == 0u) {
            if (fr->skip) s->skipped++;
            else sh4der_costsweep_acc_add(&s->frame, (int32_t)fr->frame_us);
        } else {
            uint32_t b = fr->pvr_b_us;

            if (set == c->ref) c->ref_b[c->ref_off[c->mi] + i] = (uint16_t)(b > 65535u ? 65535u : b);
            if (b > 65535u) b = 65535u;                /* the same saturation as the reference's */
            sh4der_costsweep_acc_add(&s->a, (int32_t)fr->pvr_a_us);
            sh4der_costsweep_acc_add(&s->b, (int32_t)b);
            sh4der_costsweep_acc_add(&s->part, (int32_t)fr->pvr_a_us + (int32_t)b - (int32_t)c->ref_b[c->ref_off[c->mi] + i]);
            sh4der_costsweep_acc_add(&s->verts, (int32_t)fr->verts);
        }
    }
    c->frames++;
    if (++c->f < sh4der_campath_frames(m)) return;
    c->f = 0u;
    if (++c->pass < 2u) return;
    c->pass = 0u;
    if (++c->mi < c->nmove) return;
    c->mi = 0u;
    if (++c->oi < c->nset) return;
    c->done = 1;
}

/** \brief The move whose mean part is the largest for setting `set` (`by_worst` 1: the largest worst frame). */
static inline unsigned sh4der_costsweep_costliest(const sh4der_costsweep_t *c, unsigned set, int by_worst) {
    unsigned m, best = 0u;

    for (m = 1u; m < c->nmove; m++) {
        const sh4der_costsweep_acc_t *a = &c->st[set][m].part, *b = &c->st[set][best].part;

        if (by_worst ? a->worst > b->worst : a->sum * (int64_t)(b->n ? b->n : 1u) > b->sum * (int64_t)(a->n ? a->n : 1u)) best = m;
    }
    return best;
}

/** \brief Where the setting's costliest move stands against the budget: -1 under lo, 0 in lo .. hi, 1 over hi
    (`by_worst` 1: its worst frame, else its mean). */
static inline int sh4der_costsweep_band(const sh4der_costsweep_t *c, unsigned set, int by_worst, uint32_t lo_us, uint32_t hi_us) {
    const sh4der_costsweep_acc_t *a = &c->st[set][sh4der_costsweep_costliest(c, set, by_worst)].part;
    const int64_t v = by_worst ? (int64_t)a->worst : (a->n ? a->sum / (int64_t)a->n : 0);

    return v < (int64_t)lo_us ? -1 : v > (int64_t)hi_us ? 1 : 0;
}

/** \brief The pick setting with the largest value whose costliest move is at or under hi_us (by its mean, or its worst
    frame); -1 when none is. */
static inline int sh4der_costsweep_largest_within(const sh4der_costsweep_t *c, int by_worst, uint32_t hi_us) {
    unsigned s;
    int best = -1;

    for (s = 0; s < c->nset; s++)
        if (c->set[s].pick && sh4der_costsweep_band(c, s, by_worst, 0u, hi_us) <= 0 && (best < 0 || c->set[s].value > c->set[best].value)) best = (int)s;
    return best;
}

/** \brief A move's short name and size for the pages. */
static inline const char *sh4der_costsweep_move_name(const sh4der_campath_move_t *m) {
    return m->kind == SH4DER_CAMPATH_LINE ? "line" : m->kind == SH4DER_CAMPATH_SPIN ? "spin" : "circle";
}

static inline float sh4der_costsweep_ms99_(float ms) { return ms > 99.9f ? 99.9f : ms < -9.9f ? -9.9f : ms; }

/** \brief The result pages through `say` (a line) and `brk` (a page break; may be NULL): page 1 the frame and the
    effect's own PVR time a move, page 2 the vertices, the effect's render, the TA's events and the verdict. `title` and
    up to `nline` lines of the client's (what ran) head page 1. 64 characters a line. */
static inline void sh4der_costsweep_report(const sh4der_costsweep_t *c, const char *title, const char *const *line, unsigned nline,
                                           uint32_t lo_us, uint32_t hi_us, void (*say)(const char *fmt, ...), void (*brk)(void)) {
    char mv[SH4DER_COSTSWEEP_MOVES_MAX][24];
    unsigned i, s, m, counted = 0u, skipped = 0u;
    uint32_t ta = 0u;
    int w;

    if (!c->ok) { say("%s: the run's tables were refused (sh4der_costsweep_init)", title); return; }
    for (m = 0; m < c->nmove; m++) {
        const sh4der_campath_move_t *mo = &c->move[m];
        const float deg = mo->len * 57.2957795f;

        if (mo->kind == SH4DER_CAMPATH_SPIN) snprintf(mv[m], sizeof mv[m], "%s %.0f deg", sh4der_costsweep_move_name(mo), deg);
        else if (mo->kind == SH4DER_CAMPATH_CIRCLE) snprintf(mv[m], sizeof mv[m], "%s r %.1f m", sh4der_costsweep_move_name(mo), mo->len);
        else snprintf(mv[m], sizeof mv[m], "%s %.0f m and back", sh4der_costsweep_move_name(mo), mo->len);
    }
    for (s = 0; s < c->nset; s++)
        for (m = 0; m < c->nmove; m++) { counted += c->st[s][m].frame.n; skipped += c->st[s][m].skipped; ta += c->st[s][m].ta; }
    say("%s", title);
    for (i = 0; i < nline; i++) say("%s", line[i]);
    say("frame: start to start, no waits (pass T). PVR: every render");
    say("waited for and read (pass P). MEASURED, one console, one run.");
    say("shd: the shadow's own PVR ms = its map's render + the screen");
    say("less %s's screen at the same frame (a difference of reads).", c->set[c->ref].name);
    say("");
    {
        char h[80];
        int n = snprintf(h, sizeof h, "     ");

        for (m = 0; m < c->nmove; m++) n += snprintf(h + n, sizeof h - (size_t)n, "%-19.19s%s", mv[m], m + 1u < c->nmove ? " " : "");
        say("%s", h);
        n = snprintf(h, sizeof h, "set  ");
        for (m = 0; m < c->nmove; m++) n += snprintf(h + n, sizeof h - (size_t)n, " frm  wst  shd  wst%s", m + 1u < c->nmove ? " " : "");
        say("%s", h);
    }
    for (i = 0; i < c->nset; i++) {
        char r[96];
        int n;

        s = c->order[i];
        n = snprintf(r, sizeof r, "%-4.4s ", c->set[s].name);
        for (m = 0; m < c->nmove; m++) {
            const sh4der_costsweep_stat_t *t = &c->st[s][m];

            n += snprintf(r + n, sizeof r - (size_t)n, "%4.1f %4.1f %4.1f %4.1f%s", sh4der_costsweep_ms99_(sh4der_costsweep_mean_ms(&t->frame)),
                          sh4der_costsweep_ms99_(sh4der_costsweep_worst_ms(&t->frame)), sh4der_costsweep_ms99_(sh4der_costsweep_mean_ms(&t->part)),
                          sh4der_costsweep_ms99_(sh4der_costsweep_worst_ms(&t->part)), m + 1u < c->nmove ? " " : "");
        }
        say("%s", r);
    }
    if (brk) brk();
    say("vtx: the effect's vertices a frame, mean and worst. map: its");
    say("own render, ms, mean of the moves. TA: error events. cost:");
    say("the costliest move (mean shd): < under %.0f, * %.0f..%.0f, > over %.0f ms", (double)lo_us * 1e-3, (double)lo_us * 1e-3,
        (double)hi_us * 1e-3, (double)hi_us * 1e-3);
    {
        char h[80];
        int n = snprintf(h, sizeof h, "set ");

        for (m = 0; m < c->nmove; m++) n += snprintf(h + n, sizeof h - (size_t)n, " %-6.6s  worst", sh4der_costsweep_move_name(&c->move[m]));
        snprintf(h + n, sizeof h - (size_t)n, "   map   TA cost");
        say("%s", h);
    }
    for (i = 0; i < c->nset; i++) {
        char r[96];
        int n, band;
        unsigned cm;
        sh4der_costsweep_acc_t am = { 0, 0, 0u };
        uint32_t tas = 0u;

        s = c->order[i];
        cm = sh4der_costsweep_costliest(c, s, 0);
        band = sh4der_costsweep_band(c, s, 0, lo_us, hi_us);
        n = snprintf(r, sizeof r, "%-4.4s", c->set[s].name);
        for (m = 0; m < c->nmove; m++) {
            const sh4der_costsweep_stat_t *t = &c->st[s][m];

            n += snprintf(r + n, sizeof r - (size_t)n, " %6u %6u", sh4der_costsweep_mean_u(&t->verts), t->verts.n ? (unsigned)t->verts.worst : 0u);
            am.sum += t->a.sum; am.n += t->a.n; tas += t->ta;
        }
        snprintf(r + n, sizeof r - (size_t)n, " %5.1f %4u %c%c", sh4der_costsweep_ms99_(sh4der_costsweep_mean_ms(&am)), (unsigned)(tas > 9999u ? 9999u : tas),
                 sh4der_costsweep_move_name(&c->move[cm])[0] - 32, band < 0 ? '<' : band > 0 ? '>' : '*');
        say("%s", r);
    }
    say("");
    for (w = 0; w < 2; w++) {
        const int b = sh4der_costsweep_largest_within(c, w, hi_us);
        char r[96];
        int n = snprintf(r, sizeof r, "in %.0f..%.0f ms (%s):", (double)lo_us * 1e-3, (double)hi_us * 1e-3, w ? "worst frame" : "mean");
        unsigned k = 0u;

        for (i = 0; i < c->nset; i++) {
            s = c->order[i];
            if (c->set[s].pick && sh4der_costsweep_band(c, s, w, lo_us, hi_us) == 0) { n += snprintf(r + n, sizeof r - (size_t)n, " %s", c->set[s].name); k++; }
        }
        if (!k) snprintf(r + n, sizeof r - (size_t)n, " none");
        say("%s", r);
        if (b >= 0) say("largest within %.0f ms on the costliest move (%s): %s", (double)hi_us * 1e-3, w ? "worst" : "mean", c->set[b].name);
        else say("largest within %.0f ms on the costliest move (%s): none", (double)hi_us * 1e-3, w ? "worst" : "mean");
    }
    say("frames counted %u, left out (a wait of their own) %u, TA %u", counted, skipped, (unsigned)ta);
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_COSTSWEEP_H */
