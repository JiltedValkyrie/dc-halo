/* The trigger of an AI fighter pilot (the Banshee): OpenCE's actor fire-state machine (none / holding / bursting / pausing, with its timers) for a fixed gun, as a pure,
 * host-testable unit (tests/banshee_pilot_fire_test.c includes this file). level.c vehicle_pilot_fire feeds it one tick of inputs and owns the gameplay side.
 *
 * OpenCE ai/actor_combat.c (CONFIRMED by reading it; ai_fire.h is the infantry form of the same machine):
 *   :1640-1660  per tick, first: fire_state_timer, trigger_delay_timer, special_fire_delay count down; current_fire_target_timer++ while a fire target exists
 *   :1662-1701  only while NOT bursting: the fire target is re-read; a changed target restarts the target timer at 0 (after the increment above)
 *   :1763-1832  not bursting: the special fire roll (delay <= 0, deny attempts <= 0, enable situation :330-334 = a fire target that is a clear enemy prop and the actor is a
 *               vehicle gunner): needs NO strafe charge and NO alignment; sets the delay, and chance + allow (:1058-1090) makes the NEXT burst secondary, deny attempts 3
 *   :1958-2033  the firing decision: no fire target = no fire; bursting = fire (range and alignment are not asked again); else fire needs the range, and a weapon vector
 *               short of the aim only sets hold_burst_start; no fire = state none
 *   :2065-2131  none -> holding (first burst delay, :622-655, a Banshee pilot's is [0,0] and not immediate: holding for a tick), bursting -> pausing the tick the timer is 0
 *               (no shot that tick), holding / pausing -> bursting at timer 0 unless hold_burst_start
 *   :1207-1212  actor_start_burst: next_burst_secondary survives only if the allow rule still holds; :1196-1471 pattern, duration (short)(x * 30), damage modifier
 *   :586-620    actor_start_pause: random(burst separation) x the team row x the pattern's, (short)(x * 30)
 *   :2371-2404  the primary trigger is pulsed: every max(2, (short)rint(30 / (rate of fire x team row x pattern))) ticks
 *   action_charge.c:141-150  deny attempts count down once per strafing charge that begins
 * Dreamcast adaptations: the fire target "visible enemy prop" is the pilot's target existing (no prop table); the allow rule is level.c's (no prop table either).
 * A burst of D ticks fires on its D ticks, pauses from the tick after (timer S), and the next burst starts S ticks later: lastfire + 1 + S. */
#ifndef PILOT_FIRE_H
#define PILOT_FIRE_H

#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include <stdint.h>
#include "weapon.h"

#define PF_NO_TARGET (-3)
enum { PF_NONE, PF_HOLDING, PF_BURSTING, PF_PAUSING };

typedef struct {
    int16_t timer, special, pulse, clock, target;   /* fire_state_timer, special_fire_delay, trigger_delay_timer, current_fire_target_timer, current_fire_target (PF_NO_TARGET none) */
    uint8_t state, sec, next_sec, pat, deny, was_strafe, started;   /* sec: the burst in progress is secondary; pat: 0 none, 1 new target, 2 moving; started: this tick began a burst */
    float damage_mod;                                               /* the burst damage modifier of the burst that started this tick */
} pilot_fire_t;

typedef struct {
    float (*random)(void *user);   /* 0..1 */
    int (*allow)(void *user);      /* actor_combat_allow_special_fire_situation */
    void *user;
} pf_ops_t;

typedef struct {
    const wpn_ai_fire_t *p;
    int exists, target;                       /* a fire target exists (a prop); its identity */
    int in_range, aligned, strafe, moving;    /* in firing range; the weapon vector on the aim; the strafing charge; |velocity|^2 > 1 wu per tick */
    float rate_of_fire_row, burst_separation_row, new_target_delay_row;   /* the difficulty rows of the pilot's team */
} pf_in_t;

static inline void pilot_fire_reset(pilot_fire_t *s) {
    s->timer = s->special = s->pulse = s->clock = 0;
    s->target = PF_NO_TARGET;
    s->state = s->sec = s->next_sec = s->pat = s->deny = s->was_strafe = s->started = 0;
    s->damage_mod = 0.0f;
}

static inline const wpn_ai_pattern_t *pf_pattern(const pilot_fire_t *s, const wpn_ai_fire_t *p) {
    return s->pat == 1 ? &p->new_target : s->pat == 2 ? &p->moving : NULL;
}

static inline int16_t pf_ticks(float seconds) { return seconds <= 0.0f ? (int16_t)0 : seconds > 1000.0f ? (int16_t)30000 : (int16_t)(seconds * 30.0f); }   /* (short)(x * TICKS_PER_SECOND) */

static inline float pf_range(const pf_ops_t *o, float lo, float hi) { return shz_lerpf(lo, hi, o->random(o->user)); }

/* One tick. Returns the triggers held: bit 0 primary, bit 1 secondary. */
static inline int pilot_fire_step(pilot_fire_t *s, const pf_in_t *in, const pf_ops_t *o) {
    const wpn_ai_fire_t *p = in->p;
    s->started = 0;
    if (s->timer > 0) s->timer--;
    if (s->pulse > 0) s->pulse--;
    if (s->special > 0) s->special--;
    if (s->target != PF_NO_TARGET && s->clock < 32000) s->clock++;
    if (!s->was_strafe && in->strafe && s->deny > 0) s->deny--;   /* action_charge.c:146-150 */
    s->was_strafe = (uint8_t)(in->strafe != 0);
    if (s->state != PF_BURSTING) {   /* :1662-1701 */
        const int target = in->exists ? in->target : PF_NO_TARGET;
        if (target != s->target) s->clock = 0;
        s->target = (int16_t)target;
    }
    const int has_target = s->target != PF_NO_TARGET;
    if (p->special_fire_mode == WPN_SPECIAL_SECONDARY_TRIGGER && s->state != PF_BURSTING && s->special <= 0 && s->deny <= 0 && has_target) {   /* :1763-1832 */
        s->special = pf_ticks(10.0f + 1.5f * o->random(o->user));   /* the banshee pilot actv special fire delay 10 s (halotags a30; weapons.bin does not carry it) */
        if (o->allow(o->user)) { s->deny = 3; s->next_sec = 1; }   /* special fire chance 1.0, strafing situation */
    }
    int fire = 0, hold = 0;   /* :1958-2033 */
    if (!has_target) fire = 0;
    else if (s->state == PF_BURSTING) fire = 1;
    else { fire = in->in_range; hold = fire && !in->aligned; }
    if (!fire) s->state = PF_NONE;
    int next = -1;
    switch (s->state) {
    case PF_NONE: if (fire) next = PF_HOLDING; break;
    case PF_BURSTING: if (s->timer == 0) next = PF_PAUSING; break;
    default: if (!hold && s->timer == 0) next = PF_BURSTING; break;   /* holding, pausing */
    }
    if (next == PF_HOLDING) s->timer = pf_ticks(pf_range(o, p->first_burst_delay_lo, p->first_burst_delay_hi));
    else if (next == PF_BURSTING) {   /* actor_start_burst */
        if (s->next_sec && !o->allow(o->user)) s->next_sec = 0;   /* :1207-1212 */
        s->sec = s->next_sec; s->next_sec = 0;
        s->pat = (uint8_t)((float)s->clock < p->new_target_pattern_time * in->new_target_delay_row * 30.0f ? 1 : in->moving ? 2 : 0);
        const wpn_ai_pattern_t *pat = pf_pattern(s, p);
        float duration = pf_range(o, p->burst_duration_lo, p->burst_duration_hi);
        if (pat && pat->duration != 0.0f) duration *= pat->duration;
        s->timer = pf_ticks(duration);
        s->damage_mod = p->weapon_damage_modifier > 0.0f ? p->weapon_damage_modifier : 0.0f;
        if (s->sec && p->special_damage_modifier > 0.0f) s->damage_mod *= p->special_damage_modifier;
        s->started = 1;
    } else if (next == PF_PAUSING) {   /* actor_start_pause */
        const wpn_ai_pattern_t *pat = pf_pattern(s, p);
        float sep = pf_range(o, p->burst_separation_lo, p->burst_separation_hi) * in->burst_separation_row;
        if (pat && pat->separation != 0.0f) sep *= pat->separation;
        s->timer = pf_ticks(sep);
    }
    if (next >= 0) s->state = (uint8_t)next;
    if (s->state != PF_BURSTING) return 0;
    if (s->sec) return 2;   /* :2328 a secondary burst fires only the secondary, no trigger delay */
    if (s->pulse > 0) return 0;
    const wpn_ai_pattern_t *pat = pf_pattern(s, p);
    float rof = p->rate_of_fire * in->rate_of_fire_row;
    if (pat && pat->rate_of_fire > 0.0f) rof *= pat->rate_of_fire;   /* :2398 */
    const int delay = rof > 0.0f ? (int)lrintf(30.0f / rof) : 0;   /* fast_ftol rounds to nearest (cseries.h:335-343) */
    s->pulse = (int16_t)(p->rate_of_fire > 0.0f ? (delay < 2 ? 2 : delay) : 0);
    return 1;
}

#endif
