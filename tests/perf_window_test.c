/* tests/perf_window_test [fonts.pak]: the rolling windows and the layout of the VERBOSE perf overlay (src/perf_window.h, src/perf_layout.h).
 * Windows: ring wrap, the 120 frame averages / p95 / max / min against a brute force over the same values, the 480..600 frame long window across block drops, the
 * 10 us quantisation, the graph order, the budget classes. Layout: every region sits inside the panel and no two overlap, every frame_profile job but the overlay's
 * own is in exactly one table row; with the fonts pack, the Pie legend and the KOS columns fit their text at the small font's real widths. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "perf_window.h"
#include "perf_layout.h"
#include "kos_perf_core.h"
#include "font.h"

static int failures;
void kp_hw_start(unsigned a, unsigned b) { (void)a; (void)b; }
void kp_hw_stop(void) {}
void kp_hw_read(uint64_t out[2]) { out[0] = out[1] = 0; }
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 0.0051f)
#include <math.h>

static perf_window_t w;

static int cmp_u16(const void *a, const void *b) { return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b; }

/* brute force over the newest n of vals[0..count) */
static pw_stat_t brute(const uint16_t *vals, unsigned count, unsigned n) {
    pw_stat_t s = { 0, 0, 0, 0, 0 };
    if (n > count) n = count;
    if (!n) return s;
    uint16_t *t = malloc(n * sizeof(*t));
    uint64_t sum = 0;
    for (unsigned k = 0; k < n; k++) { t[k] = vals[count - 1 - k]; sum += t[k]; }
    qsort(t, n, sizeof(*t), cmp_u16);
    unsigned rank = (95 * n + 99) / 100;
    s.n = n; s.avg = pw_ms((uint32_t)sum) / (float)n; s.p95 = pw_ms(t[rank - 1]); s.max = pw_ms(t[n - 1]); s.min = pw_ms(t[0]);
    free(t);
    return s;
}

static void windows(void) {
    pw_reset(&w);
    pw_stat_t e = pw_total_window(&w, PW_SHORT);
    CHECK(e.n == 0 && e.avg == 0.0f);
    e = pw_phase_short(&w, 3);
    CHECK(e.n == 0 && e.avg == 0.0f && e.max == 0.0f);

    /* quantisation: 10 us units rounded to nearest, a long phase clamps */
    CHECK(pw_units(4) == 0 && pw_units(5) == 1 && pw_units(14) == 1 && pw_units(15) == 2);
    CHECK(pw_units(10000000) == 65535);

    /* 1..120 ms: nearest rank p95 of 120 values is rank 114 */
    for (unsigned k = 1; k <= 120; k++) { uint64_t us[2] = { k * 1000ull, 2000 }; pw_push(&w, us, 2, k * 1000ull + 2000); }
    pw_stat_t s = pw_phase_short(&w, 0);
    CHECK(s.n == 120 && NEAR(s.avg, 60.5f) && NEAR(s.p95, 114.0f) && NEAR(s.max, 120.0f) && NEAR(s.min, 1.0f));
    s = pw_phase_short(&w, 1);
    CHECK(NEAR(s.avg, 2.0f) && NEAR(s.p95, 2.0f) && NEAR(s.max, 2.0f) && NEAR(s.min, 2.0f));
    s = pw_phase_short(&w, 5);   /* a phase nobody fed reads zero */
    CHECK(s.n == 120 && s.avg == 0.0f && s.max == 0.0f);
    CHECK(NEAR(pw_phase_long_avg(&w, 0), 60.5f) && pw_long_count(&w) == 120);

    /* wrap: 80 more frames of 121..200 ms drop the first 80 */
    for (unsigned k = 121; k <= 200; k++) { uint64_t us[2] = { k * 1000ull, 2000 }; pw_push(&w, us, 2, k * 1000ull + 2000); }
    s = pw_phase_short(&w, 0);
    CHECK(s.n == 120 && NEAR(s.avg, 140.5f) && NEAR(s.p95, 194.0f) && NEAR(s.max, 200.0f) && NEAR(s.min, 81.0f));
    CHECK(NEAR(pw_ms(pw_total_at(&w, 0)), 202.0f) && NEAR(pw_ms(pw_total_at(&w, 1)), 201.0f) && NEAR(pw_ms(pw_total_at(&w, 119)), 83.0f));   /* the graph reads newest first */
    CHECK(pw_total_at(&w, PW_LONG) == 0 && pw_total_at(&w, 200) == 0);   /* only 200 frames were pushed */

    /* a single frame */
    pw_reset(&w);
    { uint64_t us[1] = { 7000 }; pw_push(&w, us, 1, 7000); }
    s = pw_total_window(&w, PW_LONG);
    CHECK(s.n == 1 && NEAR(s.avg, 7.0f) && NEAR(s.p95, 7.0f) && NEAR(s.max, 7.0f) && NEAR(s.min, 7.0f));

    /* 1500 frames of a pseudo random series: after every frame the short window and the long window match a brute force over the same frames */
    pw_reset(&w);
    static uint16_t all[1500];
    unsigned seed = 12345;
    for (unsigned f = 1; f <= 1500; f++) {
        seed = seed * 1103515245u + 12345u;
        const unsigned units = 100 + (seed >> 16) % 6000;   /* 1 .. 61 ms */
        uint64_t us[3] = { (uint64_t)units * 10 / 2, (uint64_t)units * 10 / 4, (uint64_t)units * 10 };
        all[f - 1] = (uint16_t)units;
        pw_push(&w, us, 3, (uint64_t)units * 10);
        const unsigned cur = (f - 1) % PW_SHORT + 1;
        const unsigned expect_long = f <= PW_LONG ? f : (PW_BLOCKS - 1) * PW_SHORT + cur;
        if (pw_long_count(&w) != expect_long) { CHECK(pw_long_count(&w) == expect_long); break; }
        if (f % 7 == 0 || f > 1480 || f == 601 || f == 600 || f == 120 || f == 121) {
            const pw_stat_t ts = pw_total_window(&w, PW_SHORT), bs = brute(all, f, PW_SHORT);
            CHECK(ts.n == bs.n && NEAR(ts.avg, bs.avg) && NEAR(ts.p95, bs.p95) && NEAR(ts.max, bs.max) && NEAR(ts.min, bs.min));
            const pw_stat_t tl = pw_total_window(&w, PW_LONG), bl = brute(all, f, expect_long);
            CHECK(tl.n == bl.n && NEAR(tl.avg, bl.avg) && NEAR(tl.p95, bl.p95) && NEAR(tl.max, bl.max) && NEAR(tl.min, bl.min));
            /* phase 2 is the whole frame in this series: its short window equals the total's, its long average the long window's */
            const pw_stat_t p2 = pw_phase_short(&w, 2);
            CHECK(NEAR(p2.avg, bs.avg) && NEAR(p2.p95, bs.p95) && NEAR(p2.max, bs.max));
            CHECK(NEAR(pw_phase_long_avg(&w, 2), bl.avg));
            /* phase 0 is half of it (the unit quantisation is the only difference) */
            CHECK(fabsf(pw_phase_long_avg(&w, 0) - bl.avg * 0.5f) < 0.02f);
        }
    }
    CHECK(pw_long_count(&w) >= 480 && pw_long_count(&w) <= PW_LONG);
    CHECK(pw_short_count(&w) == PW_SHORT);

    /* the budget classes */
    CHECK(pw_budget_class(16.7f) == 0 && pw_budget_class(16.8f) == 1 && pw_budget_class(33.3f) == 1 && pw_budget_class(33.4f) == 1 && pw_budget_class(33.5f) == 2);
    CHECK(pw_budget_class(66.7f) == 2 && pw_budget_class(66.9f) == 3 && pw_budget_class(500.0f) == 3 && pw_budget_class(0.0f) == 0);
}

static int overlap(pl_rect_t a, pl_rect_t b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

static void layout(const char *pack) {
    for (int i = 0; i < PL_REGIONS; i++) {
        const pl_rect_t a = pl_region(i);
        CHECK(a.w > 0 && a.h > 0);
        CHECK(a.x >= PL_PANEL_X && a.y >= PL_PANEL_Y && a.x + a.w <= PL_PANEL_X + PL_PANEL_W && a.y + a.h <= PL_PANEL_Y + PL_PANEL_H);
        CHECK(a.x + a.w <= 640.0f && a.y + a.h <= 480.0f);
        for (int j = i + 1; j < PL_REGIONS; j++) {
            if (overlap(a, pl_region(j))) { printf("regions %d and %d overlap\n", i, j); failures++; }
        }
    }
    const pl_rect_t body = pl_body();
    for (int i = PL_TAB0; i < PL_FOOTER; i++) CHECK(!overlap(body, pl_region(i)));
    CHECK(!overlap(body, pl_region(PL_FOOTER)) && !overlap(body, pl_region(PL_TITLE)) && !overlap(body, pl_region(PL_SYS)));
    CHECK(PL_PHASES <= PW_PHASES);
    /* every job but the overlay's own is in exactly one phase row, none twice */
    int seen[FP_JOBS] = { 0 };
    for (int i = 0; i < PL_PHASES; i++) {
        CHECK(pl_phases[i].name && pl_phases[i].jobs >= 1 && pl_phases[i].jobs <= 3);
        for (int j = 0; j < pl_phases[i].jobs; j++) { CHECK(pl_phases[i].job[j] < FP_JOBS); seen[pl_phases[i].job[j]]++; }
    }
    for (int j = 0; j < FP_JOBS; j++) CHECK(seen[j] == (j == FP_OVERLAY ? 0 : 1));
    /* the phases add up to the frame without the overlay: feed a frame_profile bucket set through the table */
    {
        uint64_t us[FP_JOBS], expect = 0, got = 0;
        for (int j = 0; j < FP_JOBS; j++) { us[j] = 1000u + 37u * (unsigned)j; if (j != FP_OVERLAY) expect += us[j]; }
        for (int i = 0; i < PL_PHASES; i++) for (int j = 0; j < pl_phases[i].jobs; j++) got += us[pl_phases[i].job[j]];
        CHECK(got == expect);
    }
    if (!pack) return;
    if (font_load(pack) != 0) { printf("fonts pack %s unreadable\n", pack); failures++; return; }
    /* real small-font widths. Pie legend: a phase name ends before the ms column's widest number, ms and share columns do not touch */
    const int num = font_width(FONT_SMALL, "999.99");   /* 999.99 ms: a frame past a second is a load, not a profile */
    int widest = 0;
    for (int i = 0; i < PL_PHASES; i++) { const int nw = font_width(FONT_SMALL, pl_phases[i].name); if (nw > widest) widest = nw; }
    CHECK(PL_PIE_NAME_X + (float)widest + 6 <= PL_PIE_R_MS - (float)num);
    CHECK(PL_PIE_R_PCT - (float)font_width(FONT_SMALL, "100%") > PL_PIE_R_MS + 4);
    CHECK(PL_PIE_R_MS - (float)font_width(FONT_SMALL, "avg 120") >= PL_PIE_NAME_X + (float)font_width(FONT_SMALL, "Phase") + 4);
    CHECK(body.x + PL_PIE_LEGEND_X + PL_PIE_R_PCT <= PL_PANEL_X + PL_PANEL_W - 4);
    /* KOS view: the widest event name before the per frame column, the widest value ("9999999" events, "99.99 ms") before the share column */
    int kw = 0;
    for (int p = 0; p < KP_PAIRS; p++) for (int i = 0; i < 2; i++) { const int w2 = font_width(FONT_SMALL, kp_pairs[p].name[i]); if (w2 > kw) kw = w2; }
    const int vw = font_width(FONT_SMALL, "99999999") > font_width(FONT_SMALL, "99.99 ms") ? font_width(FONT_SMALL, "99999999") : font_width(FONT_SMALL, "99.99 ms");
    CHECK(PL_KOS_NAME_X + (float)kw + 6 <= PL_KOS_R_VAL - (float)vw);
    CHECK(PL_KOS_R_SHARE - (float)font_width(FONT_SMALL, "100%") > PL_KOS_R_VAL + 4);
    CHECK(PL_KOS_R_VAL - (float)font_width(FONT_SMALL, "per frame") > PL_KOS_NAME_X + (float)font_width(FONT_SMALL, "Event") + 4);
    CHECK(body.x + PL_KOS_R_SHARE <= PL_PANEL_X + PL_PANEL_W - 4);
    CHECK(body.x + (float)font_width(FONT_SMALL, "Every counter read 0: this machine or emulator does not count them.") <= PL_PANEL_X + PL_PANEL_W - 4);
    CHECK(body.x + (float)font_width(FONT_SMALL, "Each pair is measured for 30 frames, then the next: a value is the last full pair.") <= PL_PANEL_X + PL_PANEL_W - 4);
    CHECK(body.x + (float)font_width(FONT_SMALL, "Stall rows are cycles the CPU spent waiting; they only tick while it is awake.") <= PL_PANEL_X + PL_PANEL_W - 4);
    CHECK(body.x + (float)font_width(FONT_SMALL, "measuring: Instruction cache misses + Operand cache misses, frame 30 of 30") <= PL_PANEL_X + PL_PANEL_W - 4);
    /* the header lines and the tab labels fit the panel */
    CHECK(24.0f + (float)font_width(FONT_SMALL, "CPU~ 100%  GPU 100%  RAM 100%  VRAM 100%  UPFAIL 99999  Tris 999999") + 4 <= PL_PANEL_X + PL_PANEL_W);
    CHECK(font_width(FONT_SMALL, "99.9 FPS  999.9 ms  FROZEN") + font_width(FONT_SMALL, "p95 999.9  max 999.9  min 999.9 ms") + 24 < PL_PANEL_X + PL_PANEL_W);
    CHECK(font_width(FONT_SMALL, "Memory") + 4 <= 96 && font_width(FONT_SMALL, "KOS") + 4 <= 96 && font_width(FONT_SMALL, "Pie") + 4 <= 96);
    CHECK(font_width(FONT_SMALL, "pad: hold LT+RT, X next view, Y freeze / resume (the counters stop)") + 24 <= PL_PANEL_X + PL_PANEL_W);
}

int main(int argc, char **argv) {
    windows();
    layout(argc > 1 ? argv[1] : NULL);
    if (failures) { printf("perf_window_test: %d failures\n", failures); return 1; }
    printf("perf_window_test: ok\n");
    return 0;
}
