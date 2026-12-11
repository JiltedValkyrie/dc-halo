#ifndef KOS_PERF_CORE_H
#define KOS_PERF_CORE_H
/* The KOS view of the VERBOSE perf panel: the two SH4 performance counters (KOS kernel/arch/dreamcast/include/dc/perfctr.h, PRFC0 and PRFC1) read once a frame while the panel is open.
 * Only two counters exist, so the events are measured in pairs, one pair at a time for KP_PAIR_FRAMES frames, and the panel keeps the last result of every pair.
 * Pure logic: the three kp_hw_* calls (src/kos_perf.c on the Dreamcast, a stub in tests/kos_perf_test.c) are the only contact with the hardware. Diagnostic only, nothing in the game reads it.
 * Event numbers are the SH7750 PMCR modes KOS names in perfctr.h (PMCR_*_MODE values), kept as numbers so this header needs no KOS include; kos_perf.c checks them against the KOS enum. */
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define KP_PAIRS 5
#define KP_PAIR_FRAMES 30       /* frames a pair is measured for before the next one starts */
#define KP_CYCLES_PER_MS 200000u /* 200 MHz CPU: PMCR_COUNT_CPU_CYCLES counts one per 5 ns */

typedef struct { const char *name[2]; uint8_t event[2]; uint8_t cycles[2]; } kp_pair_t;   /* cycles[i]: event i counts CPU cycles (else a quantity) */

static const kp_pair_t kp_pairs[KP_PAIRS] = {
    { { "Instructions issued",       "FPU instructions issued"   }, { 0x13, 0x15 }, { 0, 0 } },   /* PMCR_INSTRUCTION_ISSUED_MODE, PMCR_FPU_INSTRUCTION_ISSUED_MODE */
    { { "Instruction cache misses",  "Operand cache misses"      }, { 0x08, 0x0f }, { 0, 0 } },   /* PMCR_INSTRUCTION_CACHE_MISS_MODE, PMCR_OPERAND_CACHE_MISS_MODE */
    { { "Branches issued",           "Branches taken"            }, { 0x10, 0x11 }, { 0, 0 } },   /* PMCR_BRANCH_ISSUED_MODE, PMCR_BRANCH_TAKEN_MODE */
    { { "Stall: instruction cache",  "Stall: operand cache"      }, { 0x24, 0x25 }, { 1, 1 } },   /* PMCR_PIPELINE_FREEZE_BY_ICACHE_MISS_MODE, ..._DCACHE_MISS_MODE */
    { { "Stall: FPU",                "Stall: branch"             }, { 0x29, 0x27 }, { 1, 1 } },   /* PMCR_PIPELINE_FREEZE_BY_FPU_MODE, PMCR_PIPELINE_FREEZE_BY_BRANCH_MODE */
};

typedef struct { uint64_t count[2]; uint64_t ns; uint32_t frames; uint8_t valid; } kp_result_t;
typedef struct {
    kp_result_t res[KP_PAIRS];
    uint64_t base_ns;
    uint32_t frames;       /* frames of the current pair so far */
    uint8_t cur, running;
} kp_t;

/* The hardware, one pair at a time. kp_hw_start clears both counters and starts them (perf_cntr_start does the clear); kp_hw_stop stops both and hands PRFC0 back to the KOS
 * nanosecond timer, which perf_cntr_start took over. */
void kp_hw_start(unsigned event0, unsigned event1);
void kp_hw_stop(void);
void kp_hw_read(uint64_t out[2]);

static inline void kp_arm(kp_t *k, uint64_t now_ns) {
    kp_hw_start(kp_pairs[k->cur].event[0], kp_pairs[k->cur].event[1]);
    k->base_ns = now_ns;
    k->frames = 0;
}

/* Start the counters, keeping the stored pair results (the view was left and came back, or a freeze or a pause ended). */
static inline void kp_resume(kp_t *k, uint64_t now_ns) {
    k->running = 1;
    kp_arm(k, now_ns);
}

static inline void kp_begin(kp_t *k, uint64_t now_ns) {
    dce_memset(k, 0, sizeof(*k));
    kp_resume(k, now_ns);
}

static inline void kp_end(kp_t *k) {
    if (!k->running) return;
    kp_hw_stop();
    k->running = 0;
}

/* The current pair starts over (a pause or a hitch in the panel's own sampling would pollute it). */
static inline void kp_restart_pair(kp_t *k, uint64_t now_ns) {
    if (k->running) kp_arm(k, now_ns);
}

/* One rendered frame ended at now_ns. After KP_PAIR_FRAMES the pair's counts are stored and the next pair starts. */
static inline void kp_frame(kp_t *k, uint64_t now_ns) {
    if (!k->running) return;
    if (++k->frames < KP_PAIR_FRAMES) return;
    kp_result_t *r = &k->res[k->cur];
    kp_hw_read(r->count);
    r->ns = now_ns - k->base_ns;
    r->frames = k->frames;
    r->valid = 1;
    k->cur = (uint8_t)((k->cur + 1) % KP_PAIRS);
    kp_arm(k, now_ns);
}

/* Per frame values. A quantity: events per frame. Cycles: milliseconds per frame and the share of the measured wall time (the counters tick only while the CPU is awake,
 * so a frame that sleeps in the vblank wait reads lower than its wall time). Both x100 for the panel's two-decimal text. */
static inline uint32_t kp_per_frame_x100(const kp_result_t *r, unsigned i, unsigned cycles) {
    if (!r->valid || !r->frames) return 0;
    const uint64_t v = r->count[i] * 100u;
    return (uint32_t)(cycles ? v / ((uint64_t)KP_CYCLES_PER_MS * r->frames) : v / r->frames);
}
static inline uint32_t kp_share_pct(const kp_result_t *r, unsigned i) {
    if (!r->valid || !r->ns) return 0;
    const uint64_t pct = r->count[i] * 5u * 100u / r->ns;   /* cycles * 5 ns over the wall ns */
    return pct > 100u ? 100u : (uint32_t)pct;
}
/* Both counters read zero over a whole pair: the hardware (or the emulator) does not count. */
static inline int kp_dead(const kp_result_t *r) { return r->valid && !r->count[0] && !r->count[1]; }

#endif
