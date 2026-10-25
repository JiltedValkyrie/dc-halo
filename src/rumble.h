/* OpenCE player_rumble.c impulse timing adapted to one Dreamcast Jump Pack motor. */
#ifndef HALO_RUMBLE_H
#define HALO_RUMBLE_H

#include <stdint.h>

void rumble_init(void);
void rumble_impulse(float low_scale, float low_duration, short low_transition,
                    float high_scale, float high_duration, short high_transition);
/* Source is an actor-variant tag index, or GP_DAMAGE_SOURCE_FRAG_GRENADE. */
void rumble_player_damage(uint32_t source, float effect_scale);
/* Gunfire kicks (rumble_fire.h): the player's weapon (a WPN_ kind) fired, secondary = the charged plasma pistol shot; a vehicle gun the player works fired (vehicle_type, trigger).
 * firefight: Halo 2's short envelopes (Halo: DCE DEPARTURE); 0: OpenCE's own trigger effects (the campaign). */
void rumble_fire_weapon(unsigned wpn_kind, int secondary, int firefight);
void rumble_fire_vehicle(int vehicle_type, int trigger, int firefight);
void rumble_scripted_values(float low_motor, float high_motor);
void rumble_scripted_start(float maximum_intensity, float attack_time);
void rumble_scripted_stop(float duration);
float rumble_scripted_scale(void);   /* the ramped 0..1 intensity of the scripted player effect: scales the rumble and the camera shake alike */
void rumble_update(float dt);
void rumble_clear(void);
void rumble_shutdown(void);

#endif
