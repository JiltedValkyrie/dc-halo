/* The "Collision + physics" phase (frame_profile.h FP_PHYSICS) split by caller, for the PHYSDIAG serial line (level.c physdiag_frame, docs/archive/build/PROFILING.md).
 * Diagnostics only: nothing here feeds gameplay. Portable (no KOS includes) so tests/phys_split_test.c links it with the host gcc.
 * Exclusive parts like frame_profile.h: entering a part charges the time since the last switch to the part that was running, so a trace made from
 * inside a mover step (or a vehicle's trace inside vehicles_frame) is counted once, under the innermost part. PS_OUT is everything outside the phase. */
#ifndef PHYS_SPLIT_H
#define PHYS_SPLIT_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dce_mem.h"

enum phys_part {
    PS_OUT,        /* not in FP_PHYSICS (never printed) */
    PS_PLAYER,     /* the player's body: player_walk_bip / move_body / the fall trace */
    PS_DEVICES,    /* devices_update: machines, doors, their activation spheres */
    PS_VEHICLES,   /* vehicles_frame: vehicle physics, vehicle AI, riders, guns, run-over */
    PS_SETTLE,     /* actor_settle: gravity ticks of the airborne actors that did not walk */
    PS_WALK,       /* actor_move_slot: an actor's walking step on the mover (bip_step) */
    PS_MOVE,       /* actor_move: the stateless move (steering probe fallback, a corpse with the mover off) */
    PS_PROBE,      /* ai_body_trace_for: the AI's body probes (corner skip, firing position reach, stuck detour) */
    PS_CORPSE,     /* corpse_move: a body's root motion slide */
    PS_TRACE,      /* world_trace / world_trace_n / world_trace_m: projectiles, shots, melee, explosions, pickups */
    PS_SIGHT,      /* world_trace_sight: the AI's line of sight (after the PVS gate) */
    PS_PARTS
};

typedef struct {
    uint64_t us[PS_PARTS];      /* microseconds charged to each part in the window */
    uint32_t calls[PS_PARTS];   /* times each part was entered from another part, the return into a caller after a nested part included */
    uint64_t last;              /* the time of the last switch */
    unsigned cur;               /* the part running now */
    unsigned frames;            /* frames in the window */
} phys_split_t;

static inline unsigned phys_split_enter(phys_split_t *s, unsigned part, uint64_t now) {
    unsigned old = s->cur;
    if (part >= PS_PARTS) part = PS_OUT;
    if (old < PS_PARTS && now >= s->last) s->us[old] += now - s->last;
    s->last = now;
    if (part != old) s->calls[part]++;
    s->cur = part;
    return old;
}

/* A new window: the running part is kept (a reset inside a part does not lose the switch back). */
static inline void phys_split_reset(phys_split_t *s, uint64_t now) {
    unsigned cur = s->cur;
    dce_memset(s, 0, sizeof(*s));
    s->cur = cur < PS_PARTS ? cur : PS_OUT;
    s->last = now;
}

/* The window as ms per frame and entries per frame, one line without a newline. Returns snprintf's count. */
static inline int phys_split_format(const phys_split_t *s, char *out, size_t size) {
    static const char *const name[PS_PARTS] = { "out", "plyr", "dev", "veh", "settle", "walk", "move", "probe", "corpse", "trace", "sight" };
    const double f = s->frames ? (double)s->frames : 1.0;
    uint64_t total = 0;
    for (unsigned i = PS_PLAYER; i < PS_PARTS; i++) total += s->us[i];
    int n = snprintf(out, size, "frames %u ms/frame %.2f:", s->frames, (double)total * 0.001 / f);
    for (unsigned i = PS_PLAYER; i < PS_PARTS && n >= 0 && (size_t)n < size; i++)
        n += snprintf(out + n, size - (size_t)n, " %s %.2f/%.1f", name[i], (double)s->us[i] * 0.001 / f, (double)s->calls[i] / f);
    return n;
}

#endif
