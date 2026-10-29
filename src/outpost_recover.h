/* OUTPOST ledge recovery (Halo: DCE DEPARTURE, OUTPOST only; the campaign and FIREFIGHT are unchanged). Tester report b8, contract 3 CRASH SITE: "I can walk off the short waterfall and not climb back".
 * OpenCE's slope limit and the biped mover are not touched (collision.c, bipmove.c stay as they are: no step-up, no invented climb): a surface steeper than the limit is simply not walkable in
 * the original either. The port's arenas are cut out of whole levels, so a player can drop onto a low pocket the level never meant him to be stuck in. This is the way out, and only that:
 * the player stands (or presses at the ledge) on ground more than ORC_DROP_WU under a ledge point he stood on in the last ORC_TRAIL_S seconds, within ORC_NEAR_WU of it across the floor, and
 * gains no height for ORC_STUCK_S: he is put back on that ledge point. No fade and no camera pop (the position is set, as the kill floor does), a banner line, and ORC_COOLDOWN_S before it can
 * act again, so it is no teleport. He walking away from the ledge, climbing to within ORC_BACK_WU of it, or leaving the ground (a jump, a fall) starts the count again.
 * Portable (no KOS), host tested by tests/outpost_recover_test.c; level.c firefight_recover_tick feeds it. */
#ifndef DCE_OUTPOST_RECOVER_H
#define DCE_OUTPOST_RECOVER_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"

#define ORC_DROP_WU 2.0f        /* wu (6 m): the drop under a ledge point that counts */
#define ORC_NEAR_WU 8.0f        /* wu: he stays this near the ledge point across the floor, else he walked away and the count is off */
#define ORC_BACK_WU 1.0f        /* wu: this near the ledge's height again, he is back up */
#define ORC_RISE_WU 0.5f        /* wu: height gained that counts as a climb in progress (the count starts over) */
#define ORC_STUCK_S 4.0f        /* seconds low, near the ledge and gaining no height */
#define ORC_COOLDOWN_S 20.0f    /* seconds between two recoveries */
#define ORC_TRAIL 16u           /* grounded samples kept ... */
#define ORC_SAMPLE_S 0.5f       /* ... one every this many seconds: the last ORC_TRAIL_S seconds */
#define ORC_TRAIL_S ((float)ORC_TRAIL * ORC_SAMPLE_S)

typedef struct {
    float trail[ORC_TRAIL][3];   /* grounded feet positions, newest first */
    unsigned trail_n;
    float sample_left;
    float ledge[3];              /* the ledge point of the drop being watched (dropped) */
    uint8_t dropped;
    float low_t, best_z, cooldown;
} orc_t;

static inline void orc_reset(orc_t *o) { memset(o, 0, sizeof(*o)); }

static inline void orc_trail_clear(orc_t *o, const float feet[3]) {
    o->trail_n = 1; memcpy(o->trail[0], feet, 12); o->sample_left = ORC_SAMPLE_S;
}

/* One tick of dt seconds with the player's feet and whether he stands on ground. Returns 1 the tick a recovery is due: out[] is the ledge point to put him on. */
static inline int orc_step(orc_t *o, float dt, const float feet[3], int grounded, float out[3]) {
    if (o->cooldown > 0.0f) o->cooldown -= dt;
    if (!grounded) return 0;   /* a jump or a fall: nothing counts while he is in the air */
    if (!o->dropped) {
        if (!o->trail_n) { orc_trail_clear(o, feet); return 0; }
        for (unsigned i = 0; i < o->trail_n; i++) {   /* the newest sample that is more than the drop above him and still near him across the floor */
            if (o->trail[i][2] - feet[2] > ORC_DROP_WU &&
                shz_vec2_distance_sqr(shz_vec2_init(o->trail[i][0], o->trail[i][1]), shz_vec2_init(feet[0], feet[1])) <= ORC_NEAR_WU * ORC_NEAR_WU) {
                memcpy(o->ledge, o->trail[i], 12); o->dropped = 1; o->low_t = 0.0f; o->best_z = feet[2];
                return 0;
            }
        }
        if ((o->sample_left -= dt) <= 0.0f) {
            o->sample_left = ORC_SAMPLE_S;
            const unsigned keep = o->trail_n < ORC_TRAIL ? o->trail_n : ORC_TRAIL - 1u;
            memmove(o->trail[1], o->trail[0], keep * sizeof(o->trail[0]));
            memcpy(o->trail[0], feet, 12);
            o->trail_n = keep + 1u;
        }
        return 0;
    }
    if (feet[2] >= o->ledge[2] - ORC_BACK_WU ||
        shz_vec2_distance_sqr(shz_vec2_init(o->ledge[0], o->ledge[1]), shz_vec2_init(feet[0], feet[1])) > ORC_NEAR_WU * ORC_NEAR_WU) {
        o->dropped = 0; orc_trail_clear(o, feet);   /* back up, or walked away: the watch ends */
        return 0;
    }
    if (feet[2] > o->best_z + ORC_RISE_WU) { o->best_z = feet[2]; o->low_t = 0.0f; return 0; }   /* he is climbing: start over */
    if ((o->low_t += dt) < ORC_STUCK_S || o->cooldown > 0.0f) return 0;
    memcpy(out, o->ledge, 12);
    o->dropped = 0; o->low_t = 0.0f; o->cooldown = ORC_COOLDOWN_S;
    orc_trail_clear(o, out);
    return 1;
}

#endif
