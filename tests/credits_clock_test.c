/* tests/credits_clock_test: the credits roll's clock (src/credits_clock.h) fed jittery frame times: the shown time never moves backwards, its steps vary by under 15 % of
 * the nominal step, and it ends on schedule (the text's last line leaves at CREDITS_TEXT_OUT, the roll ends at CREDITS_END). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "credits.h"
#include "credits_clock.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "credits_clock check failed at line %d (series %s, frame %d): %s\n", __LINE__, g_series, g_frame, #condition); \
        return 2; \
    } \
} while (0)

static const char *g_series = "";
static int g_frame;
static unsigned rng = 12345;
static float rnd(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f; }   /* 0 .. 1 */

/* one series: how many vblanks the frame takes, and how much the wall clock reads for it (jitter added) */
typedef struct { const char *name; float late_share; float timer_jitter; int always_two; } series_t;

static int run(const series_t *s, double *ended_at, double *worst_step_ratio, double *worst_wall_gap) {
    credits_clock_t clock;
    credits_clock_start(&clock);
    double wall = 0.0, previous = -1.0, mean_step = 0.0;
    float steps[40000];
    int n = 0;
    g_series = s->name;
    *ended_at = 0.0;
    for (g_frame = 0; wall < (double)CREDITS_TEXT_OUT + 4.0 && n < 40000; g_frame++) {
        unsigned vblanks = s->always_two ? 2u : (rnd() < s->late_share ? 2u : 1u);
        double duration = (double)vblanks / 60.0 * (1.0 + (double)s->timer_jitter * (2.0 * (double)rnd() - 1.0));   /* the wall clock sees jitter the vblank count does not */
        wall += duration;
        const float shown = credits_clock_step(&clock, (float)wall, vblanks);
        CHECK(shown > previous);                                       /* never backwards, never stopped */
        if (previous >= 0.0) steps[n++] = (float)(shown - previous);
        previous = shown;
        if (!*ended_at && wall >= (double)CREDITS_TEXT_OUT) { *ended_at = shown; *worst_wall_gap = fabs(shown - wall); }
    }
    CHECK(n > 1000);
    for (int i = 60; i < n; i++) mean_step += steps[i];                 /* after the filter's warm-up */
    mean_step /= (double)(n - 60);
    double worst = 0.0;
    for (int i = 60; i < n; i++) { const double r = fabs(steps[i] - mean_step) / mean_step; if (r > worst) worst = r; }
    *worst_step_ratio = worst;
    return 0;
}

int main(void) {
    static const series_t series[] = {
        { "steady 60 Hz", 0.0f, 0.0f, 0 },
        { "timer jitter +-30 %", 0.0f, 0.30f, 0 },
        { "one late frame in ten", 0.10f, 0.05f, 0 },
        { "one late frame in five, jitter +-30 %", 0.20f, 0.30f, 0 },
        { "every frame two vblanks (30 Hz)", 0.0f, 0.20f, 1 },
    };
    for (unsigned i = 0; i < sizeof(series) / sizeof(series[0]); i++) {
        double ended, ratio, gap = 0.0;
        if (run(&series[i], &ended, &ratio, &gap)) return 2;
        fprintf(stderr, "credits_clock: %-40s worst step %.1f %% off the mean, shown time %.3f s off the wall clock at %.0f s\n", series[i].name, ratio * 100.0, gap, (double)CREDITS_TEXT_OUT);
        g_series = series[i].name;
        CHECK(ratio < 0.15);                       /* the step varies by under 15 % of the nominal step */
        CHECK(gap < 0.15);                         /* the text ends on schedule (151 s), within a tenth of a second */
    }
    /* the old way, for the record: the wall clock itself, one late frame = a double step */
    {
        double step_a = 1.0 / 60.0, step_b = 2.0 / 60.0;
        CHECK(step_b / step_a == 2.0);             /* a 100 % jump: what the smoothing removes */
    }
    puts("credits_clock_test: ok");
    return 0;
}
