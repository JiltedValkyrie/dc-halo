#ifndef BSP_SPIKE_H
#define BSP_SPIKE_H
/* The VERBOSE BSP view (docs/archive/build/PROFILING.md "VERBOSE: the BSP view"): what a slow frame spent, so a slow a30_a / d20 frame points at one cause.
 * The World draw (BSP) phase (FP_BSP: draw_list's chunk loop, both lists) is cut in four: transform + light (draw_chunk's vertex work), submit (its strips and
 * triangles to the TA), detail store (detail_store: the copy into the detail pool and its malloc), and the rest (headers, texture lookups, glass). Every other
 * phase comes whole from frame_profile (src/perf_layout.h pl_phases). Per frame level.c fills a bs_frame_t; bs_feed keeps the window average, the window's
 * slowest frame and the last slow frame (BS_SLOW_US or a CAMDIAG SLOW crossing). bs_cause names the largest part of a frame (the Vblank wait, idle time, is
 * never a cause). Pure: no hardware, no float printing (integers in 0.1 ms); tests/bsp_spike_test.c. Diagnostic only, nothing in the game reads it. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "perf_layout.h"
#include "dce_mem.h"

enum { BS_XFORM, BS_SUBMIT, BS_DSTORE, BS_REST, BS_PARTS };
static const char *const bs_part_names[BS_PARTS] = { "BSP transform + light", "BSP submit to TA", "BSP detail store", "BSP rest (headers, glass)" };
#define BS_SLOW_US 50000u     /* a frame this long (under 20 fps) is a slow frame */

typedef struct {
    uint32_t frame_us;
    uint32_t phase_us[PL_PHASES];
    uint32_t part_us[BS_PARTS];   /* BS_REST is filled by bs_finish: the BSP phase minus the three timed parts */
    uint32_t chunks, xform_verts, submit_verts, list_full;
    uint32_t dstores, dstore_tries, dstore_held, dstore_failed;   /* chunks stored, pool mallocs tried, retries the alloc guard held back; failed = the guard's total so far */
    uint32_t uploads, upload_fails, packs;                        /* texture uploads and failures this frame, shadow packs built (head_ss_pack) */
    uint32_t heap_kb;             /* free RAM, read by level.c only for a frame bs_wants_heap names (one mallinfo, not every frame) */
    uint8_t camdiag_slow, pool_held;
} bs_frame_t;

typedef struct {
    bs_frame_t worst;             /* the slowest frame of the current window */
    bs_frame_t slow;              /* the last slow frame */
    uint64_t sum_part[BS_PARTS], sum_bsp, sum_frame;
    uint32_t n, slow_count, camdiag_count, since_slow, have_slow;
} bs_state_t;

/* The rest of the BSP phase after the timed parts (timer granularity can make them add past it: the rest is then 0). */
static inline void bs_finish(bs_frame_t *f) {
    const uint32_t timed = f->part_us[BS_XFORM] + f->part_us[BS_SUBMIT] + f->part_us[BS_DSTORE];
    f->part_us[BS_REST] = f->phase_us[PL_PHASE_BSP] > timed ? f->phase_us[PL_PHASE_BSP] - timed : 0;
}

static inline int bs_is_slow(const bs_frame_t *f) { return f->frame_us >= BS_SLOW_US || f->camdiag_slow; }

/* 1: this frame will be kept (a new window worst or a slow frame), so level.c reads the free heap for it. */
static inline int bs_wants_heap(const bs_state_t *s, const bs_frame_t *f) { return f->frame_us > s->worst.frame_us || bs_is_slow(f); }

/* The largest part of a frame: a BSP part or a whole phase (the BSP phase itself stands for its parts; the Vblank wait is left out). */
static inline const char *bs_cause(const bs_frame_t *f, uint32_t *us) {
    const char *name = "none";
    uint32_t best = 0;
    for (unsigned i = 0; i < PL_PHASES; i++) {
        if (i == PL_PHASE_BSP || i == PL_PHASE_VBLANK) continue;
        if (f->phase_us[i] > best) { best = f->phase_us[i]; name = pl_phases[i].name; }
    }
    for (unsigned i = 0; i < BS_PARTS; i++) if (f->part_us[i] > best) { best = f->part_us[i]; name = bs_part_names[i]; }
    *us = best;
    return name;
}

static inline void bs_feed(bs_state_t *s, const bs_frame_t *f) {
    for (unsigned i = 0; i < BS_PARTS; i++) s->sum_part[i] += f->part_us[i];
    s->sum_bsp += f->phase_us[PL_PHASE_BSP];
    s->sum_frame += f->frame_us;
    s->n++;
    if (f->frame_us > s->worst.frame_us) s->worst = *f;
    s->since_slow++;
    if (bs_is_slow(f)) {
        s->slow = *f; s->have_slow = 1; s->since_slow = 0; s->slow_count++;
        s->camdiag_count += f->camdiag_slow;
    }
}

/* A new window (the text was rebuilt): the averages and the worst start again; the last slow frame and the counts stay. */
static inline void bs_window_reset(bs_state_t *s) {
    dce_memset(s->sum_part, 0, sizeof(s->sum_part));
    s->sum_bsp = s->sum_frame = 0;
    s->n = 0;
    dce_memset(&s->worst, 0, sizeof(s->worst));
}

/* A level or scene ended: everything goes. */
static inline void bs_reset(bs_state_t *s) { dce_memset(s, 0, sizeof(*s)); }

/* "12.3" from microseconds, no float printing. Nine whole digits and one decimal fit; larger values are explicit. */
static inline const char *bs_ms(char out[12], uint64_t us) {
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    if (us > UINT64_C(999999999949)) { strcpy(out, "overrange"); return out; }
#endif
    const uint64_t t = (us + 50u) / 100u;
    snprintf(out, 12, "%lu.%lu", (unsigned long)(t / 10u), (unsigned long)(t % 10u));
    return out;
}

static inline unsigned bs_frame_lines(const bs_frame_t *f, char (*out)[120], unsigned at) {
    char a[12], b[12], c[12], d[12], e[12], g[12];
    uint32_t cu;
    const char *cause = bs_cause(f, &cu);
    snprintf(out[at++], 120, "  %s ms%s   cause: %s %s ms", bs_ms(a, f->frame_us), f->camdiag_slow ? " CAMDIAG" : "", cause, bs_ms(b, cu));
    snprintf(out[at++], 120, "  BSP %s = transform %s + submit %s + detail store %s + rest %s ms", bs_ms(a, f->phase_us[PL_PHASE_BSP]), bs_ms(b, f->part_us[BS_XFORM]),
             bs_ms(c, f->part_us[BS_SUBMIT]), bs_ms(d, f->part_us[BS_DSTORE]), bs_ms(e, f->part_us[BS_REST]));
    snprintf(out[at++], 120, "  cull %s  detail passes %s  models %s  upload %s  PVR wait %s ms", bs_ms(a, f->phase_us[7]), bs_ms(b, f->phase_us[9]),
             bs_ms(c, f->phase_us[10]), bs_ms(d, f->phase_us[6]), bs_ms(g, f->phase_us[15]));
    /* Seven uint32_t counters: at most 118 characters, retaining every full-width value. */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    snprintf(out[at++], 120, "  chunks %lu xform %lu sent %lu full %lu upload %lu fail %lu pack %lu",
#else
    snprintf(out[at++], 120, "  chunks %lu  xform %lu  sent %lu verts  full %lu  uploads %lu (%lu fail)  packs %lu",
#endif
             (unsigned long)f->chunks, (unsigned long)f->xform_verts, (unsigned long)f->submit_verts, (unsigned long)f->list_full,
             (unsigned long)f->uploads, (unsigned long)f->upload_fails, (unsigned long)f->packs);
    snprintf(out[at++], 120, "  detail store %lu, pool %s, malloc %lu, held %lu, failed %lu, heap %lu KB",
             (unsigned long)f->dstores, f->pool_held ? "held" : "none", (unsigned long)f->dstore_tries, (unsigned long)f->dstore_held,
             (unsigned long)f->dstore_failed, (unsigned long)f->heap_kb);
    return at;
}

/* The BSP view's text: the window average, the window's slowest frame, the last slow frame. Returns the line count (at most PL_BSP_LINES). */
static inline unsigned bs_lines(const bs_state_t *s, char (*out)[120]) {
    char a[12], b[12], c[12], d[12], e[12];
    unsigned at = 0;
    const uint64_t n = s->n ? s->n : 1;
    snprintf(out[at++], 120, "AVERAGE over the last %lu frames: frame %s ms", (unsigned long)s->n, bs_ms(a, s->sum_frame / n));
    snprintf(out[at++], 120, "  BSP %s = transform %s + submit %s + detail store %s + rest %s ms", bs_ms(a, s->sum_bsp / n), bs_ms(b, s->sum_part[BS_XFORM] / n),
             bs_ms(c, s->sum_part[BS_SUBMIT] / n), bs_ms(d, s->sum_part[BS_DSTORE] / n), bs_ms(e, s->sum_part[BS_REST] / n));
    out[at++][0] = 0;
    if (s->worst.frame_us) {
        snprintf(out[at++], 120, "SLOWEST frame of those:");
        at = bs_frame_lines(&s->worst, out, at);
    } else snprintf(out[at++], 120, "SLOWEST frame of those: none yet");
    out[at++][0] = 0;
    if (s->have_slow) {
        snprintf(out[at++], 120, "LAST SLOW (%lu ms+ or CAMDIAG) %lu frames ago; %lu slow, %lu CAMDIAG:",
                 (unsigned long)(BS_SLOW_US / 1000u), (unsigned long)s->since_slow, (unsigned long)s->slow_count, (unsigned long)s->camdiag_count);
        at = bs_frame_lines(&s->slow, out, at);
    } else snprintf(out[at++], 120, "LAST SLOW (%lu ms+ or CAMDIAG): none this level", (unsigned long)(BS_SLOW_US / 1000u));
    return at;
}

#endif
