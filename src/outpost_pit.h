/* OUTPOST contract 3 CRASH SITE river pocket (Halo: DCE DEPARTURE, OUTPOST only; her ruling 2026-10-29: "kill any enemy that enters the pit pocket"). The pocket lies behind the hand-placed
 * PIT_SHIELD wall (tools/assets/arena_bake.py: x 12.4, y -80 .. -69) west of the landing zone: floors 55.3 .. 56.9 under a bank of 57.9 and over. The shield stops a body inside the barrier; an enemy that
 * is already outside it can walk round the wall's north end and in, where it is stuck for good and the wave would wait for it. This box is that pocket, feet only (a body on the bank over it is not in it);
 * level.c firefight_killz kills an enemy in it as it kills one under the kill floor (the normal death event: the wave counts it, no extra score path). The box stays out of the lane spawns (y -80 .. -78).
 * Portable (no KOS), host tested by tests/outpost_pit_test.c. */
#ifndef DCE_OUTPOST_PIT_H
#define DCE_OUTPOST_PIT_H

#define OPT_CONTRACT 3u
#define OPT_X0 6.0f      /* wu: the box, x y z (feet) */
#define OPT_X1 12.4f     /* the shield's x */
#define OPT_Y0 -78.0f
#define OPT_Y1 -70.0f
#define OPT_Z0 50.0f
#define OPT_Z1 57.4f     /* over the highest pocket floor (56.9), under the bank (57.9) */

static inline int opt_in_pocket(unsigned contract, const float feet[3]) {
    return contract == OPT_CONTRACT && feet[0] > OPT_X0 && feet[0] < OPT_X1 && feet[1] > OPT_Y0 && feet[1] < OPT_Y1 && feet[2] > OPT_Z0 && feet[2] < OPT_Z1;
}

#endif
