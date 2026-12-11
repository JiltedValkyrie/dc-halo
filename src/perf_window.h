#ifndef PERF_WINDOW_H
#define PERF_WINDOW_H
/* Rolling windows for the VERBOSE perf overlay (level.c draw_perf_frame): per phase and per frame the last 120 frames exactly, a long window of 480..600
 * frames, and the last 240 frames' totals for the graph. Diagnostic only: nothing in the game reads it.
 *
 * Fixed arrays, no allocation. Values are kept in 10 microsecond units (a uint16 holds up to 655 ms; a longer phase clamps), so the whole state is about
 * 6 KB. The long window is five blocks of 120 frames: the per phase sums are kept per block and the oldest block is dropped whole, so the long average
 * covers 480 to 600 frames (it says how many: pw_long_count). The frame totals keep a plain 600 frame ring, and the long p95 / max / min read the newest
 * pw_long_count of it. Percentiles are nearest rank (the smallest value with at least p percent of the window at or below it) taken from a sorted copy,
 * so there is no libm and no sqrt here. */
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define PW_PHASES 20      /* phases a window holds (the overlay uses 19) */
#define PW_SHORT 120      /* frames in the short window */
#define PW_BLOCKS 5       /* blocks of PW_SHORT frames: the long window */
#define PW_LONG (PW_SHORT * PW_BLOCKS)   /* frames in the frame total ring */
#define PW_GRAPH 240      /* frames the graph shows */
#define PW_UNIT_US 10     /* one stored unit, microseconds */

typedef struct {
    uint16_t ph[PW_PHASES][PW_SHORT];   /* per phase ring, the newest at head_short - 1 */
    uint16_t tot[PW_LONG];              /* frame totals ring, the newest at head_long - 1 */
    uint32_t sum_short[PW_PHASES];      /* sum of the held short ring values */
    uint32_t blk[PW_BLOCKS][PW_PHASES]; /* per block per phase sum */
    uint16_t blk_n[PW_BLOCKS];          /* frames in each block */
    uint16_t head_short, head_long, n_short, n_long, blk_cur;
    uint32_t frames;                    /* pushed since the last reset */
} perf_window_t;

static inline void pw_reset(perf_window_t *w) { dce_memset(w, 0, sizeof(*w)); }

static inline uint16_t pw_units(uint64_t us) {
    uint64_t u = (us + PW_UNIT_US / 2) / PW_UNIT_US;
    return u > 65535u ? 65535u : (uint16_t)u;
}
static inline float pw_ms(uint32_t units) { return (float)units * (PW_UNIT_US * 0.001f); }

/* One frame: us[i] microseconds of each of n phases (n <= PW_PHASES, the rest read zero), total_us the frame's length without what the caller leaves out. */
static inline void pw_push(perf_window_t *w, const uint64_t *us, unsigned n, uint64_t total_us) {
    if (n > PW_PHASES) n = PW_PHASES;
    if (w->blk_n[w->blk_cur] >= PW_SHORT) {   /* the block is full: the next one starts empty, dropping the oldest 120 frames */
        w->blk_cur = (uint16_t)((w->blk_cur + 1) % PW_BLOCKS);
        dce_memset(w->blk[w->blk_cur], 0, sizeof(w->blk[0]));
        w->blk_n[w->blk_cur] = 0;
    }
    const unsigned h = w->head_short;
    for (unsigned i = 0; i < PW_PHASES; i++) {
        const uint16_t v = i < n ? pw_units(us[i]) : 0;
        if (w->n_short == PW_SHORT) w->sum_short[i] -= w->ph[i][h];
        w->ph[i][h] = v;
        w->sum_short[i] += v;
        w->blk[w->blk_cur][i] += v;
    }
    w->blk_n[w->blk_cur]++;
    w->head_short = (uint16_t)((h + 1) % PW_SHORT);
    if (w->n_short < PW_SHORT) w->n_short++;
    w->tot[w->head_long] = pw_units(total_us);
    w->head_long = (uint16_t)((w->head_long + 1) % PW_LONG);
    /* the long count follows the blocks; the total ring is bigger than any window it is read for */
    unsigned held = 0;
    for (unsigned b = 0; b < PW_BLOCKS; b++) held += w->blk_n[b];
    w->n_long = (uint16_t)held;
    w->frames++;
}

static inline unsigned pw_short_count(const perf_window_t *w) { return w->n_short; }
static inline unsigned pw_long_count(const perf_window_t *w) { return w->n_long; }

/* The k-th newest frame total (k = 0 the last), in units; 0 past what is held. */
static inline uint16_t pw_total_at(const perf_window_t *w, unsigned k) {
    if (k >= w->frames || k >= PW_LONG) return 0;
    return w->tot[(w->head_long + PW_LONG - 1 - k) % PW_LONG];
}
static inline uint16_t pw_phase_at(const perf_window_t *w, unsigned phase, unsigned k) {
    if (phase >= PW_PHASES || k >= w->n_short) return 0;
    return w->ph[phase][(w->head_short + PW_SHORT - 1 - k) % PW_SHORT];
}

/* Shell sort of a copy; windows are at most 600 values and this runs twice a second. */
static inline void pw_sort(uint16_t *a, unsigned n) {
    for (unsigned gap = n / 2; gap; gap /= 2)
        for (unsigned i = gap; i < n; i++) {
            const uint16_t v = a[i];
            unsigned j = i;
            for (; j >= gap && a[j - gap] > v; j -= gap) a[j] = a[j - gap];
            a[j] = v;
        }
}
/* Nearest rank percentile of a sorted array: the value at rank ceil(pct * n / 100), 1 based. 0 for an empty array. */
static inline uint16_t pw_rank(const uint16_t *sorted, unsigned n, unsigned pct) {
    if (!n) return 0;
    unsigned rank = (pct * n + 99) / 100;
    if (rank < 1) rank = 1;
    if (rank > n) rank = n;
    return sorted[rank - 1];
}

typedef struct { float avg, p95, max, min; unsigned n; } pw_stat_t;   /* milliseconds */

/* A phase over the short window. */
static inline pw_stat_t pw_phase_short(const perf_window_t *w, unsigned phase) {
    pw_stat_t s = { 0, 0, 0, 0, w->n_short };
    if (phase >= PW_PHASES || !w->n_short) return s;
    uint16_t tmp[PW_SHORT];
    for (unsigned k = 0; k < w->n_short; k++) tmp[k] = pw_phase_at(w, phase, k);
    pw_sort(tmp, w->n_short);
    s.avg = pw_ms(w->sum_short[phase]) / (float)w->n_short;
    s.p95 = pw_ms(pw_rank(tmp, w->n_short, 95));
    s.max = pw_ms(tmp[w->n_short - 1]);
    s.min = pw_ms(tmp[0]);
    return s;
}
/* A phase over the long window: the average only (the blocks keep sums, not frames). */
static inline float pw_phase_long_avg(const perf_window_t *w, unsigned phase) {
    if (phase >= PW_PHASES || !w->n_long) return 0.0f;
    uint64_t sum = 0;
    for (unsigned b = 0; b < PW_BLOCKS; b++) sum += w->blk[b][phase];
    return pw_ms((uint32_t)sum) / (float)w->n_long;
}
/* The frame totals over the newest n frames (n <= PW_LONG, clamped to what is held). */
static inline pw_stat_t pw_total_window(const perf_window_t *w, unsigned n) {
    pw_stat_t s = { 0, 0, 0, 0, 0 };
    if (n > w->n_long) n = w->n_long;
    if (n > w->frames) n = w->frames;
    if (!n) return s;
    uint16_t tmp[PW_LONG];
    uint64_t sum = 0;
    for (unsigned k = 0; k < n; k++) { tmp[k] = pw_total_at(w, k); sum += tmp[k]; }
    pw_sort(tmp, n);
    s.n = n;
    s.avg = pw_ms((uint32_t)sum) / (float)n;
    s.p95 = pw_ms(pw_rank(tmp, n, 95));
    s.max = pw_ms(tmp[n - 1]);
    s.min = pw_ms(tmp[0]);
    return s;
}

/* The budget class of a frame time, for the colours of the graph bars and the Frame row: 0 within 60 fps (16.7 ms), 1 within 30 fps (33.3), 2 within 15 (66.7), 3 over. */
static inline unsigned pw_budget_class(float ms) { return ms <= 16.75f ? 0u : ms <= 33.4f ? 1u : ms <= 66.8f ? 2u : 3u; }

#endif
