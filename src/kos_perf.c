/* The Dreamcast side of kos_perf_core.h: KOS perf_cntr_* on PRFC0 / PRFC1 (kernel/arch/dreamcast/include/dc/perfctr.h). KOS keeps PRFC0 as its nanosecond timer
 * (perf_cntr_timer_enable at kernel init); starting an event on it takes the counter over, so kp_hw_stop gives it back (the way perf_monitor_exit does). Only reached while
 * DEBUG INFO is VERBOSE and the panel is up: with the overlay off nothing here runs.
 * The game's clocks do not read PRFC0: timer_ms/us/ns_gettime64 (include/kos/timer.h) go through timer_gettimespec -> __dreamcast_get_ticks
 * (kernel/arch/dreamcast/kernel/timer.c), which reads TMU2. The only reader of PRFC0 is perf_cntr_timer_ns (kernel/perfctr.c), which the game never calls
 * (tests/test_perf_window.py pins that), so taking PRFC0 and giving it back cleared changes no gameplay or audio clock. */
#include <dc/perfctr.h>
#include "kos_perf_core.h"
#include "dce_mem.h"

_Static_assert(PMCR_INSTRUCTION_ISSUED_MODE == 0x13 && PMCR_FPU_INSTRUCTION_ISSUED_MODE == 0x15, "kp_pairs event numbers");
_Static_assert(PMCR_INSTRUCTION_CACHE_MISS_MODE == 0x08 && PMCR_OPERAND_CACHE_MISS_MODE == 0x0f, "kp_pairs event numbers");
_Static_assert(PMCR_BRANCH_ISSUED_MODE == 0x10 && PMCR_BRANCH_TAKEN_MODE == 0x11, "kp_pairs event numbers");
_Static_assert(PMCR_PIPELINE_FREEZE_BY_ICACHE_MISS_MODE == 0x24 && PMCR_PIPELINE_FREEZE_BY_DCACHE_MISS_MODE == 0x25, "kp_pairs event numbers");
_Static_assert(PMCR_PIPELINE_FREEZE_BY_FPU_MODE == 0x29 && PMCR_PIPELINE_FREEZE_BY_BRANCH_MODE == 0x27, "kp_pairs event numbers");

void kp_hw_start(unsigned event0, unsigned event1) {
    perf_cntr_start(PRFC0, (perf_cntr_event_t)event0, PMCR_COUNT_CPU_CYCLES);
    perf_cntr_start(PRFC1, (perf_cntr_event_t)event1, PMCR_COUNT_CPU_CYCLES);
}

void kp_hw_stop(void) {
    perf_cntr_stop(PRFC1);
    perf_cntr_clear(PRFC1);
    perf_cntr_timer_enable();   /* PRFC0 back to PMCR_ELAPSED_TIME_MODE: clears and restarts it, as KOS init did */
}

void kp_hw_read(uint64_t out[2]) {
    out[0] = perf_cntr_count(PRFC0);
    out[1] = perf_cntr_count(PRFC1);
}
