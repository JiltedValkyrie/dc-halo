/* The player's grenade throw on the game's 30 Hz ticks, as OpenCE runs a unit's throw (units/units.c). Portable, host tested by tests/grenade_throw_test.c.
 * unit_throw_grenade_begin (:4482-4596) sets the unit's throw state (class slot 20, the third person "throw-grenade" clip) at frame 0 and the throw to wind_up; at frame 2 the grenade goes to the hand
 * (:5950-5952, unit_throw_grenade_move_to_hand :7887-7946); the clip's primary key frame releases it at full power (:10319-10324 -> unit_throw_grenade_release :11837-11947), the aim read at THAT tick (:5843,
 * :11877). Order inside a tick: unit_update before the biped's animation update, so a press on tick T reaches the key frame K on tick T + K - 1. The first person throw animation is render only
 * (interface/first_person_weapons.c:1886-1893). Leaving the throw early releases at power = in-hand ticks / (K + 1) (:4548-4550, :11903-11916); a death during the wind-up cancels it (:2847-2848).
 * The weapon is busy meanwhile: no weapon or grenade switch (:5742-5754), no fire or reload (:6007-6010). */
#ifndef DCE_GRENADE_THROW_H
#define DCE_GRENADE_THROW_H

#include <stdint.h>

#define GTHROW_HAND_FRAME 2u   /* the grenade in the hand (units.c:5986) */
#define GTHROW_KEY_FRAME 8u    /* the cyborg's "stand rifle throw-grenade" primary key frame (38 frames; its tag; the DCN2 bake keeps no key frames) */
enum { GTHROW_IDLE, GTHROW_WIND_UP, GTHROW_IN_HAND };
enum { GTHROW_EV_NONE, GTHROW_EV_RELEASE };
typedef struct { uint8_t state; uint32_t start; } gthrow_t;

static inline int gthrow_busy(const gthrow_t *t) { return t->state != GTHROW_IDLE; }
/* The press on tick `tick`: 1 the throw begins, 0 one is under way (holding the button never repeats it, units.c:5992). */
static inline int gthrow_begin(gthrow_t *t, uint32_t tick) {
    if (t->state != GTHROW_IDLE) return 0;
    t->state = GTHROW_WIND_UP;
    t->start = tick;
    return 1;
}
/* The tick the key frame releases the grenade. */
static inline uint32_t gthrow_release_tick(const gthrow_t *t) { return t->start + GTHROW_KEY_FRAME - 1u; }
/* Once a frame with the game's tick: GTHROW_EV_RELEASE on (or after, a long frame) the release tick, at full power. */
static inline int gthrow_step(gthrow_t *t, uint32_t tick) {
    if (t->state == GTHROW_IDLE) return GTHROW_EV_NONE;
    const uint32_t el = tick - t->start;
    if (t->state == GTHROW_WIND_UP && el >= GTHROW_HAND_FRAME) t->state = GTHROW_IN_HAND;
    if (t->state == GTHROW_IN_HAND && el >= GTHROW_KEY_FRAME - 1u) { t->state = GTHROW_IDLE; return GTHROW_EV_RELEASE; }
    return GTHROW_EV_NONE;
}
/* The throw is left early (a vehicle seat, a death): -1 nothing is released (the wind-up, before the hand); else the power 0..1 of the early release (in-hand ticks over K + 1). The throw ends either way. */
static inline float gthrow_interrupt(gthrow_t *t, uint32_t tick) {
    if (t->state == GTHROW_IDLE) return -1.0f;
    const uint32_t el = tick - t->start;
    t->state = GTHROW_IDLE;
    if (el < GTHROW_HAND_FRAME) return -1.0f;
    const float power = (float)(el - GTHROW_HAND_FRAME) / (float)(GTHROW_KEY_FRAME + 1u);
    return power > 1.0f ? 1.0f : power;
}

#endif
