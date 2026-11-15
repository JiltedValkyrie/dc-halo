/* ENEMY FADE-IN (F-ENEMY-FADE-IN, her order 2026-11-15: "pop-in is rookie / unprofessional"; Halo: DCE DEPARTURE): a hostile actor that APPEARS in play in the campaign (a script spawn, an
 * encounter placed, a reinforcement) fades in over SFADE_S instead of popping, on the translucent list the death fade and the ENEMY HIDE veil already use (level.c placement_veil).
 * OpenCE has no spawn fade (a unit is created whole: objects.c object_new / ai actor placement; the only object fade is active camouflage, render_objects.c:584-593); the death fade
 * (corpse_fade_alpha) is the same kind of departure. Campaign only: FIREFIGHT, OUTPOST, a match and cutscenes keep their pop (her ruling), mesh swaps are not touched.
 *
 * Pure rule, host tested (tests/spawn_fade_test.c): the per slot state and its step. level.c owns which actors qualify (hostile, not seated, not in a vehicle) and the draw. */
#ifndef DCE_SPAWN_FADE_H
#define DCE_SPAWN_FADE_H

#include <stdint.h>

#define SFADE_S 0.5f              /* the ramp: the same length as the ENEMY HIDE veil (VEIL_FADE_S) */
#define SFADE_SETTLE_TICKS 30u    /* after a level load, a restored checkpoint or a new game, actors that show up in the first second (the level's own population) start drawn */

typedef struct { float alpha; uint32_t id; uint8_t valid; } sfade_t;

/* One actor, one update tick. `qualifies`: this actor can fade (a hostile, free standing actor in a campaign that is not a cutscene); calm: updates since the last reset
 * (saturating at SFADE_SETTLE_TICKS); dt: seconds of the tick. A new id (the slot's state invalid or another actor's) starts at 0 once the level has settled, else at 1; the
 * same id climbs dt / SFADE_S to 1. An actor that does not qualify is held at 1 and valid (so it does not fade when it starts to qualify, e.g. after a cutscene). */
static inline float sfade_step(sfade_t *s, uint32_t id, int qualifies, uint32_t calm, float dt) {
    if (!qualifies) { s->valid = 1; s->id = id; s->alpha = 1.0f; return 1.0f; }
    if (!s->valid || s->id != id) {
        s->valid = 1; s->id = id;
        s->alpha = calm >= SFADE_SETTLE_TICKS ? 0.0f : 1.0f;
        return s->alpha;
    }
    s->alpha += dt * (1.0f / SFADE_S);
    if (s->alpha > 1.0f) s->alpha = 1.0f;
    return s->alpha;
}

#endif
