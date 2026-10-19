/* Host test for src/perf_counters.h: the counters add, snapshot and reset, and a second translation unit shares the same instance. */
#include <stdio.h>
#include "perf_counters.h"

void perf_counters_other_tu(void);

int main(void) {
    perf_counters_t snap;
    int failures = 0;
    perf_counters_read_reset(NULL);
    PERF_ADD(trace_sight); PERF_ADD(trace_sight); PERF_ADD(trace_pick);
    perf_counters_other_tu();
    perf_counters_read_reset(&snap);
    if (snap.trace_sight != 3 || snap.trace_pick != 1 || snap.script_preds != 1 || snap.trace_fire != 0) {
        printf("snapshot wrong: sight %u pick %u preds %u fire %u\n", snap.trace_sight, snap.trace_pick, snap.script_preds, snap.trace_fire);
        failures++;
    }
    perf_counters_read_reset(&snap);
    if (snap.trace_sight || snap.trace_pick || snap.script_preds) { printf("not reset\n"); failures++; }
    printf(failures ? "FAILED\n" : "ok\n");
    return failures != 0;
}
