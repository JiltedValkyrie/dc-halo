/* SPAWN CAP (her ruling 2026-11-02, Halo: DCE DEPARTURE for the spawn hitch): at most SPAWN_CAP_UNITS new bodies per populate_actors of the campaign's tick refresh. The row is alive at the ai_place
 * (campaign_ack, ai_living_count unchanged at that VM point); only its body waits. No queue and nothing saved: what waits is an alive row with no body. Exempt: load, riders, runtime rows, a unit that has a record. */
#ifndef SPAWN_CAP_H
#define SPAWN_CAP_H

#define SPAWN_CAP_UNITS 2u
#define SPAWN_CAP_WAIT_TICKS 2u   /* the refresh while a body waits; else every 8 */

/* 1: this body is made now. capped: this call is the tick refresh; exempt: see above; *made: the new bodies of this call; *waiting set when one must wait. */
static inline int spawn_cap_allow(int capped, int exempt, unsigned *made, int *waiting) {
    if (!capped || exempt) return 1;
    if (*made >= SPAWN_CAP_UNITS) { *waiting = 1; return 0; }
    ++*made;
    return 1;
}

#endif
