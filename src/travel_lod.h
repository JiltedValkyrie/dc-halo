/* #373 fast-travel collision LOD (her design 2026-11-14, campaign only; Halo: DCE DEPARTURE for performance: OpenCE steps every biped's physics every tick, bipeds.c biped_update).
 * Portable (no KOS), host tested by tests/test_travel_lod_373.py. level.c travel_lod_frame turns it on while the player rides faster than TRAVEL_LOD_SPEED; actor_move_travel asks
 * travel_lod_every how many ticks apart an actor's mover step runs, from the gap between its feet and the vehicle's bounding sphere. The run-over push never asks. */
#ifndef TRAVEL_LOD_H
#define TRAVEL_LOD_H

#include "finite_f32.h"

#define TRAVEL_LOD_SPEED 0.15f       /* wu/tick (4.5 wu/s): half a Warthog's top speed */
#define TRAVEL_LOD_NEAR 1.0f         /* wu of gap to the vehicle's bounding sphere: every tick inside it */
#define TRAVEL_LOD_POP_FAR 4.0f      /* infection / carrier forms: every 2nd tick from TRAVEL_LOD_NEAR, every 4th beyond this gap */
#define TRAVEL_LOD_FAR 6.0f          /* every other actor: every 2nd tick beyond this gap */

/* gap: wu between the actor's feet and the vehicle's bounding sphere (negative inside it); pop_form: an infection or carrier form; seated: riding or held in a seat. 1 = every tick. */
static inline unsigned travel_lod_every(float gap, int pop_form, int seated) {
    if (seated || !finite_f32(gap) || gap < TRAVEL_LOD_NEAR) return 1u;   /* a NaN or an infinity counts as near (bit test: -ffast-math folds a NaN compare) */
    if (pop_form) return gap < TRAVEL_LOD_POP_FAR ? 2u : 4u;
    return gap < TRAVEL_LOD_FAR ? 1u : 2u;
}
/* 1 when the actor in `slot` skips its mover step on `tick` (the slot staggers the skipped ticks so the steps spread over the frames). */
static inline int travel_lod_skip(unsigned every, unsigned tick, unsigned slot) { return every > 1u && (tick + slot) % every != 0u; }

#endif
