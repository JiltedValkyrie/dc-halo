#ifndef RUMBLE_FIRE_H
#define RUMBLE_FIRE_H
/* Gunfire rumble (Halo: DCE DEPARTURE, campaign and FIREFIGHT, user-approved 2026-10-25; docs/archive/feature/RUMBLE.md). Portable C (host tested, tests/rumble_fire_test.c): no KOS, no floats beyond the curves.
 *
 * OpenCE (the authority) rumbles on a shot already: items/weapons.c :2790-2805 (weapon_trigger_fire) makes a damage_data of the trigger's firing damage effect
 * on the shooter, object_cause_damage -> damage.c :1656 player_effect_start -> effects/player_effects.c :1273 rumble_player_impulse(&definition->vibrate): a
 * low and a high frequency motor, each scale * transition(1 - t / duration) over `duration`, summed per motor in game/player_rumble.c rumble_calculate and
 * clamped. Its curves are decays, never oscillations, and the port had no call for it (rumble.c only plays the damage the player TAKES, jumps and scripts).
 * Halo 2 (retail disc, retail default.xbe: docs/dce_notes/h2_rumble.md in the decomp clone) does it the same way with a SHORT envelope per trigger pull:
 * rumble_player_play_effect @0x222cb0 -> rumble_player_evaluate @0x222e90: per motor `duration` and a tag FUNCTION of t / duration (function_13b390 @0x13b390,
 * transition: lerp(p0, p1, curve(x))). Of 1,252 rumble motors in her five maps, 1,243 are transitions, 8 exponents and 1 a spline (the carrier flyby): none
 * is periodic. The "chatter" of an automatic weapon is the shot cadence: one 34 ms kick per round, 10 rounds a second.
 *
 * So there is no oscillation to copy. This file holds both games' per class kicks: RF_CE (OpenCE's
 * own trigger effects, what a Halo CE gun or vehicle gun plays) and RF_H2 (Halo 2's short
 * envelopes, for a Halo 2 gun that has no rows of its own).
 *
 * Dreamcast mapping (one Jump Pack motor, 7 power steps, a frequency preset, no independent low / high motor): the two motors are summed and clamped to 1
 * (what rumble.c did for OpenCE's damage impulses); RF_SCALE keeps a shot subtle; the level is the pack's power step (rumble.c send_level: round(level * 7), at
 * least 1) at the fixed frequency 26 already in use; a kick lasts at least RF_MIN_SECONDS because the pack's motor needs about that long to be felt
 * (ESTIMATE: no boot yet). */
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

enum { RF_CURVE_LINEAR, RF_CURVE_EARLY, RF_CURVE_VERY_EARLY, RF_CURVE_LATE, RF_CURVE_VERY_LATE, RF_CURVE_COSINE, RF_CURVES };
/* weapon classes (the port's WPN_ kinds, level.c) and vehicle guns */
enum { RF_PISTOL, RF_RIFLE, RF_PLASMA_PISTOL, RF_PLASMA_PISTOL_CHARGED, RF_PLASMA_RIFLE, RF_SNIPER, RF_SHOTGUN, RF_ROCKET, RF_NEEDLER,
       RF_HOG_GUN, RF_TANK_GUN, RF_GHOST, RF_BANSHEE, RF_BANSHEE_FUEL_ROD, RF_CLASSES };
enum { RF_H2, RF_CE, RF_PROFILES };

/* one motor of a kick. H2: value = lerp(start, end, curve(t / duration)). CE: value = start * curve(1 - t / duration) (end unused, 0). */
typedef struct { float start, end, duration; uint8_t curve; } rf_motor_t;
typedef struct { rf_motor_t low, high; } rf_kick_t;   /* low = the left / low frequency motor (H2 motors[0]), high = the right (motors[1]) */

#define RF_SCALE 0.30f         /* a shot is subtle: the summed motors times this ("some subtle rumble") */
#define RF_CE_SCALE 1.0f       /* OpenCE plays its trigger vibrate at full scale */
#define RF_MIN_SECONDS 0.08f   /* the Jump Pack's floor: a 34 ms kick would be a click */
#define RF_FREQUENCY 26        /* the pack's frequency preset rumble.c already uses */

#define M(s, e, d, c) { s, e, d, c }
/* Halo 2: retail tags objects\weapons\...\damage_effects\*_trigger (jpt!), element 0, motor 0 / motor 1, read with tools/assets/h2map.py (docs/dce_notes/h2_rumble.md).
 * The hog's chaingun is warthog_chaingun_trigger, the tank's the scorpion_cannon_trigger (the Wraith's is the same 1.0 -> 0.7 over 0.1 s), a fuel rod the banshee_bomb_trigger. */
static const rf_kick_t rf_h2[RF_CLASSES] = {
    /* pistol          magnum_trigger         */ { M(0.80f, 0.30f, 0.067f, RF_CURVE_VERY_EARLY), M(0.90f, 0.70f, 0.067f, RF_CURVE_VERY_EARLY) },
    /* rifle           smg_trigger            */ { M(0.50f, 0.20f, 0.034f, RF_CURVE_EARLY),      M(0.60f, 0.20f, 0.034f, RF_CURVE_VERY_EARLY) },
    /* plasma pistol   plasma_pistol_trigger  */ { M(0.40f, 0.30f, 0.067f, RF_CURVE_EARLY),      M(0.55f, 0.05f, 0.067f, RF_CURVE_EARLY) },
    /* charged shot    plasma_pistol_charge_trigger */ { M(0.80f, 0.20f, 0.065f, RF_CURVE_EARLY), M(0.80f, 0.60f, 0.090f, RF_CURVE_EARLY) },
    /* plasma rifle    plasma_rifle_upper_trigger */ { M(0.40f, 0.30f, 0.067f, RF_CURVE_EARLY),  M(0.55f, 0.05f, 0.067f, RF_CURVE_EARLY) },
    /* sniper          sniper_rifle_trigger   */ { M(0.95f, 0.30f, 0.100f, RF_CURVE_EARLY),      M(0.95f, 0.30f, 0.100f, RF_CURVE_EARLY) },
    /* shotgun         shotgun_trigger        */ { M(1.00f, 0.70f, 0.100f, RF_CURVE_EARLY),      M(1.00f, 0.80f, 0.100f, RF_CURVE_EARLY) },
    /* rocket          rocket_launcher_trigger */ { M(0.80f, 0.20f, 0.065f, RF_CURVE_EARLY),     M(0.80f, 0.60f, 0.090f, RF_CURVE_EARLY) },
    /* needler         needler_trigger        */ { M(0.40f, 0.30f, 0.067f, RF_CURVE_EARLY),      M(0.50f, 0.05f, 0.067f, RF_CURVE_VERY_EARLY) },
    /* hog gun         warthog_chaingun_trigger */ { M(0.50f, 0.20f, 0.034f, RF_CURVE_EARLY),    M(0.60f, 0.20f, 0.034f, RF_CURVE_VERY_EARLY) },
    /* tank gun        scorpion_cannon_trigger */ { M(1.00f, 0.70f, 0.100f, RF_CURVE_EARLY),     M(1.00f, 0.80f, 0.100f, RF_CURVE_EARLY) },
    /* ghost           ghost_bolt_trigger     */ { M(0.50f, 0.30f, 0.067f, RF_CURVE_EARLY),      M(0.75f, 0.20f, 0.067f, RF_CURVE_VERY_EARLY) },
    /* banshee bolt    banshee_bolt_trigger   */ { M(0.50f, 0.30f, 0.067f, RF_CURVE_EARLY),      M(0.75f, 0.20f, 0.067f, RF_CURVE_VERY_EARLY) },
    /* banshee fuel rod banshee_bomb_trigger */ { M(0.80f, 0.20f, 0.065f, RF_CURVE_EARLY),      M(0.80f, 0.60f, 0.090f, RF_CURVE_EARLY) },
};
/* OpenCE: the weapon's trigger firing damage effect (jpt!) `vibrate` block (tag fields low / high frequency vibrate frequency, duration, fade function), read from
 * the maps' tags with tools/assets/halotags.py: weapons\<weapon>\trigger. scale = start; the curve runs on (1 - t / duration). */
static const rf_kick_t rf_ce[RF_CLASSES] = {
    /* pistol          */ { M(0.40f, 0, 0.40f, RF_CURVE_LINEAR),    M(1.00f, 0, 0.30f, RF_CURVE_LINEAR) },
    /* rifle           */ { M(0.00f, 0, 0.00f, RF_CURVE_LINEAR),    M(0.75f, 0, 0.10f, RF_CURVE_LINEAR) },
    /* plasma pistol   */ { M(0.50f, 0, 0.20f, RF_CURVE_EARLY),     M(0.80f, 0, 0.10f, RF_CURVE_EARLY) },
    /* charged shot    */ { M(0.50f, 0, 0.30f, RF_CURVE_EARLY),     M(0.80f, 0, 0.125f, RF_CURVE_EARLY) },
    /* plasma rifle    */ { M(0.40f, 0, 0.10f, RF_CURVE_EARLY),     M(1.00f, 0, 0.08f, RF_CURVE_EARLY) },
    /* sniper          */ { M(0.10f, 0, 0.10f, RF_CURVE_LINEAR),    M(0.40f, 0, 0.20f, RF_CURVE_VERY_LATE) },
    /* shotgun         */ { M(1.00f, 0, 0.10f, RF_CURVE_LINEAR),    M(1.00f, 0, 0.30f, RF_CURVE_LINEAR) },
    /* rocket          */ { M(0.30f, 0, 1.00f, RF_CURVE_COSINE),    M(0.30f, 0, 1.00f, RF_CURVE_VERY_EARLY) },
    /* needler         */ { M(0.40f, 0, 0.10f, RF_CURVE_LINEAR),    M(0.80f, 0, 0.10f, RF_CURVE_EARLY) },
    /* hog gun         */ { M(0.50f, 0, 0.10f, RF_CURVE_EARLY),     M(0.25f, 0, 0.10f, RF_CURVE_VERY_EARLY) },
    /* tank gun: the cannon's trigger 0, vehicles\scorpion\shell shock wave (its chaingun,
       trigger 1, vehicles\scorpion\secondary trigger, is high 0.75 / 0.1 s linear) */
    { M(1.00f, 0, 1.20f, RF_CURVE_LATE), M(1.00f, 0, 1.00f, RF_CURVE_LATE) },
    /* ghost           */ { M(0.40f, 0, 0.10f, RF_CURVE_EARLY),     M(1.00f, 0, 0.08f, RF_CURVE_EARLY) },
    /* banshee bolt    */ { M(0.40f, 0, 0.10f, RF_CURVE_EARLY),     M(1.00f, 0, 0.08f, RF_CURVE_EARLY) },
    /* banshee fuel rod */ { M(0.50f, 0, 0.40f, RF_CURVE_LINEAR),   M(0.40f, 0, 0.40f, RF_CURVE_VERY_LATE) },
};
#undef M

/* OpenCE math/periodic_functions.c transition functions (the port's rumble.c transition_value and tests/rumble_test.c): linear, early sqrt x, very early
 * sqrt sqrt x, late x^2, very late x^4, cosine (1 - cos(pi x)) / 2. Halo 2's lookup tables (function_17ca10 @0x17ca10) are the same family (LIKELY: the tables
 * are filled at run time, the formulas are not in the decomp). x is clamped to 0..1. */
#if !defined(RF_SQRTF) || !defined(RF_COSF)
#error "define RF_SQRTF(x) and RF_COSF(x) before including rumble_fire.h (rumble.c: SH4ZAM shz_sqrtf / shz_sincosf; the host test: <math.h>)"
#endif
static inline float rf_curve(int type, float x) {
    x = shz_saturatef(x);
    switch (type) {
    case RF_CURVE_EARLY: return RF_SQRTF(x);
    case RF_CURVE_VERY_EARLY: return RF_SQRTF(RF_SQRTF(x));
    case RF_CURVE_LATE: return x * x;
    case RF_CURVE_VERY_LATE: { const float q = x * x; return q * q; }
    case RF_CURVE_COSINE: return (1.0f - RF_COSF(x * 3.14159265f)) * 0.5f;
    default: return x;
    }
}

/* The Dreamcast duration of a motor: the game's, not under the pack's floor. */
static inline float rf_duration(float seconds) { return seconds > 0.0f && seconds < RF_MIN_SECONDS ? RF_MIN_SECONDS : seconds; }

/* A motor's value at time t seconds into its (Dreamcast) duration; 0 outside 0 <= t < duration. profile RF_H2: lerp(start, end, curve(t / d)); RF_CE: start * curve(1 - t / d).
 * The curve argument is the fraction of the Dreamcast duration, so a stretched kick stretches its envelope. */
static inline float rf_motor_value(int profile, const rf_motor_t *m, float t) {
    const float d = rf_duration(m->duration);
    if (!(d > 0.0f) || t < 0.0f || t >= d) return 0.0f;
    const float f = t / d;
    float v;
    if (profile == RF_CE) v = m->start * rf_curve(m->curve, 1.0f - f);
    else v = shz_lerpf(m->start, m->end, rf_curve(m->curve, f));
    return shz_saturatef(v);
}

/* The vehicle gun a vehicle_type (units/vehicles.h: 0 tank, 1 jeep, 4 alien scout, 5 alien fighter) fires; trigger 1 of the fighter is its fuel rod. -1: none. */
static inline int rf_vehicle_class(int vehicle_type, int trigger) {
    switch (vehicle_type) {
    case 0: return RF_TANK_GUN;
    case 1: return RF_HOG_GUN;
    case 4: return RF_GHOST;
    case 5: return trigger ? RF_BANSHEE_FUEL_ROD : RF_BANSHEE;
    default: return -1;
    }
}

/* The Jump Pack's power step for a summed level (rumble.c send_level): 0 off, else 1..7. */
static inline unsigned rf_power_step(float level) {
    if (!(level > 0.0f)) return 0;
    if (level > 1.0f) level = 1.0f;
    const unsigned p = (unsigned)(level * 7.0f + 0.5f);
    return p ? p : 1u;
}

/* RUMBLE STRENGTH (SETTINGS): the summed level times the player's percent (0 OFF .. 150), then the same steps; 100 is exactly rf_power_step(level). The one place every rumble
 * (guns, melee, damage, scripted shakes) passes on its way to the pack, so the row covers them all. */
static inline unsigned rf_power_step_scaled(float level, int percent) {
    if (percent <= 0) return 0;
    return rf_power_step(level * (float)percent * 0.01f);
}
#endif
