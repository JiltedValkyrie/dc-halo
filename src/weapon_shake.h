#ifndef WEAPON_SHAKE_H
#define WEAPON_SHAKE_H
/* Weapon-fire camera shake (VIDEO > EFFECTS > WEAPON SHAKE). OpenCE items/weapons.c:2874-2886
 * runs each trigger's firing damage effect on the shooter; damage.c:1672 ->
 * effects/player_effects.c:1235 player_effect_start -> player_effect_update_camera_shake. The shot
 * starts the player's one camera shake (ce_camera.h cec_start_shake) at full strength. Values: the
 * firing damage jpt! camera shaking fields of each weapon's trigger, read with
 * tools/assets/halotags.py (a10, a30, a50, b30, c10, c40, d40 agree per weapon). */
#include "rumble.h"     /* rumble_shake_t */
#include "objfunc.h"    /* OBJFUNC_TRANSITION_*: OpenCE's transition functions */

/* rows: WPN_* kind (weapon.h: pistol, rifle, plasma pistol, plasma rifle, sniper, shotgun, rocket,
   needler), then the plasma pistol's charged shot; a row of 0 s has no shake */
#define WS_TYPES 9
#define WS_CHARGED_ROW 8

static const rumble_shake_t ws_def[WS_TYPES] = {
    /* pistol trigger: 0.20 s, very late, rotation 0.2 deg */
    { .seconds = 0.20f, .rotation = 0.0034907f, .falloff = OBJFUNC_TRANSITION_VERY_LATE },
    /* assault rifle trigger: 0.05 s, linear, rotation 0.5 deg */
    { .seconds = 0.05f, .rotation = 0.0087266f, .falloff = OBJFUNC_TRANSITION_LINEAR },
    /* plasma pistol: no shake (its overcharge impulse is not in this table) */
    { .seconds = 0.0f },
    /* plasma rifle: no shake */
    { .seconds = 0.0f },
    /* sniper trigger: 0.20 s, early, translation 0.025 wu */
    { .seconds = 0.20f, .translation = 0.025f, .falloff = OBJFUNC_TRANSITION_EARLY },
    /* shotgun trigger: 0.20 s, late, translation 0.0325 wu */
    { .seconds = 0.20f, .translation = 0.0325f, .falloff = OBJFUNC_TRANSITION_LATE },
    /* rocket launcher trigger: 1.00 s, linear, 0.03 wu, rotation 2 deg */
    { .seconds = 1.00f, .translation = 0.03f, .rotation = 0.0349066f,
      .falloff = OBJFUNC_TRANSITION_LINEAR },
    /* needler: no shake */
    { .seconds = 0.0f },
    /* plasma pistol charged: no shake */
    { .seconds = 0.0f },
};

#endif
