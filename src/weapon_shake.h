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

/* The plasma pistol's charged shot also kicks the view: the temporary camera impulse of its
   trigger's firing damage effect (jpt! "plasma pistol, trigger overcharge": 0.2 s, early,
   1.5 deg, 0.1 wu, jitter 0.01 wu; read with halotags on b40). It is the only Halo CE trigger
   with one: the other triggers' impulses are 0 (b40, shotgun on c10 and d40). */
static const rumble_camera_t ws_charged_impulse = {
    .impulse_seconds = 0.20f,
    .impulse_rotation = 0.0261799f,
    .impulse_translation = 0.10f,
    .jitter_lower = 0.01f,
    .jitter_upper = 0.01f,
    .impulse_transition = OBJFUNC_TRANSITION_EARLY,
};

/* Vehicle guns: the firing damage jpt! camera shaking fields of each vehicle weapon's trigger
 * (b40; b30 and bloodgulch agree). The Ghost and Banshee bolts' trigger effects have no shake;
 * the Covenant turrets and the Wraith mortar have no firing damage effect. */
enum {
    WS_VEHICLE_HOG_GUN,
    WS_VEHICLE_TANK_CANNON,
    WS_VEHICLE_TANK_CHAINGUN,
    WS_VEHICLE_FUEL_ROD,
    WS_VEHICLE_ROWS
};

/* OpenCE units/vehicles.h vehicle types with a gun that shakes */
#define WS_TYPE_HUMAN_TANK 0
#define WS_TYPE_HUMAN_JEEP 1
#define WS_TYPE_ALIEN_FIGHTER 5
#define WS_FUEL_ROD_TRIGGER 1
#define WS_TANK_CHAINGUN_TRIGGER 1

static const rumble_shake_t ws_vehicle[WS_VEHICLE_ROWS] = {
    /* vehicles\warthog\trigger: 0.05 s, linear, rotation 0.25 deg */
    { .seconds = 0.05f, .rotation = 0.0043633f, .falloff = OBJFUNC_TRANSITION_LINEAR },
    /* vehicles\scorpion\shell shock wave: 0.5 s, late, 0.05 wu, rotation 1 deg, wobble
       cosine variable period, 6 s, weight 0.6 */
    { .seconds = 0.50f, .translation = 0.05f, .rotation = 0.0174533f,
      .period = 6.0f, .weight = 0.6f, .falloff = OBJFUNC_TRANSITION_LATE,
      .periodic = OBJFUNC_WAVE_COSINE_VARIABLE },
    /* vehicles\scorpion\secondary trigger: 0.05 s, linear, rotation 0.2 deg */
    { .seconds = 0.05f, .rotation = 0.0034907f, .falloff = OBJFUNC_TRANSITION_LINEAR },
    /* vehicles\banshee\fuel rod trigger: 0.1 s, linear, 0.05 wu, rotation 0.05 deg */
    { .seconds = 0.10f, .translation = 0.05f, .rotation = 0.0008727f,
      .falloff = OBJFUNC_TRANSITION_LINEAR },
};

/* The shake row of a vehicle gun's trigger; -1: its shot does not shake. */
static inline int ws_vehicle_row(int vehicle_type, int trigger) {
    if (vehicle_type == WS_TYPE_HUMAN_JEEP)
        return WS_VEHICLE_HOG_GUN;
    if (vehicle_type == WS_TYPE_HUMAN_TANK && trigger == WS_TANK_CHAINGUN_TRIGGER)
        return WS_VEHICLE_TANK_CHAINGUN;
    if (vehicle_type == WS_TYPE_HUMAN_TANK)
        return WS_VEHICLE_TANK_CANNON;
    if (vehicle_type == WS_TYPE_ALIEN_FIGHTER && trigger == WS_FUEL_ROD_TRIGGER)
        return WS_VEHICLE_FUEL_ROD;
    return -1;
}

#endif
