/* balanced_near.h: OBJECT DETAIL BALANCED's near set of hostile characters (her request 2026-10-27 for v0.3.8 b6: "Balanced was only supposed to show
 * the nearest and/or currently targeted enemy as non-far LOD"). The pure rule shared by level.c balanced_near_frame / draw_models and the host test
 * (tests/test_balanced_near.py). No SH4ZAM (no vector math here: the caller passes squared distances), no KOS.
 *
 * Dreamcast departure (SH4 vertex cost, docs/PERF_NOTES.md "Balanced near set"). OpenCE picks every object's slot from its projected size alone:
 * models.c:1059-1064 render_model walks down while the projected diameter is below the slot's detail_cutoff_pixels (render_cameras.c:340-354 the
 * diameter, render_objects.c:456-471 object_get_level_of_detail_pixels). At OBJECT DETAIL BALANCED in gameplay the port instead draws a hostile
 * character's near geometry only when it is in this set; every other hostile character takes its far geometry (Halo's super low) whatever its size.
 * The set: the player's aim assist target (aim.c aim_find_c, level.c aim_cur.actor while aim_has) when it is hostile, then the nearest eligible
 * hostiles (a sight ray reached it lately, or it is within the near range) until BALANCED_NEAR_MAX. An actor that leaves the set keeps its near
 * geometry BALANCED_NEAR_HOLD_TICKS more (no flicker when two enemies swap places as nearest); so for up to 0.5 s more than BALANCED_NEAR_MAX can be
 * near. The swap is a plain mesh swap, no fade. */
#ifndef BALANCED_NEAR_H
#define BALANCED_NEAR_H

#include <stdint.h>

#define BALANCED_NEAR_MAX 2u            /* near hostiles a frame, the aimed one included */
#define BALANCED_NEAR_HOLD_TICKS 15u    /* 0.5 s of 30 Hz gameplay ticks */
#define BALANCED_ALLY_NEAR_MAX 4u       /* F-ALLY-NEAR-SET (her order 2026-11-27, campaign only): the player's allies get the same rule with 4 near, none aimed */

/* n actor slots. hostile[i]: a living hostile character (anything else is never near and loses its hold). eligible[i]: may be picked by distance
 * (seen lately or within the near range). dist2[i]: squared distance from the camera. aimed: the aim target's slot, -1 none (picked first when
 * hostile, eligible or not: aim assist already traced a clear line to it). now: the gameplay tick. held_until[i]: per slot state, the tick until
 * which the slot stays near (0 none; a value more than the hold ahead of now is stale, from before a tick reset, and is dropped). near[i] out: 1 draw
 * the near geometry. Returns how many were picked this frame (<= BALANCED_NEAR_MAX); the held ones are not counted. */
static inline unsigned balanced_near_pick_n(unsigned n, const uint8_t *hostile, const uint8_t *eligible, const float *dist2, int aimed, uint32_t now,
                                            uint32_t *held_until, uint8_t *near, unsigned max) {
    unsigned picked = 0;
    for (unsigned i = 0; i < n; i++) {
        near[i] = 0;
        if (!hostile[i] || (uint32_t)(held_until[i] - now) > BALANCED_NEAR_HOLD_TICKS) held_until[i] = 0;
    }
    if (aimed >= 0 && (unsigned)aimed < n && hostile[aimed]) {
        near[aimed] = 1;
        picked++;
    }
    while (picked < max) {   /* the nearest eligible ones not yet picked: BALANCED_NEAR_MAX passes over n, no sort */
        int best = -1;
        for (unsigned i = 0; i < n; i++)
            if (hostile[i] && eligible[i] && !near[i] && (best < 0 || dist2[i] < dist2[best])) best = (int)i;
        if (best < 0) break;
        near[best] = 1;
        picked++;
    }
    for (unsigned i = 0; i < n; i++) {
        if (near[i]) held_until[i] = now + BALANCED_NEAR_HOLD_TICKS;
        else if (held_until[i] && (int32_t)(held_until[i] - now) > 0) near[i] = 1;   /* left the set less than 0.5 s ago */
        else held_until[i] = 0;
    }
    return picked;
}

/* The hostile set: the aimed one and the nearest, BALANCED_NEAR_MAX in all. */
static inline unsigned balanced_near_pick(unsigned n, const uint8_t *hostile, const uint8_t *eligible, const float *dist2, int aimed, uint32_t now,
                                          uint32_t *held_until, uint8_t *near) {
    return balanced_near_pick_n(n, hostile, eligible, dist2, aimed, now, held_until, near, BALANCED_NEAR_MAX);
}

#endif
