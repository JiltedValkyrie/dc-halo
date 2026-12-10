/* The AI fire model of one actor: OpenCE's burst state machine (holding -> first burst delay -> bursting -> pausing), its burst
 * geometry and its trigger cadence, as a pure, pointer-free, host-testable unit. gameplay.c owns the actor; this file owns the numbers.
 *
 * OpenCE source (ai/actor_combat.c, all CONFIRMED by reading it):
 *   :1641-1660   per tick: fire_state_timer, trigger_delay_timer count down; current_fire_target_timer counts up
 *   :2065-2131   the state changes (none -> holding -> bursting <-> pausing; no fire decision -> none, :2033)
 *   :622-655     actor_start_first_burst_delay: random(first burst delay) ticks (override_firing_restrictions: none; the port has no such order)
 *   :1196-1471   actor_start_burst: pattern (berserk, else new target, else moving), burst duration, burst error (projectile error x
 *                difficulty x pattern), damage modifier, burst origin / return geometry (x difficulty burst error)
 *   :586-620     actor_start_pause: random(burst separation) x difficulty x pattern (x1.7 playfighting)
 *   :2133-2233   per bursting tick: the burst origin is the burst's initial target position moved toward the target's current centre of
 *                mass by the variant's target track fraction and by its velocity x time to target x the target lead fraction; the burst
 *                target is that point plus the relative position, which moves by the adjustment every tick
 *   :2320-2361   a blocked line of fire adds a tick to the burst timer and fires nothing
 *   :2364-2406   the trigger: every max(2, 30 / (rate of fire x difficulty x pattern)) ticks (rate 0: every tick)
 *   items/weapons.c:2588-2600   the shot's cone: random angle between the trigger's inner error and the burst error (0: the trigger's error)
 *
 * Dreamcast departures (gameplay.c repeats them where they matter):
 *   - no alignment gate (:2010): actors turn instantly (gameplay.c sense() sets the facing), so the weapon vector always equals the aim;
 *   - the berserk pattern only for a berserk Hunter (H2, gameplay.c in.berserk), no bombardment, no special (secondary / overcharge) fire,
 *     no damage_per_second modifier (no shipped variant has a damage_per_second above 0);
 *   - the weapon's own rate limit (aif_weapon, hardware report 2026-11-05: Elites and needlers fired 2-3x OpenCE) is the trigger's idle-tick test and its runtime rate
 *     ramp, not its whole state machine (no magazine, no heat: weapons.c:2842 never lets an AI weapon overheat). items/weapons.c :3292-3299 an idle trigger that is
 *     down fires if weapon_trigger_can_fire_again (:1935-1981: idle ticks + 1 >= 30 / rate, rate = initial + (final - initial) x runtime rate), else counts an
 *     idle tick (cap 127; a new weapon starts at 127, :875); :3425-3446 the runtime rate climbs by its acceleration on a down tick, falls by its deceleration on an
 *     up tick. The AI pulls when ITS delay runs out and re-arms it whether the weapon fired or not (actor_combat.c:2382-2402), so a pull the weapon cannot take is
 *     lost: the cadence is the AI delay rounded up to the weapon's (elite major plasma rifle: AI 4 ticks, weapon 4.3 -> every 8, not 4). ADAPTATION: the runtime
 *     rate is kept in 1/255 steps, and the weapon only ticks while gameplay.c runs the actor's fire step (an actor that stopped fighting keeps its count);
 *   - a single-trigger weapon with a charging time keeps its own cycle (below, min_interval = 30 / the larger rate)
 *     (the Hunter's fuel rod: charging 37 ticks, rate 10 / s, rate acceleration and deceleration 1.0 per tick in weapons.bin). items/weapons.c, per tick,
 *     trigger down: weapon_update :3425-3430 raises the runtime trigger rate_of_fire to 1 at the END of the tick (deceleration drops it to 0 on the first
 *     tick the trigger is up, :3443-3446). _trigger_idle :3283 + weapon_trigger_begin_firing :2863-2935: with charging_time > 0 and ONE trigger it fires
 *     before charging only if that runtime rate is > 0 (:2918-2921), then enters _trigger_charging for charging_time ticks (:3324-3350; the trigger up
 *     goes idle with no shot). _trigger_charged :3352-3378 with charged_time 0 calls weapon_trigger_overcharged :2993-3010 (overcharged action discharge)
 *     -> weapon_trigger_release_charge :2963-2988, which fires nothing for a one trigger weapon and recovers the trigger to idle (rate 0, idle_ticks 0).
 *     The rate climbs again at the end of that tick, so after weapon_trigger_can_fire_again's wait (:1935-1981, 30 / rate ticks) the next begin_firing
 *     FIRES and charges again. First press: rate 0, no shot. Then one shot every charge + 1 + interval ticks (37 + 1 + 3 = 41, 1.37 s) while the trigger stays down.
 *     ai_fire_in_t.charge_ticks switches this on; ai_fire_t.held counts the cycle. HYPOTHESIS: the runtime acceleration is the exported rof_accel (1.0).
 * Everything runs on the gameplay RNG (one uint32_t xorshift state), so a copy of the state is a checkpoint. */
#ifndef AI_FIRE_H
#define AI_FIRE_H

#include <math.h>
#include <stdint.h>
#include "weapon.h"

enum { AIF_NONE, AIF_HOLDING, AIF_BURSTING, AIF_PAUSING };   /* actor_fire_state without wild */
enum { AIF_F_MOVING = 1, AIF_F_NEW_TARGET = 2, AIF_F_BERSERK = 4 };   /* the pattern of the burst in progress (control.firing_*) */

typedef struct {
    int16_t timer;                       /* control.fire_state_timer, ticks */
    uint8_t state, trigger_delay, flags, held;   /* held: ticks into the charge cycle of the trigger held down in this burst (ai_fire_in_t.charge_ticks), 0 = trigger up */
    uint8_t shot_age;                    /* the weapon trigger's idle_ticks as 127 - idle (weapons.c:3355): 0 (a zeroed actor) is 127, a new weapon (:875). aif_weapon */
    uint8_t trig_rate;                   /* the trigger's runtime rate_of_fire (weapons.c:3484, 0..1) x 255. Both bytes were padding: ai_fire_t keeps its size */
    float initial[3], relative[3], adjust[3];   /* burst_initial_position, burst_relative_position, burst_adjustment (per tick) */
    float error;                         /* burst_error, radians; 0: the trigger's own error */
    float damage_mod;                    /* burst_damage_modifier; 0: none */
} ai_fire_t;

/* The difficulty values of the actor's team (game_difficulty_get_team_value: an allied actor reads the Normal column). */
typedef struct { float rate_of_fire, projectile_error, burst_error, new_target_delay, burst_separation; } ai_fire_rows_t;

typedef struct {
    const wpn_ai_fire_t *p;              /* the firing variant's ranged combat block */
    ai_fire_rows_t rows;
    int fire;                            /* the firing decision this tick: a target in range with a line of sight (or a burst under way) */
    int moving, berserk, playfight;
    uint16_t target_ticks;               /* control.current_fire_target_timer */
    uint8_t min_interval;                /* ticks: 30 / the trigger's larger rate, the charge cycle's interval only (aif_weapon limits every other shot) */
    uint8_t rof_accel, rof_decel;        /* the trigger's runtime rate acceleration / deceleration per tick x 255 (ai_fire_trigger) */
    float rof_initial, rof_final;        /* the trigger's rate of fire, shots a second (0: no limit) */
    uint8_t charge_ticks;                /* the trigger's charging time in ticks, 0: none (the weapon's charge cycle, ai_fire.h header: a shot every charge + 1 + min_interval ticks the trigger stays down) */
    float head[3];                       /* the shooter's head position */
    float target[3];                     /* the target's centre of mass now */
    float target_velocity[3];            /* per tick */
    float lead_ticks;                    /* projectile_estimate_time_to_target: range / initial velocity, ticks (0: hitscan) */
} ai_fire_in_t;

typedef int (*ai_fire_clear_t)(void *user, const float to[3]);   /* ai_test_line_of_fire from the muzzle to the burst target */

/* The implementation is compiled where AI_FIRE_IMPLEMENTATION is defined before the first include (gameplay.c, the host test). It is a
 * header so the host test programs that already list their sources need no new file. */
#ifdef AI_FIRE_IMPLEMENTATION
#include <sh4zam/shz_sh4zam.h>

#define AIF_TICKS 30.0f
#define AIF_FLOOR_TICKS 2.0f   /* the fewest ticks between two shots of a trigger with no rate limit */
#define AIF_DEGREE 0.017453292f

static inline uint32_t aif_next(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static inline float aif_unit(uint32_t *s) { return (float)(aif_next(s) >> 8) * (1.0f / 16777216.0f); }

/* actor_combat_real_random_range_inline */
static inline float aif_range(uint32_t *s, float lo, float hi) { return shz_lerpf(lo, hi, aif_unit(s)); }

static inline void ai_fire_reset(ai_fire_t *f) { f->state = AIF_NONE; f->timer = 0; f->trigger_delay = 0; f->flags = 0; f->held = 0; }

static inline int16_t aif_ticks(float seconds) {
    float ticks = seconds * AIF_TICKS;
    return ticks <= 0.0f ? (int16_t)0 : ticks > 32000.0f ? (int16_t)32000 : (int16_t)ticks;   /* (short)(seconds * TICKS_PER_SECOND) truncates */
}

/* actor_combat_get_firing_parameters :466 */
static inline const wpn_ai_pattern_t *aif_pattern(const ai_fire_t *f, const wpn_ai_fire_t *p) {
    if (f->flags & AIF_F_BERSERK) return &p->berserk;
    if (f->flags & AIF_F_NEW_TARGET) return &p->new_target;
    if (f->flags & AIF_F_MOVING) return &p->moving;
    return NULL;
}

/* The horizontal unit vector perpendicular to the direction to the target (cross(direction, up) normalized, :1386): the vector part is
 * written out with the 2D operations (the toolchain's sh-elf-gcc dies on shz_vec3_cross next to a sine and a cosine in one function). */
static inline void aif_side_vector(const float head[3], const float target[3], uint32_t *rng, float out[3]) {
    shz_vec2_t perpendicular = shz_vec2_init(target[1] - head[1], -(target[0] - head[0]));
    float length2 = shz_vec2_magnitude_sqr(perpendicular);
    if (length2 > 1.0e-12f) perpendicular = shz_vec2_scale(perpendicular, shz_inv_sqrtf(length2));
    else perpendicular = shz_vec2_init(1.0f, 0.0f);   /* straight above or below: OpenCE would normalize a zero vector; any side will do */
    float sign = (aif_next(rng) & 0x100u) ? 1.0f : -1.0f;   /* random_boolean() */
    out[0] = perpendicular.x * sign; out[1] = perpendicular.y * sign; out[2] = 0.0f;
}

/* :1394-1471 the burst geometry. The target position is the burst's initial position; the burst starts at the relative position and
 * moves back by the adjustment each tick. */
__attribute__((noinline)) static void aif_burst_geometry(ai_fire_t *f, const ai_fire_in_t *in, uint32_t *rng) {
    const wpn_ai_fire_t *p = in->p;
    float aim[3];
    aif_side_vector(in->head, in->target, rng, aim);
    float origin_angle = aif_range(rng, -p->burst_origin_angle, p->burst_origin_angle);
    float return_angle = aif_range(rng, -p->burst_return_angle, p->burst_return_angle) + origin_angle;
    float origin_radius = in->rows.burst_error * p->burst_origin_radius;
    float return_radius = aif_range(rng, p->burst_return_lo, p->burst_return_hi) * in->rows.burst_error;
    if (in->playfight) { origin_radius *= 2.0f; return_radius *= 2.0f; }
    if (f->timer > 0 && p->burst_max_angular_velocity > 0.0f) {
        float burst_ticks = (float)f->timer;
        float sweep = burst_ticks * p->burst_max_angular_velocity * (1.0f / AIF_TICKS);
        if (sweep > 0.78539816f) sweep = 0.78539816f;
        float dx = in->target[0] - in->head[0], dy = in->target[1] - in->head[1], dz = in->target[2] - in->head[2];
        float maximum = shz_tanf(sweep) * shz_vec3_magnitude(shz_vec3_init(dx, dy, dz));   /* current_fire_target_range */
        if (origin_radius > maximum && maximum > 0.0f) {
            if (origin_radius < maximum * 1.5f) f->timer = (int16_t)(burst_ticks * (origin_radius / maximum));
            else {
                f->timer = (int16_t)(burst_ticks * 1.5f);
                maximum *= 1.5f;
                return_radius = maximum / origin_radius * return_radius;
                origin_radius = maximum;
            }
        }
    }
    shz_sincos_t oa = shz_sincosf(origin_angle), ra = shz_sincosf(return_angle);
    for (int k = 0; k < 2; k++) {
        f->relative[k] = oa.cos * aim[k] * origin_radius;
        f->adjust[k] = -(ra.cos * aim[k] * return_radius);
    }
    f->relative[2] = oa.sin * origin_radius;      /* the aim vector is horizontal: its k part is 0 */
    f->adjust[2] = -(ra.sin * return_radius);
    if (f->timer > 0) {
        float inverse = 1.0f / (float)f->timer;
        for (int k = 0; k < 3; k++) f->adjust[k] *= inverse;
    }
    for (int k = 0; k < 3; k++) f->initial[k] = in->target[k];
}

/* :1196 actor_start_burst */
static inline void aif_start_burst(ai_fire_t *f, const ai_fire_in_t *in, uint32_t *rng) {
    const wpn_ai_fire_t *p = in->p;
    float new_target_time = p->new_target_pattern_time * in->rows.new_target_delay;
    f->flags = (uint8_t)((in->moving ? AIF_F_MOVING : 0) | ((float)in->target_ticks < new_target_time * AIF_TICKS ? AIF_F_NEW_TARGET : 0) |
                         (in->berserk ? AIF_F_BERSERK : 0));
    const wpn_ai_pattern_t *pat = aif_pattern(f, p);
    float duration = aif_range(rng, p->burst_duration_lo, p->burst_duration_hi);
    if (pat && pat->duration != 0.0f) duration *= pat->duration;
    if (in->playfight) duration *= 0.6f;
    f->timer = aif_ticks(duration);
    float error = p->projectile_error * in->rows.projectile_error;
    if (pat && pat->error != 0.0f) error *= pat->error;
    if (in->playfight) error = 2.0f * error + AIF_DEGREE;
    f->error = error;
    f->damage_mod = p->weapon_damage_modifier > 0.0f ? p->weapon_damage_modifier : 0.0f;
    aif_burst_geometry(f, in, rng);
}

/* The charge a trigger puts on the AI fire model (ai_fire_in_t.charge_ticks). The cycle needs the trigger held (variant rate 0: down every bursting tick, actor_combat.c:2377-2381) on a
 * one-trigger weapon (weapons.c:2969-2987); a two-trigger weapon's trigger fires on release, so one pull stays one shot. weapons.bin has no trigger count for an AI-only weapon: the trigger's
 * own rate tells them apart (every map: the plasma pistol's first trigger, two triggers, charging 18, rate 0; the fuel rods, one trigger, charging 37, rate 10; tests/test_weapons.py pins it). */
static inline uint8_t ai_fire_charge_ticks(const wpn_ai_fire_t *p, const wpn_trigger_def_t *t) {
    if (!t || p->rate_of_fire != 0.0f || !(t->rof_initial > 0.0f || t->rof_final > 0.0f)) return 0;
    return t->charging_ticks > 255u ? 255u : (uint8_t)t->charging_ticks;
}

/* :586 actor_start_pause */
static inline void aif_start_pause(ai_fire_t *f, const ai_fire_in_t *in, uint32_t *rng) {
    const wpn_ai_fire_t *p = in->p;
    const wpn_ai_pattern_t *pat = aif_pattern(f, p);
    float separation = aif_range(rng, p->burst_separation_lo, p->burst_separation_hi) * in->rows.burst_separation;
    if (pat && pat->separation != 0.0f) separation *= pat->separation;
    if (in->playfight) separation *= 1.7f;
    f->timer = aif_ticks(separation);
}

/* One tick. Returns 1 when the trigger is pulled; aim then holds the burst target (the point the shot is aimed at, before the cone). */
/* The point the burst aims at this tick (:2169-2211 point_from_line3d with the variant's own fractions), advancing the burst's relative position. */
static inline void aif_aim(ai_fire_t *f, const ai_fire_in_t *in, const wpn_ai_fire_t *p, float aim[3]) {
    float origin[3] = { f->initial[0], f->initial[1], f->initial[2] };
    for (int k = 0; k < 3; k++) {
        origin[k] += (in->target[k] - f->initial[k]) * p->target_track_fraction;
        origin[k] += in->target_velocity[k] * in->lead_ticks * p->target_lead_fraction;
    }
    for (int k = 0; k < 3; k++) {
        f->relative[k] += f->adjust[k];
        aim[k] = origin[k] + f->relative[k];
    }
}

/* One tick of the weapon's trigger (ai_fire.h header: weapons.c :3292-3299, :1935-1981, :3425-3446). down: the AI pulls it this tick. Returns 1 when it fires. */
__attribute__((noinline)) static int aif_weapon(ai_fire_t *f, const ai_fire_in_t *in, int down) {
    unsigned idle = 127u - (f->shot_age & 127u);
    int fired = 0;
    if (down) {
        float rate = in->rof_initial + (in->rof_final - in->rof_initial) * (float)f->trig_rate * (1.0f / 255.0f);
        float need = rate > 0.0001f ? AIF_TICKS / rate : AIF_FLOOR_TICKS;   /* a trigger with no rate (rof 0, no trigger, no charge: OpenCE "no limit") still takes 2 ticks a shot: nothing fires every tick (a real 30 / s rate, the sentinel beam, is not touched) */
        if ((float)idle + 1.0f >= need) { fired = 1; idle = 0; }
    }
    if (!fired && idle < 127u) idle++;
    f->shot_age = (uint8_t)(127u - idle);
    int r = (int)f->trig_rate + (down ? (int)in->rof_accel : -(int)in->rof_decel);
    f->trig_rate = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
    return fired;
}

/* The trigger's numbers for aif_weapon and the charge cycle (gameplay.c, both fire paths). */
static inline void ai_fire_trigger(ai_fire_in_t *in, const wpn_trigger_def_t *t) {
    float rate = t->rof_initial > t->rof_final ? t->rof_initial : t->rof_final;
    in->min_interval = rate > 0.0f ? (uint8_t)(30.0f / rate + 0.5f) : 0;
    in->rof_initial = t->rof_initial; in->rof_final = t->rof_final;
    float a = t->rof_accel * 255.0f, d = t->rof_decel * 255.0f;
    in->rof_accel = (uint8_t)(a >= 255.0f ? 255u : a > 0.0f && a < 1.0f ? 1u : (unsigned)lrintf(a));
    in->rof_decel = (uint8_t)(d >= 255.0f ? 255u : d > 0.0f && d < 1.0f ? 1u : (unsigned)lrintf(d));
}

static inline int ai_fire_step(ai_fire_t *f, const ai_fire_in_t *in, uint32_t *rng, ai_fire_clear_t clear, void *user, float aim[3]) {
    const wpn_ai_fire_t *p = in->p;
    if (f->timer > 0) f->timer--;
    if (f->trigger_delay > 0) f->trigger_delay--;
    /* A charging trigger (charge_ticks): the burst is the trigger held down, and the shot cadence is the weapon's charge cycle (ai_fire.h header). The trigger
     * goes up whenever the burst is not running with a clear line (the burst ends, the firing decision is lost, the line is blocked): the cycle starts over. */
    if (!in->fire) { f->state = AIF_NONE; f->held = 0; aif_weapon(f, in, 0); return 0; }
    int next = -1;
    switch (f->state) {
    case AIF_NONE: next = AIF_HOLDING; break;
    case AIF_BURSTING: if (f->timer == 0) next = AIF_PAUSING; break;
    default: if (f->timer == 0) next = AIF_BURSTING; break;   /* holding, pausing */
    }
    if (next >= 0) {
        if (next == AIF_HOLDING) f->timer = aif_ticks(aif_range(rng, p->first_burst_delay_lo, p->first_burst_delay_hi));
        else if (next == AIF_BURSTING) aif_start_burst(f, in, rng);
        else aif_start_pause(f, in, rng);
        f->state = (uint8_t)next;
        f->held = 0;   /* a new state: a trigger that was down is up, a new burst presses it */
    }
    if (f->state != AIF_BURSTING) { aif_weapon(f, in, 0); return 0; }
    aif_aim(f, in, p, aim);
    if (clear && !clear(user, aim)) {
        if (f->timer < 32000) f->timer++;   /* :2339 blocked: the burst waits */
        f->held = 0;                        /* actors.c:2149 a blocked line clears the primary trigger */
        aif_weapon(f, in, 0);
        return 0;
    }
    if (in->charge_ticks) {   /* the charge cycle: a shot every charge + 1 + interval ticks the trigger stays down, none on the first press */
        unsigned period = in->charge_ticks + 1u + (in->min_interval > 1u ? in->min_interval : 1u);
        if (period > 255u) period = 255u;
        if (++f->held < period) return 0;
        f->held = 0;
        return 1;
    }
    if (p->rate_of_fire <= 0.0f) return aif_weapon(f, in, 1);   /* :2377-2381 rate 0: the trigger is down every bursting tick, the weapon sets the cadence */
    if (f->trigger_delay != 0) { aif_weapon(f, in, 0); return 0; }
    float rate = p->rate_of_fire * in->rows.rate_of_fire;   /* :2382-2402 */
    const wpn_ai_pattern_t *pat = aif_pattern(f, p);
    if (pat && pat->rate_of_fire > 0.0f) rate *= pat->rate_of_fire;
    unsigned delay = rate > 0.0f ? (unsigned)lrintf(AIF_TICKS / rate) : 255u;   /* (short)fast_ftol(TICKS / rate): fast_ftol is rint, cseries.h:335-343 (FISTP, round to nearest), not a truncation */
    if (delay < 2u) delay = 2u;
    f->trigger_delay = (uint8_t)(delay > 255u ? 255u : delay);   /* re-armed whether the weapon takes the pull or not */
    return aif_weapon(f, in, 1);
}

/* random_vector_in_cone3d (math/random_math.c:262): `forward` turned by a random angle between `inner` and `outer`, about a random axis.
 * cross and sine/cosine live in two functions for the same toolchain reason as aif_side_vector. */
__attribute__((noinline)) static void aif_cone_frame(shz_vec3_t forward, shz_vec3_t *u, shz_vec3_t *w) {
    shz_vec3_t helper = shz_fabsf(forward.z) < 0.9f ? shz_vec3_init(0, 0, 1) : shz_vec3_init(1, 0, 0);
    *u = shz_vec3_normalize(shz_vec3_cross(forward, helper));
    *w = shz_vec3_cross(forward, *u);
}

static inline shz_vec3_t ai_fire_cone(uint32_t *rng, shz_vec3_t forward, float inner, float outer) {
    if (outer <= 0.0f && inner <= 0.0f) return forward;
    shz_vec3_t u, w;
    aif_cone_frame(forward, &u, &w);
    float tilt = aif_range(rng, inner, outer), around = 6.2831853f * aif_unit(rng);
    shz_sincos_t t = shz_sincosf(tilt), a = shz_sincosf(around);
    return shz_vec3_add(shz_vec3_scale(forward, t.cos), shz_vec3_scale(shz_vec3_add(shz_vec3_scale(u, a.cos), shz_vec3_scale(w, a.sin)), t.sin));
}
#endif /* AI_FIRE_IMPLEMENTATION */

#endif
