#ifndef WEAPON_SHAKE_H
#define WEAPON_SHAKE_H
/* Weapon-fire camera shake (#173, F-WEAPON-SHAKE; SETTINGS > CONTROLS > WEAPON SHAKE).
 * OpenCE items/weapons.c:2874-2886 runs each trigger's firing damage effect on the shooter; damage.c:1672 ->
 * effects/player_effects.c:1235 player_effect_start -> player_effect_update_camera_shake (:595-620) -> the draw
 * (player_effect_get_camera_effect_matrix :893-1090). Values: the firing damage jpt! camera shaking fields of each
 * weapon's trigger, read with tools/assets/halotags.py (a10, a30, a50, b30, c10, c40, d40 agree per weapon).
 * Pure math, host tested (tests/weapon_shake_test.c). Portable C: SH4ZAM through rumble_fire.h's RF_ macros. */
#include <stdint.h>
#ifndef RF_SQRTF
#define RF_SQRTF(x) shz_sqrtf(x)
#endif
#ifndef RF_COSF
#define RF_COSF(a) (shz_sincosf((a) + 1.5707964f).sin)   /* cos a = sin(a + pi / 2) */
#endif
#include "rumble_fire.h"   /* rf_curve: OpenCE's transition functions (periodic_functions.c) */

#define WS_TICKS_PER_SECOND 30.0f   /* OpenCE TICKS_PER_SECOND */
/* rows: WPN_* kind (weapon.h: pistol, rifle, plasma pistol, plasma rifle, sniper, shotgun, rocket, needler), then the plasma pistol's charged shot */
#define WS_TYPES 9
#define WS_CHARGED_ROW 8

typedef struct { float seconds, translation, rotation; uint8_t falloff; } ws_def_t;   /* translation in world units, rotation in radians; falloff an RF_CURVE_* */
static const ws_def_t ws_def[WS_TYPES] = {
    /* pistol        trigger: 0.20 s, very late, rotation 0.2 deg          */ { 0.20f, 0.0f, 0.0034907f, RF_CURVE_VERY_LATE },
    /* assault rifle trigger: 0.05 s, linear, rotation 0.5 deg             */ { 0.05f, 0.0f, 0.0087266f, RF_CURVE_LINEAR },
    /* plasma pistol: no shake (its overcharge impulse is not in this table) */ { 0.0f, 0.0f, 0.0f, RF_CURVE_LINEAR },
    /* plasma rifle:  no shake                                             */ { 0.0f, 0.0f, 0.0f, RF_CURVE_LINEAR },
    /* sniper        trigger: 0.20 s, early, translation 0.025 wu          */ { 0.20f, 0.025f, 0.0f, RF_CURVE_EARLY },
    /* shotgun       trigger: 0.20 s, late, translation 0.0325 wu          */ { 0.20f, 0.0325f, 0.0f, RF_CURVE_LATE },
    /* rocket launcher trigger: 1.00 s, linear, 0.03 wu, rotation 2 deg    */ { 1.00f, 0.03f, 0.0349066f, RF_CURVE_LINEAR },
    /* needler:      no shake                                              */ { 0.0f, 0.0f, 0.0f, RF_CURVE_LINEAR },
    /* plasma pistol charged: no shake                                     */ { 0.0f, 0.0f, 0.0f, RF_CURVE_LINEAR },
};

/* One shake at a time (OpenCE player_effect_datum camera_shake): the new one replaces the running one only when that has less time left than the
 * new one lasts (player_effects.c:608-620 with equal intensities). Times are game ticks; start is the tick the shot fired on. */
typedef struct { int32_t start; float duration; float translation, rotation; uint8_t falloff, valid, first; } ws_shake_t;

/* A shot on row (0..WS_TYPES-1) at game tick now. */
static inline void ws_fire(ws_shake_t *s, unsigned row, int32_t now) {
    const ws_def_t *d = &ws_def[row < WS_TYPES ? row : 0];
    const float duration = d->seconds * WS_TICKS_PER_SECOND;
    if (s->valid) {
        const float left = (float)(int32_t)s->duration - (float)(now - s->start);   /* camera_shake_time_left: (short) duration, minus the ticks run */
        if (!(left < duration)) return;
    }
    s->valid = 1;
    s->start = now;
    s->duration = duration;
    s->translation = d->translation;
    s->rotation = d->rotation;
    s->falloff = d->falloff;
    s->first = 1;   /* SET_FLAG camera_shake_just_started: the first draw is at full scale */
}

/* The shake of this draw (player_effect_get_camera_effect_matrix :893-1090): magnitude = scale (the weapon's periodic weight is 0, so no wobble),
 * translation = magnitude * translation, rotation = magnitude * rotation. scale = the falloff of (1 - elapsed / duration) after the first draw;
 * elapsed = duration - time left. 0 once the time is up. Returns 1 when a shake is in force. */
static inline int ws_sample(ws_shake_t *s, int32_t now, float *translation, float *rotation) {
    *translation = *rotation = 0.0f;
    if (!s->valid) return 0;
    const int32_t ticks_run = now - s->start;
    if (ticks_run < 0) { s->valid = 0; return 0; }   /* #192: the clock went back (a new map's tick 0, a revert): the shot is gone, never a full shake until the tick catches up */
    const float left = (float)(int32_t)s->duration - (float)ticks_run;
    float scale;
    if (s->first) {
        scale = 1.0f;
        s->first = 0;
    } else if (left > 0.0f && s->duration > 0.0f) {
        const float elapsed = s->duration - left;
        scale = rf_curve(s->falloff, 1.0f - elapsed / s->duration);
    } else {
        return 0;
    }
    *translation = scale * s->translation;
    *rotation = scale * s->rotation;
    return *translation > 0.0f || *rotation > 0.0f;
}

#endif
