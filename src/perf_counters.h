/* Per-frame sim cost counters for the M8 perf work (docs/plans/PERF_PLAN.md phase 0). Portable: no KOS includes, so the host tests
 * link it. One u32 add per site, always compiled; level.c reads and resets them once per rendered frame and shows them on the
 * VERBOSE overlay. They never feed gameplay. */
#ifndef PERF_COUNTERS_H
#define PERF_COUNTERS_H
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

typedef struct {
    uint32_t trace_sight;    /* gameplay.c sense() and attack(): target visibility rays cast (after the PVS gate, PERF_PLAN phase 6) */
    uint32_t trace_fire;     /* gameplay.c fire_line_clear(): line of fire evaluations per bursting tick (friend pills, no world trace since phase 6) */
    uint32_t trace_steer;    /* ai.c steer(): corner-cut test */
    uint32_t trace_pick;     /* ai.c pick_position(): one per firing position candidate */
    uint32_t trace_move;     /* level.c actor_move(): a body sweep (slide plus ground) */
    uint32_t trace_proj;     /* gameplay.c find_hit(): projectile and shot world sweep */
    uint32_t trace_player;   /* level.c: the player's body sweeps */
    uint32_t script_preds;   /* campaign.c: WAIT predicate evaluations */
} perf_counters_t;

/* Weak so a host test that links only some of the sources still finds one shared instance. */
perf_counters_t perf_counters __attribute__((weak));
#define PERF_ADD(f) (perf_counters.f++)

static inline void perf_counters_read_reset(perf_counters_t *out) {
    if (out) *out = perf_counters;
    dce_memset(&perf_counters, 0, sizeof(perf_counters));
}

#endif
